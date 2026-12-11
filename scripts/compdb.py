#!/usr/bin/env python3
"""Generate compile_commands.json from Bazel aquery for clice / clangd."""

from __future__ import annotations

import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

MODULE_INTERFACE_EXTENSIONS = frozenset({".cppm", ".ixx", ".ccm"})
_SOURCE_EXTENSIONS = (".cppm", ".ixx", ".ccm", ".cpp", ".cc", ".cxx", ".c")
_SKIP_EXTENSIONS = (".h", ".hpp", ".s", ".pcm")
_VALUE_FLAGS = frozenset(
    {
        "-o",
        "-c",
        "-x",
        "-Xclang",
        "-I",
        "-iquote",
        "-isystem",
        "-stdlib++-isystem",
        "-idirafter",
        "-imsvc",
        "-include",
        "-include-pch",
        "-MF",
        "-MT",
        "-MQ",
        "-D",
        "-U",
        "-L",
        "-fmodule-output",
        "-fmodule-file",
        "-fprebuilt-module-path",
    }
)


def _find_bazel(explicit: str | None) -> str:
    if explicit:
        return explicit
    env_bazel = os.environ.get("BAZEL", "").strip()
    if env_bazel:
        return env_bazel
    for exe in ("bazelisk", "bazel"):
        found = shutil.which(exe)
        if found:
            return found
    raise FileNotFoundError("bazelisk/bazel not found on PATH; pass --bazel or set BAZEL")


def _resolve_bazel_path(rel: str, execroot: Path, output_base: Path) -> Path:
    if rel.startswith("external/"):
        ext_cand = output_base / rel
        if ext_cand.exists():
            return ext_cand.resolve()
    cand = execroot / rel
    if cand.exists():
        return cand.resolve()
    return cand


def _expand_clang_cfg(
    cfg_path: Path,
    execroot: Path,
    output_base: Path,
    seen: set[Path] | None = None,
) -> list[str]:
    if seen is None:
        seen = set()
    resolved_cfg = cfg_path.resolve()
    if resolved_cfg in seen:
        return []
    seen.add(resolved_cfg)

    out: list[str] = []
    for raw_line in cfg_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        tokens = shlex.split(line, posix=True)
        i = 0
        while i < len(tokens):
            tok = tokens[i]
            if tok in {"-static-libstdc++", "-static-libgcc"}:
                i += 1
                continue
            if tok.startswith("@") and len(tok) > 1:
                nested = (cfg_path.parent / tok[1:]).resolve()
                if nested.is_file():
                    out.extend(_expand_clang_cfg(nested, execroot, output_base, seen))
                else:
                    out.append(tok)
                i += 1
                continue
            if tok == "-L" and i + 1 < len(tokens):
                i += 2
                continue
            if tok.startswith(("-L", "-rtlib=", "-fuse-ld=", "-unwindlib=", "--unwindlib=", "-Wl,", "--ld-path=")):
                i += 1
                continue
            if tok in {
                "-stdlib++-isystem",
                "-isystem",
                "-idirafter",
                "-I",
                "-imsvc",
                "-Xmicrosoft-windows-sys-root",
            } and i + 1 < len(tokens):
                rel = tokens[i + 1]
                out.extend([tok, str(_resolve_bazel_path(rel, execroot, output_base)).replace("\\", "/")])
                i += 2
                continue
            for prefix in ("--sysroot=", "-resource-dir=", "-imsvc", "/winsysroot:", "-winsysroot:"):
                if tok.startswith(prefix) and len(tok) > len(prefix):
                    rel = tok[len(prefix) :]
                    tok = prefix + str(_resolve_bazel_path(rel, execroot, output_base)).replace("\\", "/")
                    break
            out.append(tok)
            i += 1
    if "-stdlib++-isystem" in out:
        out = [tok for tok in out if not tok.startswith("-stdlib=")]
    return out


