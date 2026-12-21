#!/usr/bin/env python3
"""Section 4.3 Pairwise 3x3 Cross-Chip Transfer Matrix Protocol Specification.

Emits the exact 6 ordered off-diagonal (source -> target) pairs across
{ariane133, ariane136, bp_multi} under the 2.0h adaptation protocol.
"""
from __future__ import annotations

import json

CHIPS = ("ariane133", "ariane136", "bp_multi")
OFF_DIAGONAL_PAIRS = [(src, dst) for src in CHIPS for dst in CHIPS if src != dst]


def main() -> int:
    print(json.dumps({
        "budget_hours": 2.0,
        "comparison_baseline": "First 2.0h slice of 24.0h from-scratch run",
        "pairs": [{"source": s, "target": d} for s, d in OFF_DIAGONAL_PAIRS],
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
