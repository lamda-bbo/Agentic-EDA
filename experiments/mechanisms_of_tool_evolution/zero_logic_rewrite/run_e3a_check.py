#!/usr/bin/env python3
"""Section 4.4 Logic-Resynthesis Lock Structural Pre-Check CLI (run once per candidate flow + pair with independent Double CEC).

Applies ``verification.common.zero_logic_gate`` symmetrically to candidate and
reference netlists against the golden input netlist. Pair with independent
Double CEC for full functional equivalence certification.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from verification.common.zero_logic_gate import check_zero_logic_rewrite


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--golden", type=Path, required=True, help="Golden input gate-level Verilog")
    ap.add_argument("--candidate", type=Path, required=True, help="Candidate post-route Verilog")
    args = ap.parse_args()
    report = check_zero_logic_rewrite(args.golden, args.candidate)
    print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