def generate_compdb(
    bazel: str,
    root: Path,
    configs: list[str],
    labels: list[str],
    output: Path,
) -> int:
    cfg_flags = [f"--config={cfg}" for cfg in configs]
    rc = subprocess.call([bazel, "build", "--nobuild", *cfg_flags, *labels], cwd=root)
    if rc != 0:
        return rc

    info_res = subprocess.run(
        [bazel, "info", "execution_root"],
        cwd=root,
        capture_output=True,
        text=True,
    )
    if info_res.returncode != 0:
        sys.stderr.write(info_res.stderr)
        return info_res.returncode
    execroot = Path(info_res.stdout.strip())
    output_base = execroot.parent.parent if execroot.parent.name == "execroot" else execroot
    root_resolved = root.resolve()
    root_posix = str(root_resolved).replace("\\", "/")

    query = f'mnemonic("CppCompile|CppModulePrecompile", deps({" + ".join(labels)}))'
    aq = subprocess.run(
        [bazel, "aquery", "--output=jsonproto", "--include_artifacts=false", *cfg_flags, query],
        cwd=root,
        capture_output=True,
        text=True,
    )
    if aq.returncode != 0:
        sys.stderr.write(aq.stderr)
        return aq.returncode

    cfg_cache: dict[str, list[str]] = {}
    seen_units: set[tuple[Path, tuple[str, ...]]] = set()
    data = json.loads(aq.stdout)
    entries: list[dict[str, object]] = []

    for action in data.get("actions", []):
        if action.get("mnemonic") == "CppModuleCodegen":
            continue
        raw_args = list(action.get("arguments", []))
        if not raw_args:
            continue

        src_arg: str | None = None
        src_idx: int | None = None
        out_arg: str | None = None
        has_precompile = False
        idx = 1
        while idx < len(raw_args):
            tok = raw_args[idx]
            if tok == "-c" and idx + 1 < len(raw_args):
                src_arg = raw_args[idx + 1]
                src_idx = idx + 1
                idx += 2
                continue
            if tok == "-o" and idx + 1 < len(raw_args):
                out_arg = raw_args[idx + 1]
                idx += 2
                continue
            if tok == "--precompile":
                has_precompile = True
                idx += 1
                continue
            if tok in _VALUE_FLAGS and idx + 1 < len(raw_args):
                idx += 2
                continue
            if not tok.startswith(("-", "@")) and src_arg is None and tok.lower().endswith(_SOURCE_EXTENSIONS):
                src_arg = tok
                src_idx = idx
            idx += 1

        if not src_arg or src_arg.lower().endswith(_SKIP_EXTENSIONS):
            continue
        if out_arg and "-exec" in out_arg:
            continue
        real_src = _resolve_bazel_path(src_arg, execroot, output_base)
        if not real_src.is_file():
            continue
        is_module_interface = real_src.suffix.lower() in MODULE_INTERFACE_EXTENSIONS
        if not is_module_interface and not real_src.is_relative_to(root_resolved):
            continue

        is_c_source = real_src.suffix.lower() == ".c"
        cooked: list[str] = []
        compiler_path = _resolve_bazel_path(raw_args[0], execroot, output_base)
        cooked.append(str(compiler_path if compiler_path.exists() else raw_args[0]).replace("\\", "/"))

        i = 1
        emitted_compile_src = False
        while i < len(raw_args):
            tok = raw_args[i]
            if tok.startswith("-frandom-seed="):
                i += 1
                continue
            if tok in {
                "-fmodules-reduced-bmi",
                "-fno-modules-reduced-bmi",
                "-fmodule-file-deps",
                "-MD",
                "-static-libstdc++",
                "-static-libgcc",
            }:
                i += 1
                continue
            if tok == "-MF" and i + 1 < len(raw_args):
                i += 2
                continue
            if tok.startswith(("-fmodule-output=", "-fmodule-file=", "-fprebuilt-module-path=")):
                i += 1
                continue
            if tok in {"-fmodule-output", "-fmodule-file", "-fprebuilt-module-path"} and i + 1 < len(raw_args):
                i += 2
                continue
            if tok.startswith("@") and tok.lower().endswith((".modmap.rsp", ".modmap")):
                i += 1
                continue
            if tok == "--precompile":
                i += 1
                continue
            if has_precompile and tok == "-o" and i + 1 < len(raw_args) and raw_args[i + 1].lower().endswith(".pcm"):
                i += 2
                continue
            if tok == "-include-pch" and i + 1 < len(raw_args):
                i += 2
                continue
            if tok == "-include" and i + 1 < len(raw_args):
                inc = raw_args[i + 1]
                resolved_inc = _resolve_bazel_path(inc, execroot, output_base)
                cooked.extend(["-include", str(resolved_inc).replace("\\", "/") if resolved_inc.exists() else inc])
                i += 2
                continue
            if tok.startswith("-include") and len(tok) > len("-include"):
                inc = tok[len("-include") :]
                resolved_inc = _resolve_bazel_path(inc, execroot, output_base)
                cooked.append("-include" + str(resolved_inc).replace("\\", "/") if resolved_inc.exists() else tok)
                i += 1
                continue
            if raw_args[i : i + 4] == ["-Xclang", "-isysroot", "-Xclang", "."]:
                i += 4
                continue
            if (
                tok == "-Xclang"
                and i + 1 < len(raw_args)
                and raw_args[i + 1] in {"-fno-validate-pch", "-fmodules-embed-all-files", "-fmodule-file-home-is-cwd"}
            ):
                i += 2
                continue
            if tok.startswith("--config="):
                rel_cfg = tok[len("--config=") :]
                if rel_cfg not in cfg_cache:
                    cfg_file = _resolve_bazel_path(rel_cfg, execroot, output_base)
                    cfg_cache[rel_cfg] = (
                        _expand_clang_cfg(cfg_file, execroot, output_base) if cfg_file.is_file() else [tok]
                    )
                expanded = cfg_cache[rel_cfg]
                if is_c_source:
                    j = 0
                    while j < len(expanded):
                        if expanded[j] == "-stdlib++-isystem" and j + 1 < len(expanded):
                            j += 2
                            continue
                        cooked.append(expanded[j])
                        j += 1
                else:
                    cooked.extend(expanded)
                i += 1
                continue
            if tok == "-stdlib++-isystem" and is_c_source and i + 1 < len(raw_args):
                i += 2
                continue
            if tok in {"-I", "-iquote", "-isystem", "-stdlib++-isystem", "-idirafter"} and i + 1 < len(raw_args):
                inc = raw_args[i + 1]
                resolved_inc = _resolve_bazel_path(inc, execroot, output_base)
                if resolved_inc.exists() and resolved_inc.is_relative_to(root_resolved):
                    out_flag = "-I" if tok == "-isystem" else tok
                    cooked.extend([out_flag, str(resolved_inc).replace("\\", "/")])
                else:
                    cooked.extend([tok, str(resolved_inc).replace("\\", "/")])
                i += 2
                continue
            if tok.startswith("-I") and len(tok) > 2:
                inc = tok[2:]
                resolved_inc = _resolve_bazel_path(inc, execroot, output_base)
                cooked.append("-I" + str(resolved_inc).replace("\\", "/"))
                i += 1
                continue
            if tok == "-c" and i + 1 < len(raw_args):
                cooked.extend(["-c", str(real_src).replace("\\", "/")])
                emitted_compile_src = True
                i += 2
                continue
            if has_precompile and i == src_idx:
                cooked.extend(["-c", str(real_src).replace("\\", "/")])
                emitted_compile_src = True
                i += 1
                continue
            cooked.append(tok)
            i += 1

        if not emitted_compile_src:
            cooked.extend(["-c", str(real_src).replace("\\", "/")])

        norm_args: list[str] = []
        skip_next = False
        for tok in cooked:
            if skip_next:
                skip_next = False
                continue
            if tok in {"-o", "-MF"}:
                skip_next = True
                continue
            if tok in {"-fPIC", "-fPIE"}:
                continue
            norm_args.append(tok)
        unit_key = (real_src, tuple(norm_args))
        if unit_key in seen_units:
            continue
        seen_units.add(unit_key)

        entry: dict[str, object] = {
            "directory": root_posix,
            "file": str(real_src).replace("\\", "/"),
            "arguments": cooked,
        }
        if out_arg and not (has_precompile and out_arg.lower().endswith(".pcm")):
            entry["output"] = str(execroot / out_arg).replace("\\", "/")
        entries.append(entry)

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(entries, indent=2), encoding="utf-8")
    print(f"Wrote {len(entries)} entries to {output}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--config",
        action="append",
        dest="configs",
        help="Bazel --config name (repeatable; default: release)",
    )
    parser.add_argument(
        "--bazel",
        help="Path to bazelisk/bazel executable (default: $BAZEL or PATH)",
    )
    parser.add_argument(
        "-o",
        "--output",
        default="compile_commands.json",
        help="Output path relative to repo root (default: compile_commands.json)",
    )
    parser.add_argument(
        "targets",
        nargs="*",
        default=["//..."],
        help="Bazel targets to index (default: //...)",
    )
    args = parser.parse_args(argv)

    root = Path(__file__).resolve().parent.parent
    bazel = _find_bazel(args.bazel)
    configs = args.configs if args.configs else ["release"]
    out_path = Path(args.output)
    if not out_path.is_absolute():
        out_path = root / out_path
    return generate_compdb(bazel, root, configs, args.targets, out_path)


if __name__ == "__main__":
    raise SystemExit(main())
