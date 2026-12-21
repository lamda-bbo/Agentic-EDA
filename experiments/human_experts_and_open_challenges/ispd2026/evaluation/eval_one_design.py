#!/usr/bin/env python3
"""Single-Design ISPD 2026 Solver Runner.

Builds (via ``make -C``) and runs ``run.sh`` on one official ISPD 2026 benchmark
directory, verifies non-empty output ``.def``/``.v`` artifacts, and records
wall-clock runtime and exit status. For official scoring after evaluation inside
the contest container, pass the extracted metrics into
``ispd26_score.compute_score()`` (obtain benchmarks from
https://github.com/ABKGroup/ISPD26-Contest).
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

if __package__:
    from .ispd26_score import BENCHMARKS
else:
    from ispd26_score import BENCHMARKS


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--design", choices=sorted(BENCHMARKS.keys()), required=True)
    ap.add_argument("--solver-dir", type=Path, required=True, help="Path containing run.sh and Makefile")
    ap.add_argument("--input-dir", type=Path, required=True, help="Benchmark input directory containing contest.{def,v,sdc}")
    ap.add_argument("--platform-dir", type=Path, required=True, help="ASAP7 platform directory from ISPD26-Contest")
    ap.add_argument("--out-dir", type=Path, required=True)
    args = ap.parse_args()

    meta = BENCHMARKS[args.design]
    input_dir = args.input_dir.resolve(strict=True)
    if input_dir.name != meta["folder"]:
        raise ValueError(f"Expected input directory named {meta['folder']!r} for {args.design}, got {input_dir.name!r}")
    design_parent = input_dir.parent.name
    if design_parent != meta["script_family"]:
        raise ValueError(f"Expected parent design directory {meta['script_family']!r} for {args.design}, got {design_parent!r}")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    out_def = args.out_dir / f"{design_parent}.def"
    out_v = args.out_dir / f"{design_parent}.v"
    if out_def.exists() or out_v.exists():
        raise FileExistsError(f"Refusing to run into directory with preexisting outputs: {out_def} / {out_v}")

    subprocess.run(["make", "-C", str(args.solver_dir)], check=True)

    t0 = time.monotonic()
    proc = subprocess.run(
        ["bash", str(args.solver_dir / "run.sh"), str(input_dir), str(args.platform_dir), str(args.out_dir), meta["top_module"]],
        check=False,
    )
    elapsed = round(time.monotonic() - t0, 2)

    outputs_ok = (
        proc.returncode == 0
        and out_def.is_file()
        and out_def.stat().st_size > 0
        and out_v.is_file()
        and out_v.stat().st_size > 0
    )
    print(json.dumps({
        "design": args.design,
        "returncode": proc.returncode,
        "outputs_ok": outputs_ok,
        "output_def": str(out_def),
        "output_v": str(out_v),
        "tool_runtime_s": elapsed,
    }, indent=2))
    if proc.returncode != 0:
        return proc.returncode
    if not outputs_ok:
        print(f"ERROR: expected non-empty {out_def} and {out_v}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
