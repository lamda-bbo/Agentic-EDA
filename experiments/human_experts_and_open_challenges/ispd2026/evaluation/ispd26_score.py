#!/usr/bin/env python3
"""ISPD 2026 reference scorer using published benchmark constants."""
import json
import math
import sys
from typing import Any, Dict, Tuple

BENCHMARKS: Dict[str, Dict[str, Any]] = {
    "aes_cipher_top": {
        "folder": "TCP_250_UTIL_0.40",
        "top_module": "aes_cipher_top",
        "script_family": "aes_cipher_top",
        "is_hidden": False,
        "weight": 1.0,
        "pre_opt": {"tns": -311.27, "dp": 70.091, "lp": 0.109, "cap": 0.31, "slew": 539.39, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -19.55, "dp": 74.479, "lp": 0.121, "cap": 0.0, "slew": 0.0, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 54.0, "flow_rt": 7.0, "disp": 0.0, "design_score": 78.07},
        "team33": {"tns": -44.42, "dp": 51.69, "lp": 0.0078, "cap": 0.0, "slew": 0.0, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 340.64, "flow_rt": 8.5, "disp": 0.37, "design_score": 123.17},
    },
    "aes_cipher_top_v2": {
        "folder": "TCP_200_UTIL_0.40",
        "top_module": "aes_cipher_top",
        "script_family": "aes_cipher_top",
        "is_hidden": False,
        "weight": 1.0,
        "pre_opt": {"tns": -109.5143, "dp": 305.91183, "lp": 0.11817, "cap": 0.2828, "slew": 259.873, "fanout": 0.01, "max_gr": 0.01, "tot_gr": 0.01, "disp": 0.3131},
        "or_rsz": {"tns": -49.56, "dp": 301.883, "lp": 0.117, "cap": 0.02, "slew": 1.2, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 116.0, "flow_rt": 6.0, "disp": 0.0, "design_score": 57.51},
        "team33": {"tns": -43.69, "dp": 131.99, "lp": 0.0061, "cap": 0.0, "slew": 0.0, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 378.90, "flow_rt": 6.0, "disp": 0.42, "design_score": 120.48},
    },
    "ariane": {
        "folder": "TCP_900_UTIL_0.30",
        "top_module": "ariane",
        "script_family": "ariane",
        "is_hidden": False,
        "weight": 1.2,
        "pre_opt": {"tns": -1097386.88, "dp": 147.38, "lp": 5.62, "cap": 50.99, "slew": 1732406.82, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -12748.79, "dp": 143.33, "lp": 5.67, "cap": 0.0, "slew": 154.48, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 792.0, "flow_rt": 70.0, "disp": 0.0, "design_score": 89.81},
        "team33": {"tns": -6377.76, "dp": 137.21, "lp": 4.79, "cap": 15.13, "slew": 2187.73, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1581.67, "flow_rt": 80.5, "disp": 0.51, "design_score": 94.33},
    },
    "ariane_v2": {
        "folder": "TCP_950_UTIL_0.45",
        "top_module": "ariane",
        "script_family": "ariane",
        "is_hidden": False,
        "weight": 1.2,
        "pre_opt": {"tns": -192248.58, "dp": 132.92, "lp": 5.08, "cap": 78.79, "slew": 278972.32, "fanout": 146927.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -31256.91, "dp": 141.89, "lp": 5.11, "cap": 0.02, "slew": 0.14, "fanout": 4.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1323.0, "flow_rt": 50.0, "disp": 0.0, "design_score": 75.06},
        "team33": {"tns": -4277.14, "dp": 137.19, "lp": 4.81, "cap": 11.39, "slew": 328.72, "fanout": 3.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1240.62, "flow_rt": 50.5, "disp": 0.49, "design_score": 88.39},
    },
    "bsg_chip": {
        "folder": "TCP_1200_UTIL_0.30",
        "top_module": "bsg_chip",
        "script_family": "bsg_chip",
        "is_hidden": False,
        "weight": 1.5,
        "pre_opt": {"tns": -489273.31, "dp": 767.8, "lp": 37.2, "cap": 281.1, "slew": 665351.73, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -119199.7, "dp": 773.8, "lp": 37.2, "cap": 0.0, "slew": 832.24, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1851.0, "flow_rt": 1515.0, "disp": 0.0, "design_score": 70.20},
        "team33": {"tns": -44875.21, "dp": 747.20, "lp": 28.80, "cap": 98.01, "slew": 40659.66, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 4580.50, "flow_rt": 1035.0, "disp": 0.62, "design_score": 88.55},
    },
    "bsg_chip_v2": {
        "folder": "TCP_1300_UTIL_0.50",
        "top_module": "bsg_chip",
        "script_family": "bsg_chip",
        "is_hidden": False,
        "weight": 1.5,
        "pre_opt": {"tns": -651923.75, "dp": 1645.2, "lp": 34.8, "cap": 561.03, "slew": 1096020.61, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -90448.4, "dp": 1735.1, "lp": 34.9, "cap": 0.01, "slew": 444.97, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1185.0, "flow_rt": 678.0, "disp": 0.0, "design_score": 76.60},
        "team33": {"tns": -18877.64, "dp": 1491.40, "lp": 28.60, "cap": 179.51, "slew": 47134.73, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 6346.50, "flow_rt": 557.0, "disp": 0.59, "design_score": 93.06},
    },
    "jpeg_encoder": {
        "folder": "TCP_350_UTIL_0.70",
        "top_module": "jpeg_encoder",
        "script_family": "jpeg_encoder",
        "is_hidden": False,
        "weight": 1.0,
        "pre_opt": {"tns": -19920.66, "dp": 185.719, "lp": 0.281, "cap": 6.34, "slew": 57206.73, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -406.37, "dp": 123.691, "lp": 0.309, "cap": 0.0, "slew": 0.0, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 205.0, "flow_rt": 9.0, "disp": 0.0, "design_score": 97.74},
        "team33": {"tns": -488.89, "dp": 93.60, "lp": 0.0047, "cap": 0.0, "slew": 0.0, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 774.46, "flow_rt": 9.5, "disp": 0.28, "design_score": 145.62},
    },
    "jpeg_encoder_v2": {
        "folder": "TCP_450_UTIL_0.65",
        "top_module": "jpeg_encoder",
        "script_family": "jpeg_encoder",
        "is_hidden": False,
        "weight": 1.0,
        "pre_opt": {"tns": -16853.2842, "dp": 169.46083, "lp": 0.21917, "cap": 6.9589, "slew": 21311.4747, "fanout": 0.01, "max_gr": 0.01, "tot_gr": 0.01, "disp": 0.0606},
        "or_rsz": {"tns": -851.17, "dp": 166.787, "lp": 0.213, "cap": 0.0, "slew": 0.72, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 214.0, "flow_rt": 10.0, "disp": 0.0, "design_score": 91.22},
        "team33": {"tns": -474.07, "dp": 117.00, "lp": 0.0040, "cap": 0.04, "slew": 14.43, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 746.44, "flow_rt": 10.0, "disp": 0.42, "design_score": 138.14},
    },
    "ariane_h1": {
        "folder": "TCP_800_UTIL_0.60",
        "top_module": "ariane",
        "script_family": "ariane",
        "is_hidden": True,
        "weight": 1.2,
        "pre_opt": {"tns": -45407.98, "dp": 148.23, "lp": 4.77, "cap": 14.5, "slew": 29247.43, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -11813.99, "dp": 151.18, "lp": 4.82, "cap": 0.0, "slew": 59.15, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 929.0, "flow_rt": 56.0, "disp": 0.0, "design_score": 67.97},
        "team33": {"tns": -4368.32, "dp": 148.18, "lp": 4.82, "cap": 8.66, "slew": 1340.43, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1598.64, "flow_rt": 69.0, "disp": 0.50, "design_score": 75.08},
    },
    "ariane_h2": {
        "folder": "TCP_850_UTIL_0.50",
        "top_module": "ariane",
        "script_family": "ariane",
        "is_hidden": True,
        "weight": 1.2,
        "pre_opt": {"tns": -23522.25, "dp": 156.98, "lp": 5.02, "cap": 11.21, "slew": 20295.41, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1172.0, "flow_rt": 64.0, "disp": 0.0},
        "or_rsz": {"tns": -10353.27, "dp": 157.95, "lp": 5.05, "cap": 0.0, "slew": 78.69, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1172.0, "flow_rt": 64.0, "disp": 0.0, "design_score": 54.30},
        "team33": {"tns": -3271.86, "dp": 157.14, "lp": 4.86, "cap": 6.61, "slew": 993.40, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1722.51, "flow_rt": 76.5, "disp": 0.66, "design_score": 73.45},
    },
    "bsg_chip_h1": {
        "folder": "TCP_1150_UTIL_0.50",
        "top_module": "bsg_chip",
        "script_family": "bsg_chip",
        "is_hidden": True,
        "weight": 1.5,
        "pre_opt": {"tns": -364467.44, "dp": 724.6, "lp": 28.4, "cap": 172.61, "slew": 305355.39, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -96119.44, "dp": 734.6, "lp": 28.4, "cap": 0.11, "slew": 823.21, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 1801.0, "flow_rt": 520.0, "disp": 0.0, "design_score": 68.34},
        "team33": {"tns": -21542.37, "dp": 727.40, "lp": 28.60, "cap": 106.67, "slew": 39769.80, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 4405.50, "flow_rt": 511.5, "disp": 0.65, "design_score": 77.62},
    },
    "bsg_chip_h2": {
        "folder": "TCP_1250_UTIL_0.50",
        "top_module": "bsg_chip",
        "script_family": "bsg_chip",
        "is_hidden": True,
        "weight": 1.5,
        "pre_opt": {"tns": -585245.38, "dp": 785.6, "lp": 28.4, "cap": 236.01, "slew": 561767.19, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "disp": 0.0},
        "or_rsz": {"tns": -89931.11, "dp": 796.6, "lp": 28.4, "cap": 0.02, "slew": 657.92, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 3232.0, "flow_rt": 1074.0, "disp": 0.0, "design_score": 77.15},
        "team33": {"tns": -21505.02, "dp": 789.40, "lp": 28.60, "cap": 76.44, "slew": 33502.37, "fanout": 0.0, "max_gr": 0.0, "tot_gr": 0.0, "tool_rt": 4466.00, "flow_rt": 1075.5, "disp": 0.58, "design_score": 82.86},
    },
}

