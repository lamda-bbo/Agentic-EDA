#!/usr/bin/env python3
"""Print clean summary tables directly from results/*.json (Paper Tables 3 and 5–8)."""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from verification.cu3d.scoring import compute_pareto_rewards


def main() -> int:
    for fname in ("tool_comparison_ng45.json", "tool_comparison_asap7.json"):
        d = json.loads((ROOT / "results" / fname).read_text(encoding="utf-8"))
        print(f"\n=== {d['table']}: {d['node']} (Summary) ===")
        print(f"{'Design':15s} | {'Ours Setup':>10s} | {'Ref Setup':>10s} | {'Ours Pwr':>9s} | {'Ref Pwr':>9s} | {'Ours rWL':>9s} | {'DRC/Cap/Tran':>12s}")
        for row in d["designs"]:
            o, c = row["ours"], row["commercial_ref"]
            print(f"{row['design']:15s} | {o['setup_ns']:+10.3f} | {c['setup_ns']:+10.3f} | {o['power_mw']:9.2f} | {c['power_mw']:9.2f} | {o['rwl_mm']:9.1f} | {o['drc']}/{o['max_cap']}/{o['max_tran']}")

    rsi = json.loads((ROOT / "results/continual_tool_development.json").read_text(encoding="utf-8"))
    print(f"\n=== {rsi['table']} ===")
    for s in rsi["snapshots"]:
        print(
            f"{s['version']:3s} ({s.get('stage_design',''):12s}) | files={s['files']:3d} | cpp_loc={s['cpp_loc']:5d} | "
            f"swerv={str(s['swerv_zero_shot']):>14s} | ariane136={str(s['ariane136_zero_shot_drc']):>7s} | "
            f"bp_fe={s['bp_fe_zero_shot_s']:.1f}s (R=1)"
        )
    print("Panel B (4 h adaptation from v5, excl. prior dev):")
    for slug, info in rsi["v5_warm_start"].items():
        print(
            f"  {slug:14s}: first_0DRC={info['first_0drc_min']:.1f}m, first_R=1={info['first_r1_min']:.1f}m "
            f"(vs comm {info['t_comm_min']:.1f}m -> {info['speedup_vs_comm_excl_prior_dev']:.2f}x), "
            f"best_setup={info['best_setup_ns']:+.3f}ns, best_power={info['best_power_mw']:.1f}mW"
        )

    off = json.loads((ROOT / "results/open_weight_transfer.json").read_text(encoding="utf-8"))
    print(f"\n=== {off['table']} (cold-start: {off['cold_start_qualified']}) ===")
    for row in off["rows"] + off.get("reference_rows", []) + off.get("commercial_reference_rows", []):
        print(f"{row['chip']:14s} | {row['model']:26s} | {row['regimen']:16s} | DRC={row['drc']:6d} | Setup={row['setup_ns']:+.3f}ns | Pwr={row['power_mw']:.1f}mW")
    for grp, entries in (off.get("pooled_scores") or {}).items():
        print(f"  [{grp}] " + ", ".join(f"#{e['rank']} {e['method']} ({e['pooled_score']:.1f})" for e in entries))

    ispd = json.loads((ROOT / "results/ispd2026.json").read_text(encoding="utf-8"))
    t = ispd["total_12_weighted"]
    print(f"\n=== {ispd['table']} ===")
    print(f"Total 12-benchmark weighted score: Ours={t['ours']:.2f} vs Winning Team={t['winning_team']:.2f} (+{t['margin']:.2f}) vs OpenROAD RSZ={t['openroad_rsz']:.2f}")

    cu = json.loads((ROOT / "results/face_to_face_3d.json").read_text(encoding="utf-8"))
    print(f"\n=== {cu['table']} ===")
    q_cnt = r2_wins = s5_wins = 0
    for row in cu["runs"]:
        sc = compute_pareto_rewards(row["metrics_3d"], row["all_14_gates_pass"], ref_2d=row["ref_2d"], t_clk_ns=row["t_clk_ns"])
        q_cnt += int(sc["qualified"] is True)
        r2_wins += int(sc["R_2D"] == 1)
        s5_wins += int(sc["strict_5dim_2d"] is True)
        m3 = row["metrics_3d"]
        print(
            f"{row['mode']:13s} {row['design']:14s} ({row['macros']:2d}M, {row['area_3d_per_die_um2']:6d} vs {row['area_2d_um2']:6d} um^2) | "
            f"14-gates={sc['qualified']} | R_2D={sc['R_2D']} | setup={m3['wns_setup_ns']:+.3f}ns | "
            f"hold={m3['wns_hold_ns']:+.3f}ns | pwr={m3['power_total_mw']:.1f}mW | rWL={m3['wl_nom_mm']:.1f}mm"
        )
    print(f"Summary: {q_cnt}/{len(cu['runs'])} qualified, {r2_wins}/{len(cu['runs'])} R_2D=1, {s5_wins}/{len(cu['runs'])} strict 5D improvement")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
