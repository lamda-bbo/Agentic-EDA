#!/usr/bin/env python3
"""Recompute Section 4.5 F2F 3D-IC Pareto outcomes from recorded 14-gate flags in results/face_to_face_3d.json."""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from verification.cu3d.scoring import compute_pareto_rewards


def main() -> int:
    data = json.loads((ROOT / "results/face_to_face_3d.json").read_text(encoding="utf-8"))
    summary = []
    for row in data["runs"]:
        res = compute_pareto_rewards(
            metrics=row["metrics_3d"],
            qualified=row["all_14_gates_pass"],
            ref_2d=row["ref_2d"],
            t_clk_ns=row["t_clk_ns"],
        )
        summary.append({
            "mode": row["mode"],
            "design": row["design"],
            "qualified": res["qualified"],
            "R_2D": res["R_2D"],
            "strict_5dim_2d": res["strict_5dim_2d"],
            "pareto_score": res["pareto_score"],
        })
    q_cnt = sum(1 for x in summary if x["qualified"] is True)
    r2_cnt = sum(1 for x in summary if x["R_2D"] == 1)
    s5_cnt = sum(1 for x in summary if x["strict_5dim_2d"] is True)
    print(json.dumps({
        "qualified_count": f"{q_cnt}/{len(summary)}",
        "R_2D_wins": f"{r2_cnt}/{len(summary)}",
        "strict_5dim_2d_wins": f"{s5_cnt}/{len(summary)}",
        "runs": summary,
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
