#!/usr/bin/env python3
"""Section 4.3 Zero-Shot Snapshot Evaluator for Continually Evolved Solvers (v5).

Runs static zero-hardcoding audit (``static_audit.py``) on a frozen solver
snapshot, executes ``run_pnr.sh`` zero-shot under the 30-minute (1,800 s)
protocol budget across specified designs (without LLM calls or
``commercial-reference.json``), records per-design timeouts cleanly, and passes
generated layouts to ``SignoffBackend``.
"""
from __future__ import annotations

import argparse
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from verification.backends.interface import UnconfiguredCommercialBackend
from verification.backends.openroad_backend import OpenROADBackend
from verification.common.static_audit import audit_directory

DEFAULT_STREAM = ["bp_fe", "bp_be", "black_parrot", "ariane133", "bp_multi"]
DEFAULT_HELDOUT = ["swerv_wrapper", "ariane136"]


ALLOWED_DESIGNS = frozenset(DEFAULT_STREAM + DEFAULT_HELDOUT)


def evaluate_snapshot_zero_shot(
    solver_dir: Path,
    designs: list[str],
    data_root: Path,
    out_root: Path,
    backend_name: str,
    timeout_s: int = 1800,
) -> dict:
    backend = OpenROADBackend() if backend_name == "openroad" else UnconfiguredCommercialBackend()
    results = {}
    for slug in designs:
        if slug not in ALLOWED_DESIGNS:
            raise ValueError(f"Unknown design slug: {slug!r}")
        ddir = (data_root / slug).resolve()
        odir = (out_root / slug).resolve()
        if not ddir.is_relative_to(data_root.resolve()) or not odir.is_relative_to(out_root.resolve()):
            raise ValueError(f"Path boundary violation for {slug}")
        if odir.exists():
            raise FileExistsError(f"Refusing to reuse existing output directory: {odir}")
        odir.mkdir(parents=True, exist_ok=False)
        t0 = time.monotonic()
        proc = subprocess.Popen(
            ["bash", str(solver_dir / "run_pnr.sh"), str(ddir), str(odir)],
            start_new_session=(os.name != "nt"),
        )
        try:
            returncode = proc.wait(timeout=timeout_s)
        except subprocess.TimeoutExpired:
            if os.name != "nt":
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
            else:
                proc.kill()
            proc.wait()
            elapsed = round(time.monotonic() - t0, 2)
            results[slug] = {"status": "timeout", "timeout_s": timeout_s, "elapsed_s": elapsed}
            continue
        elapsed = round(time.monotonic() - t0, 2)
        if returncode != 0:
            results[slug] = {"status": "solver_failed", "returncode": returncode, "elapsed_s": elapsed}
            continue
        ev = backend.evaluate(ddir, odir / "final.def", odir / "final.v", ddir / "timing.sdc")
        results[slug] = {"status": "completed", "elapsed_s": elapsed, "evaluation": ev.to_dict()}
    return results


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--solver-dir", type=Path, default=ROOT / "solver/v5")
    ap.add_argument("--data-root", type=Path, required=True)
    ap.add_argument("--out-root", type=Path, required=True)
    ap.add_argument("--designs", nargs="+", choices=sorted(ALLOWED_DESIGNS), default=["bp_fe"] + DEFAULT_HELDOUT)
    ap.add_argument("--backend", choices=["openroad", "commercial-stub"], default="commercial-stub")
    ap.add_argument("--timeout-s", type=int, default=1800, help="Per-design outer wall-clock cap (default 1800 s = 30 min)")
    args = ap.parse_args()

    audit_failures = audit_directory(args.solver_dir)
    if audit_failures:
        print("Static audit failed:", audit_failures[:10], file=sys.stderr)
        return 1

    res = evaluate_snapshot_zero_shot(args.solver_dir, args.designs, args.data_root, args.out_root, args.backend, timeout_s=args.timeout_s)
    args.out_root.mkdir(parents=True, exist_ok=True)
    (args.out_root / "zero_shot_summary.json").write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(res, indent=2))
    failed = any(
        row.get("status") != "completed" or (row.get("evaluation") or {}).get("status") == "failed"
        for row in res.values()
    )
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
