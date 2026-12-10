#!/usr/bin/env python3
"""End-to-end Bazel incremental rebuild proof for depprune + external bazel_dep smoke test.

Creates an isolated external Bazel consumer workspace using `bazel_dep(name = "loia")`
with `local_path_override` pointing at this repository, then verifies:
  1. External `@loia//bazel:cc_modules.bzl` + `@loia//bazel/depprune` builds cleanly.
  2. With `prune_module_inputs=True` (default):
     - `.unused` lists record unused transitive BMIs on single-pass `CppCompile`,
       two-phase `CppModulePrecompile`, and two-phase `CppModuleCodegen`.
     - Editing an UNUSED transitive BMI recompiles ONLY that leaf (0 downstream
       compile/precompile/codegen actions).
     - Editing a READ transitive BMI recompiles all reading consumers (single-pass
       and two-phase precompile + codegen) and produces the updated test output.
  3. With `--@loia//bazel:prune_module_inputs=false`:
     - Editing the same UNUSED transitive BMI recompiles all downstream consumers.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

COMPILE_ACTION_PREFIXES = (
    "Compiling ",
    "Precompiling ",
    "Codegen ",
)

SUBCOMMAND_RE = re.compile(r"SUBCOMMAND: # .*?(//\S+) \[action '([^']+)'")


def find_repo_cache(repo_root: Path) -> str | None:
    user_rc = repo_root / "user.bazelrc"
    if not user_rc.is_file():
        return None
    for line in user_rc.read_text(encoding="utf-8").splitlines():
        m = re.search(r"--repository_cache=(\S+)", line)
        if m:
            return m.group(1)
    return None


def find_xclang_version(repo_root: Path) -> str:
    mod_file = repo_root / "MODULE.bazel"
    text = mod_file.read_text(encoding="utf-8")
    m = re.search(r'bazel_dep\(\s*name\s*=\s*"xclang"\s*,\s*version\s*=\s*"([^"]+)"', text)
    return m.group(1) if m else "23.1.6.1"


def find_loia_version(repo_root: Path) -> str:
    mod_file = repo_root / "MODULE.bazel"
    text = mod_file.read_text(encoding="utf-8")
    m = re.search(r'module\([^)]*version\s*=\s*"([^"]+)"', text, re.DOTALL)
    return m.group(1) if m else "0.19.1"


def write_workspace(ws: Path, repo_root: Path) -> None:
    loia_ver = find_loia_version(repo_root)
    xclang_ver = find_xclang_version(repo_root)
    repo_posix = repo_root.resolve().as_posix()

    (ws / ".bazelversion").write_text((repo_root / ".bazelversion").read_text(encoding="utf-8"), encoding="utf-8")

    bazelrc = (repo_root / ".bazelrc").read_text(encoding="utf-8")
    # Remove try-import of repo-local user.bazelrc; we pass --repository_cache explicitly and --disk_cache=.
    bazelrc_lines = [ln for ln in bazelrc.splitlines() if not ln.strip().startswith("try-import")]
    (ws / ".bazelrc").write_text("\n".join(bazelrc_lines) + "\n", encoding="utf-8")

    (ws / "MODULE.bazel").write_text(
        f'''module(
    name = "depprune_smoke",
    version = "0.0.1",
)

bazel_dep(name = "loia", version = "{loia_ver}")
bazel_dep(name = "xclang", version = "{xclang_ver}")

local_path_override(
    module_name = "loia",
    path = "{repo_posix}",
)
''',
        encoding="utf-8",
    )

    (ws / "BUILD.bazel").write_text(
        '''load("@loia//bazel:cc_modules.bzl", "cc_module_library", "cc_module_test")

STRICT_COPTS = ["-Wall", "-Wextra", "-Wpedantic", "-Werror"]

cc_module_library(
    name = "used_leaf",
    copts = STRICT_COPTS,
    interface = "used_leaf.cppm",
    module_name = "smoke.used",
)

cc_module_library(
    name = "unused_leaf",
    copts = STRICT_COPTS,
    interface = "unused_leaf.cppm",
    module_name = "smoke.unused",
)

# Hub depends on both leaves (propagating both in transitive CcModuleInfo)
# but only imports smoke.used.
cc_module_library(
    name = "hub",
    copts = STRICT_COPTS,
    interface = "hub.cppm",
    module_name = "smoke.hub",
    deps = [
        ":unused_leaf",
        ":used_leaf",
    ],
)

cc_module_library(
    name = "consumer_single",
    copts = STRICT_COPTS,
    interface = "consumer_single.cppm",
    module_name = "smoke.cs",
    deps = [":hub"],
)

cc_module_library(
    name = "consumer_twophase",
    copts = STRICT_COPTS,
    interface = "consumer_twophase.cppm",
    module_name = "smoke.ct",
    reduced_bmi = True,
    two_phase = True,
    deps = [":hub"],
)

cc_module_test(
    name = "smoke_test",
    size = "small",
    srcs = ["smoke_test.cpp"],
    copts = STRICT_COPTS,
    deps = [
        ":consumer_single",
        ":consumer_twophase",
    ],
)

cc_module_test(
    name = "incbin_test",
    size = "small",
    srcs = [
        "asset.h",
        "incbin_test.cpp",
    ],
    copts = STRICT_COPTS,
    deps = [":hub"],
)
''',
        encoding="utf-8",
    )

    write_used_leaf(ws, 10)
    write_unused_leaf(ws, 100)

    (ws / "hub.cppm").write_text(
        """export module smoke.hub;