PUBLIC_DESIGNS = [d for d, info in BENCHMARKS.items() if not info["is_hidden"]]
HIDDEN_DESIGNS = [d for d, info in BENCHMARKS.items() if info["is_hidden"]]
ALL_DESIGNS = list(BENCHMARKS.keys())
MAX_RUNTIME_SEC = 18000.0  # Official 5-hour cap


def _pen_contrib(w: float, val: float, base: float) -> float:
    if base == 0.0:
        return -w * val
    return w * (base - val) / base


def compute_score(
    design_name: str,
    tns_ns: float,
    dynamic_power_mw: float,
    leakage_power_mw: float,
    cap_over_sum: float,
    slew_over_sum: float,
    fanout_over_sum: float,
    max_gr_overflow: float,
    total_gr_overflow: float,
    tool_runtime_s: float,
    flow_runtime_s: float,
    avg_disp: float,
    placement_legal: bool = False,
    equiv_passed: bool = False,
    floorplan_intact: bool = False,
) -> Dict[str, Any]:
    meta = BENCHMARKS[design_name]
    b = meta["pre_opt"]
    r = meta["or_rsz"]
    t33 = meta["team33"]
    w_d = float(meta["weight"])

    numeric_fields = {
        'tns_ns': tns_ns,
        'dynamic_power_mw': dynamic_power_mw,
        'leakage_power_mw': leakage_power_mw,
        'cap_over_sum': cap_over_sum,
        'slew_over_sum': slew_over_sum,
        'fanout_over_sum': fanout_over_sum,
        'max_gr_overflow': max_gr_overflow,
        'total_gr_overflow': total_gr_overflow,
        'tool_runtime_s': tool_runtime_s,
        'flow_runtime_s': flow_runtime_s,
        'avg_disp': avg_disp,
    }
    for k, v in numeric_fields.items():
        if type(v) not in (int, float) or not math.isfinite(v):
            raise ValueError(f'Metric {k} must be a finite int/float (got {v!r})')
        if k == 'tns_ns' and v > 0:
            raise ValueError(f'Metric tns_ns must be <= 0 (got {v!r})')
        if k != 'tns_ns' and v < 0:
            raise ValueError(f'Metric {k} must be non-negative (got {v!r})')
    runtime_ok = (0.0 <= tool_runtime_s <= MAX_RUNTIME_SEC) and (0.0 <= flow_runtime_s <= MAX_RUNTIME_SEC)
    qualified = (
        placement_legal is True
        and equiv_passed is True
        and floorplan_intact is True
        and runtime_ok
    )

    contrib = {
        "tns": 80.0 * (tns_ns - b["tns"]) / abs(b["tns"]),
        "dynamic_power": 40.0 * (b["dp"] - dynamic_power_mw) / b["dp"],
        "leakage_power": 40.0 * (b["lp"] - leakage_power_mw) / b["lp"],
        "cap_over_sum": _pen_contrib(10.0, cap_over_sum, b["cap"]),
        "slew_over_sum": _pen_contrib(0.001, slew_over_sum, b["slew"]),
        "fanout_over_sum": _pen_contrib(1.0, fanout_over_sum, b["fanout"]),
        "max_gr_overflow": _pen_contrib(1.0, max_gr_overflow, b["max_gr"]),
        "total_gr_overflow": _pen_contrib(1.0, total_gr_overflow, b["tot_gr"]),
        "tool_runtime": 0.5 * (r["tool_rt"] - tool_runtime_s) / r["tool_rt"],
        "flow_runtime": 1.0 * (r["flow_rt"] - flow_runtime_s) / r["flow_rt"],
        "avg_disp_dbu": _pen_contrib(0.5, avg_disp, b["disp"]),
    }
    raw_unmasked = sum(contrib.values())
    design_score = raw_unmasked if qualified else 0.0
    weighted_score = design_score * w_d
    if not (math.isfinite(raw_unmasked) and math.isfinite(weighted_score)):
        raise ValueError(f'Non-finite score computed for {design_name}')

    return {
        "design": design_name,
        "design_weight": w_d,
        "qualified": qualified,
        "hard_constraints": {
            "placement_legal": placement_legal is True,
            "equiv_passed": equiv_passed is True,
            "floorplan_intact": floorplan_intact is True,
            "runtime_within_5h": bool(runtime_ok),
        },
        "design_score": round(design_score, 6),
        "weighted_score": round(weighted_score, 6),
        "raw_unmasked_score": round(raw_unmasked, 6),
        "contributions": {k: round(v, 6) for k, v in contrib.items()},
        "reference_scores": {
            "pre_opt_design_score": 0.0,
            "openroad_rsz_design_score": r["design_score"],
            "openroad_rsz_weighted_score": round(r["design_score"] * w_d, 4),
            "team33_1st_design_score": t33["design_score"],
            "team33_1st_weighted_score": round(t33["design_score"] * w_d, 4),
            "delta_vs_openroad_rsz": round(design_score - r["design_score"], 4),
            "delta_vs_team33_1st": round(design_score - t33["design_score"], 4),
            "beats_openroad_rsz": bool(qualified and design_score > r["design_score"]),
            "beats_team33_1st": bool(qualified and design_score > t33["design_score"]),
        },
    }


