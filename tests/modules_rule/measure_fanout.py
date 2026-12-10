#!/usr/bin/env python3
"""Measure incremental Bazel action fan-out after targeted edits.

Generic measurement harness for C++23 module refactors (loia and engrave-mcp).
Given one or more source edits (append a comment or perform a literal string
replacement), warms a Bazel build, applies each edit cleanly in a `try/finally`
block that restores the original file bytes, runs an incremental build with
`--build_event_json_file` and `--execution_log_compact_file` (or `-s` subcommand
capture), and reports:
  - total executed actions vs cached actions,
  - executed compile/precompile/codegen/link action counts and targets,
  - whether any consumer rebuilt, and
  - before vs after comparison when `--ab-prune` compares
    `--@loia//bazel:prune_module_inputs=false` vs `true`.

Example (loia):
  python tests/modules_rule/measure_fanout.py \\
    --workspace E:/OSS/loia/.worktrees/opus-bazel \\
    --target //tests/modules_rule:modules_rule_test \\
    --edit tests/modules_rule/twophase_reduced.cppm:"x * 5":"x * 7" \\
    --ab-prune

Example (engrave-mcp with local loia override):
  python tests/modules_rule/measure_fanout.py \\
    --workspace E:/OSS/engrave-mcp/.worktrees/opus-bazel \\
    --bazel-flag=--override_module=loia=E:/OSS/loia/.worktrees/opus-bazel \\
    --bazel-flag=--config=release \\
    --target //:engrave-mcp \\
    --edit vendor/engrave/src/engraving/modules/editing.cppm:"// fanout-probe" \\
    --ab-prune
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

SUBCOMMAND_RE = re.compile(r"SUBCOMMAND: # .*?(//\S+|@\S+//\S+) \[action '([^']+)'")


@dataclass(frozen=True)
class EditSpec:
    rel_path: str
    old: str | None
    new: str
    label: str


def parse_edit_spec(raw: str) -> EditSpec:
    # Syntax:
    #   path:append_text             -> appends "\n<append_text>\n"
    #   path:old_text:new_text       -> replaces first occurrence of old_text with new_text
    #   name=path:old_text:new_text  -> optional human label prefix
    label = ""
    rest = raw
    if "=" in raw.split(":", 1)[0]:
        label, rest = raw.split("=", 1)
    # Handle Windows drive letters if someone passes an absolute path
    drive_prefix = ""
    if len(rest) >= 2 and rest[1] == ":" and rest[0].isalpha():
        drive_prefix = rest[:2]
        rest = rest[2:]
    parts = rest.split(":")
    if len(parts) == 2:
        rel_path = drive_prefix + parts[0]
        return EditSpec(rel_path=rel_path, old=None, new=parts[1], label=label or rel_path)
    if len(parts) == 3:
        rel_path = drive_prefix + parts[0]
        return EditSpec(rel_path=rel_path, old=parts[1], new=parts[2], label=label or rel_path)
    raise argparse.ArgumentTypeError(
        f"Invalid --edit '{raw}'; expected '<path>:<append>' or '<path>:<old>:<new>' (optional '<label>=' prefix)"
    )


def classify_action(progress: str) -> str:
    if progress.startswith("Precompiling "):
        return "precompile"
    if progress.startswith("Codegen "):
        return "codegen"
    if progress.startswith("Compiling "):
        return "compile"
    if progress.startswith("Linking "):
        return "link"
    return "other"


def parse_bep_executed(bep_path: Path) -> dict[str, object]:
    """Parse Bazel Build Event Protocol JSON lines for executed actions."""
    executed_mnemonics: Counter[str] = Counter()
    total_executed = 0
    action_summary: dict[str, int] = {}
    if not bep_path.is_file():
        return {"total_executed": 0, "mnemonics": {}, "summary": {}}
    with bep_path.open("r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            line = line.strip()
            if not line:
                continue
            try:
                ev = json.loads(line)
            except json.JSONDecodeError:
                continue
            if "action" in ev:
                act = ev["action"]
                mn = act.get("type", "unknown")
                executed_mnemonics[mn] += 1
                total_executed += 1
            if "buildMetrics" in ev:
                asum = ev["buildMetrics"].get("actionSummary", {})
                action_summary["actions_executed"] = int(asum.get("actionsExecuted", 0))
                for ad in asum.get("actionData", []):
                    mn = ad.get("mnemonic", "unknown")
                    cnt = int(ad.get("actionsExecuted", 0))
                    if cnt:
                        executed_mnemonics[mn] = max(executed_mnemonics[mn], cnt)
                runner_counts = {}
                for rc in asum.get("runnerCount", []):
                    runner_counts[rc.get("name", "unknown")] = int(rc.get("count", 0))
                if runner_counts:
                    action_summary["runners"] = runner_counts  # type: ignore[assignment]
    return {
        "total_executed": action_summary.get("actions_executed", total_executed),
        "mnemonics": dict(executed_mnemonics),
        "summary": action_summary,
    }


def run_bazel(
    bazel: str,
    ws: Path,
    startup_flags: list[str],
    build_flags: list[str],
    targets: list[str],
    bep_path: Path,
) -> tuple[int, float, list[tuple[str, str]], dict[str, object], str]:
    if bep_path.exists():
        bep_path.unlink()
    cmd = [
        bazel,
        *startup_flags,
        "build",
        "-s",
        f"--build_event_json_file={bep_path.as_posix()}",
        *build_flags,
        *targets,
    ]
    t0 = time.monotonic()
    proc = subprocess.run(
        cmd,
        cwd=ws,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    elapsed = time.monotonic() - t0
    subcommands = SUBCOMMAND_RE.findall(proc.stdout)
    bep = parse_bep_executed(bep_path)
    return proc.returncode, elapsed, subcommands, bep, proc.stdout


def measure_mode(
    bazel: str,
    ws: Path,
    startup_flags: list[str],
    base_flags: list[str],
    targets: list[str],
    edits: list[EditSpec],
    mode_name: str,
    bep_path: Path,
) -> list[dict[str, object]]:
    # Warm build first so the incremental edit starts from a fully cached state.
    rc, warm_s, _, _, out = run_bazel(bazel, ws, startup_flags, base_flags, targets, bep_path)
    if rc != 0:
        sys.stderr.write(f"Warm build failed ({mode_name}):\n{out[-4000:]}\n")
        raise SystemExit(rc)
    print(f"[{mode_name}] warm build ok in {warm_s:.2f}s", file=sys.stderr)

    results: list[dict[str, object]] = []
    for edit in edits:
        target_path = Path(edit.rel_path)
        if not target_path.is_absolute():
            target_path = ws / target_path
        if not target_path.is_file():
            raise SystemExit(f"Edit file not found: {target_path}")
        orig_bytes = target_path.read_bytes()
        orig_text = orig_bytes.decode("utf-8")
        if edit.old is None:
            new_text = orig_text + ("\n" if not orig_text.endswith("\n") else "") + edit.new + "\n"
        else:
            if edit.old not in orig_text:
                raise SystemExit(f"Pattern {edit.old!r} not found in {target_path}")
            new_text = orig_text.replace(edit.old, edit.new, 1)

        try:
            target_path.write_bytes(new_text.encode("utf-8"))
            rc, inc_s, subcommands, bep, out = run_bazel(bazel, ws, startup_flags, base_flags, targets, bep_path)
            if rc != 0:
                sys.stderr.write(f"Incremental build failed ({mode_name} / {edit.label}):\n{out[-4000:]}\n")
                raise SystemExit(rc)
        finally:
            target_path.write_bytes(orig_bytes)

        # Restore Bazel's cache back to the original bytes before next edit/mode.
        rc_r, _, _, _, out_r = run_bazel(bazel, ws, startup_flags, base_flags, targets, bep_path)
        if rc_r != 0:
            sys.stderr.write(f"Restore build failed ({mode_name} / {edit.label}):\n{out_r[-4000:]}\n")
            raise SystemExit(rc_r)

        by_kind: Counter[str] = Counter()
        compile_targets: list[str] = []
        for tgt, action in subcommands:
            kind = classify_action(action)
            by_kind[kind] += 1
            if kind in ("compile", "precompile", "codegen"):
                compile_targets.append(f"{tgt} ({kind})")

        results.append(
            {
                "mode": mode_name,
                "edit": edit.label,
                "file": edit.rel_path,
                "elapsed_s": round(inc_s, 3),
                "subcommands_total": len(subcommands),
                "compile_actions": by_kind["compile"],
                "precompile_actions": by_kind["precompile"],
                "codegen_actions": by_kind["codegen"],
                "compile_all": by_kind["compile"] + by_kind["precompile"] + by_kind["codegen"],
                "link_actions": by_kind["link"],
                "bep": bep,
                "compile_targets": compile_targets,
            }
        )
    return results


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--workspace", type=Path, default=Path.cwd(), help="Bazel workspace directory")
    parser.add_argument("--bazel", default="bazelisk", help="Bazel executable (default: bazelisk)")
    parser.add_argument("--output-base", type=Path, help="Optional Bazel --output_base")
    parser.add_argument("-j", "--jobs", type=int, default=3, help="Bazel -j parallelism (default: 3)")
    parser.add_argument("--config", default="release", help="Bazel --config=<name> (empty to omit; default: release)")
    parser.add_argument("--no-disk-cache", action="store_true", help="Pass --disk_cache= so actions execute rather than hitting disk cache")
    parser.add_argument("--bazel-flag", action="append", default=[], help="Extra Bazel build flag (repeatable)")
    parser.add_argument("--target", action="append", required=True, help="Bazel target to build (repeatable)")
    parser.add_argument("--edit", action="append", required=True, type=parse_edit_spec, help="Edit spec: [label=]<path>:<append> or [label=]<path>:<old>:<new>")
    parser.add_argument("--ab-prune", action="store_true", help="Run both prune_module_inputs=false and prune_module_inputs=true")
    parser.add_argument("--json-out", type=Path, help="Optional path to write full JSON results")
    args = parser.parse_args()

    ws = args.workspace.resolve()
    startup_flags: list[str] = []
    if args.output_base:
        startup_flags.append(f"--output_base={args.output_base.resolve().as_posix()}")

    base_flags: list[str] = [f"-j", str(args.jobs)]
    if args.config:
        base_flags.append(f"--config={args.config}")
    if args.no_disk_cache:
        base_flags.append("--disk_cache=")
    base_flags.extend(args.bazel_flag)

    modes: list[tuple[str, list[str]]] = []
    if args.ab_prune:
        modes.append(("prune=false", [*base_flags, "--@loia//bazel:prune_module_inputs=false"]))
        modes.append(("prune=true", [*base_flags, "--@loia//bazel:prune_module_inputs=true"]))
    else:
        modes.append(("default", base_flags))

    all_results: list[dict[str, object]] = []
    with tempfile.TemporaryDirectory(prefix="loia_fanout_") as td:
        bep_path = Path(td) / "bep.json"
        for mode_name, flags in modes:
            all_results.extend(measure_mode(args.bazel, ws, startup_flags, flags, args.target, args.edit, mode_name, bep_path))

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(all_results, indent=2) + "\n", encoding="utf-8")

    print("\n| Mode | Edit | Elapsed (s) | Compile | Precompile | Codegen | Compile Total | Link | BEP Executed |")
    print("|---|---|---:|---:|---:|---:|---:|---:|---:|")
    for r in all_results:
        bep_exec = r["bep"]["total_executed"]  # type: ignore[index]
        print(
            f"| {r['mode']} | {r['edit']} | {r['elapsed_s']:.2f} | "
            f"{r['compile_actions']} | {r['precompile_actions']} | {r['codegen_actions']} | "
            f"{r['compile_all']} | {r['link_actions']} | {bep_exec} |"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