export import smoke.used;

export namespace smoke {
constexpr int hub_val() noexcept { return used_val() + 1; }
} // namespace smoke
""",
        encoding="utf-8",
    )

    (ws / "consumer_single.cppm").write_text(
        """export module smoke.cs;
import smoke.hub;

export namespace smoke {
int cs_val() noexcept { return hub_val() * 2; }
} // namespace smoke
""",
        encoding="utf-8",
    )

    (ws / "consumer_twophase.cppm").write_text(
        """export module smoke.ct;
import smoke.hub;

export namespace smoke {
int ct_val() noexcept { return hub_val() * 2; }
} // namespace smoke
""",
        encoding="utf-8",
    )

    (ws / "smoke_test.cpp").write_text(
        """#include <cstdio>
#include <cstdlib>

import smoke.cs;
import smoke.ct;

int main() {
    const char *env = std::getenv("EXPECTED_VAL");
    int expected = env ? std::atoi(env) : 22;
    int a = smoke::cs_val();
    int b = smoke::ct_val();
    if (a != expected || b != expected) {
        std::fprintf(stderr, "FAIL: cs=%d ct=%d expected=%d\\n", a, b, expected);
        return 1;
    }
    std::printf("OK: cs=%d ct=%d\\n", a, b);
    return 0;
}
""",
        encoding="utf-8",
    )

    (ws / "asset.h").write_text("A", encoding="utf-8")
    (ws / "incbin_test.cpp").write_text(
        """#include <cstdio>
#include <cstdlib>

import smoke.hub;

extern "C" const unsigned char kAssetByte[];
__asm__(
    ".section .rodata\\n"
    ".globl kAssetByte\\n"
    "kAssetByte:\\n"
    ".incbin \\"asset.h\\"\\n"
    ".text\\n"
);

int main() {
    const char *env = std::getenv("EXPECTED_ASSET");
    unsigned char expected = env ? static_cast<unsigned char>(env[0]) : 'A';
    if (kAssetByte[0] != expected || smoke::hub_val() <= 0) {
        std::fprintf(stderr, "FAIL: asset=%u expected=%u\\n", kAssetByte[0], expected);
        return 1;
    }
    std::printf("OK: asset=%c\\n", kAssetByte[0]);
    return 0;
}
""",
        encoding="utf-8",
    )


def write_used_leaf(ws: Path, value: int) -> None:
    (ws / "used_leaf.cppm").write_text(
        f"""export module smoke.used;

export namespace smoke {{
constexpr int used_val() noexcept {{ return {value}; }}
}} // namespace smoke
""",
        encoding="utf-8",
    )


def write_unused_leaf(ws: Path, value: int) -> None:
    (ws / "unused_leaf.cppm").write_text(
        f"""export module smoke.unused;