def self_test() -> None:
    or_tot = 0.0
    t33_tot = 0.0
    for d, info in BENCHMARKS.items():
        r = info["or_rsz"]
        s_or = compute_score(
            d, r["tns"], r["dp"], r["lp"], r["cap"], r["slew"], r["fanout"],
            r["max_gr"], r["tot_gr"], r["tool_rt"], r["flow_rt"], r["disp"],
            placement_legal=True, equiv_passed=True, floorplan_intact=True,
        )
        if abs(s_or["design_score"] - r["design_score"]) >= 0.01:
            raise RuntimeError(f"OR mismatch on {d}: {s_or}")
        or_tot += s_or["design_score"] * info["weight"]

        t = info["team33"]
        s_t = compute_score(
            d, t["tns"], t["dp"], t["lp"], t["cap"], t["slew"], t["fanout"],
            t["max_gr"], t["tot_gr"], t["tool_rt"], t["flow_rt"], t["disp"],
            placement_legal=True, equiv_passed=True, floorplan_intact=True,
        )
        if abs(s_t["design_score"] - t["design_score"]) >= 0.03:
            raise RuntimeError(f"T33 mismatch on {d}: {s_t}")
        t33_tot += s_t["design_score"] * info["weight"]

    if abs(or_tot - 1107.5531) >= 0.01:
        raise RuntimeError(f"OR total mismatch: {or_tot}")
    if abs(t33_tot - 1438.06) >= 0.03:
        raise RuntimeError(f"T33 total mismatch: {t33_tot}")
    print(f"SELF-TEST PASSED: OpenROAD_RSZ={or_tot:.4f} (expected 1107.5531), Team33={t33_tot:.2f} (expected 1438.06)")


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        self_test()
    else:
        print(json.dumps({"public": PUBLIC_DESIGNS, "hidden": HIDDEN_DESIGNS}, indent=2))