export namespace smoke {{
constexpr int unused_val() noexcept {{ return {value}; }}
constexpr int unused_extra_{value}() noexcept {{ return {value} + 1; }}
}} // namespace smoke
""",
        encoding="utf-8",
    )


def run_bazel(
    ws: Path,
    output_base: Path,
    repo_cache: str | None,
    args: list[str],
    jobs: int,
) -> tuple[int, str]:
    cmd = ["bazelisk", f"--output_base={output_base.as_posix()}"]
    cmd.extend(args)
    if args and args[0] in ("build", "test"):
        cmd.extend([f"-j", str(jobs), "--disk_cache="])
        if repo_cache:
            cmd.append(f"--repository_cache={repo_cache}")
            cmd.append("--repo_contents_cache=")
    proc = subprocess.run(
        cmd,
        cwd=ws,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    return proc.returncode, proc.stdout


def extract_compile_actions(output: str) -> list[tuple[str, str]]:
    found: list[tuple[str, str]] = []
    for target, action in SUBCOMMAND_RE.findall(output):
        if any(action.startswith(p) for p in COMPILE_ACTION_PREFIXES):
            found.append((target, action))
    return found


def assert_cond(cond: bool, msg: str, detail: str = "") -> None:
    if not cond:
        print(f"FAIL: {msg}", file=sys.stderr)
        if detail:
            print(detail, file=sys.stderr)
        raise SystemExit(1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--keep-workdir", action="store_true")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[2]
    repo_cache = find_repo_cache(repo_root)

    tmp_dir = Path(tempfile.mkdtemp(prefix="loia_depprune_verify_"))
    ws = tmp_dir / "ws"
    output_base = tmp_dir / "ob"
    ws.mkdir(parents=True, exist_ok=True)
    output_base.mkdir(parents=True, exist_ok=True)

    try:
        write_workspace(ws, repo_root)

        # 1. Baseline build with prune_module_inputs=True (default)
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            ["test", "--config=release", "-s", "--test_env=EXPECTED_VAL=22", "//:smoke_test"],
            args.jobs,
        )
        assert_cond(rc == 0, "baseline pruned build failed", out)

        # Inspect generated .unused files to confirm pruning candidates were recorded
        bazel_bin = (ws / "bazel-bin").resolve()
        assert_cond(bazel_bin.is_dir(), f"bazel-bin not found at {bazel_bin}")
        unused_files = {p.name: p.read_text(encoding="utf-8") for p in bazel_bin.rglob("*.unused")}
        for expected_file in (
            "iface_hub_cppm.o.unused",
            "iface_consumer_single_cppm.o.unused",
            "smoke_ct.full.pcm.unused",
            "iface_consumer_twophase_cppm.o.unused",
            "src_smoke_test_cpp.o.unused",
        ):
            assert_cond(
                expected_file in unused_files,
                f"missing expected .unused file: {expected_file}",
                f"found: {sorted(unused_files.keys())}",
            )
            text = unused_files[expected_file]
            assert_cond(
                "smoke_unused.pcm" in text,
                f"{expected_file} did not prune smoke_unused.pcm",
                text,
            )
            assert_cond(
                "smoke_used.pcm" not in text,
                f"{expected_file} mistakenly pruned smoke_used.pcm",
                text,
            )

        # 2. Edit UNUSED transitive BMI with prune_module_inputs=True -> 0 downstream recompiles
        write_unused_leaf(ws, 200)
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            ["test", "--config=release", "-s", "--test_env=EXPECTED_VAL=22", "//:smoke_test"],
            args.jobs,
        )
        assert_cond(rc == 0, "pruned unused-BMI edit build failed", out)
        pruned_unused_actions = extract_compile_actions(out)
        pruned_unused_targets = {t for t, _ in pruned_unused_actions}
        assert_cond(
            pruned_unused_targets == {"//:unused_leaf"},
            f"expected ONLY //:unused_leaf to compile when unused BMI changed (prune=True), got {pruned_unused_actions}",
            out,
        )

        # 3. Edit READ transitive BMI with prune_module_inputs=True -> all consumers recompile
        write_used_leaf(ws, 25)
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            ["test", "--config=release", "-s", "--test_env=EXPECTED_VAL=52", "//:smoke_test"],
            args.jobs,
        )
        assert_cond(rc == 0, "pruned read-BMI edit build failed", out)
        pruned_read_actions = extract_compile_actions(out)
        pruned_read_targets = {t for t, _ in pruned_read_actions}
        for req in ("//:used_leaf", "//:hub", "//:consumer_single", "//:consumer_twophase", "//:smoke_test"):
            assert_cond(
                req in pruned_read_targets,
                f"expected {req} to recompile when read BMI changed, got {pruned_read_actions}",
                out,
            )
        twophase_actions = [a for t, a in pruned_read_actions if t == "//:consumer_twophase"]
        assert_cond(
            any(a.startswith("Precompiling ") for a in twophase_actions)
            and any(a.startswith("Codegen ") for a in twophase_actions),
            f"expected both Precompiling and Codegen for //:consumer_twophase, got {twophase_actions}",
            out,
        )

        # 4. Warm build with --@loia//bazel:prune_module_inputs=false, then edit UNUSED BMI
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            [
                "test",
                "--config=release",
                "--@loia//bazel:prune_module_inputs=false",
                "--test_env=EXPECTED_VAL=52",
                "//:smoke_test",
            ],
            args.jobs,
        )
        assert_cond(rc == 0, "unpruned warm build failed", out)

        write_unused_leaf(ws, 300)
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            [
                "test",
                "--config=release",
                "-s",
                "--@loia//bazel:prune_module_inputs=false",
                "--test_env=EXPECTED_VAL=52",
                "//:smoke_test",
            ],
            args.jobs,
        )
        assert_cond(rc == 0, "unpruned unused-BMI edit build failed", out)
        unpruned_unused_actions = extract_compile_actions(out)
        unpruned_unused_targets = {t for t, _ in unpruned_unused_actions}
        for req in ("//:unused_leaf", "//:hub", "//:consumer_single", "//:consumer_twophase", "//:smoke_test"):
            assert_cond(
                req in unpruned_unused_targets,
                f"expected {req} to recompile with prune=False when unused BMI changed, got {unpruned_unused_actions}",
                out,
            )

        # 5. Verify inline-assembly .incbin headers are NOT pruned by default
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            ["test", "--config=release", "-s", "--test_env=EXPECTED_ASSET=A", "//:incbin_test"],
            args.jobs,
        )
        assert_cond(rc == 0, "incbin initial build failed", out)
        incbin_unused = {p.name: p.read_text(encoding="utf-8") for p in bazel_bin.rglob("src_incbin_test_cpp.o.unused")}
        assert_cond("src_incbin_test_cpp.o.unused" in incbin_unused, "missing src_incbin_test_cpp.o.unused")
        assert_cond(
            "asset.h" not in incbin_unused["src_incbin_test_cpp.o.unused"],
            "asset.h must not be pruned when prune_header_inputs=false",
            incbin_unused["src_incbin_test_cpp.o.unused"],
        )
        assert_cond(
            "smoke_unused.pcm" in incbin_unused["src_incbin_test_cpp.o.unused"],
            "incbin_test should still prune unused BMI smoke_unused.pcm",
            incbin_unused["src_incbin_test_cpp.o.unused"],
        )
        (ws / "asset.h").write_text("B", encoding="utf-8")
        rc, out = run_bazel(
            ws,
            output_base,
            repo_cache,
            ["test", "--config=release", "-s", "--test_env=EXPECTED_ASSET=B", "//:incbin_test"],
            args.jobs,
        )
        assert_cond(rc == 0, "incbin updated asset.h test failed (stale cache hazard)", out)

        print("DEPPRUNE_INCREMENTAL_PROOF_PASSED")
        print(
            f"  unused BMI edit (prune=True):  {len(pruned_unused_actions)} compile action(s) "
            f"{sorted(pruned_unused_targets)}"
        )
        print(
            f"  unused BMI edit (prune=False): {len(unpruned_unused_actions)} compile action(s) "
            f"{sorted(unpruned_unused_targets)}"
        )
        print(
            f"  read BMI edit   (prune=True):  {len(pruned_read_actions)} compile action(s) "
            f"{sorted(pruned_read_targets)}"
        )
        return 0
    finally:
        run_bazel(ws, output_base, repo_cache, ["shutdown"], args.jobs)
        if not args.keep_workdir:
            shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
