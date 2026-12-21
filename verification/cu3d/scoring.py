#!/usr/bin/env python3
"""Pareto non-inferiority scorer for Section 4.5 F2F 3D-IC evaluation (4D relative non-inferiority vs. commercial 2D + hold WNS >= 0)."""
from __future__ import annotations

import math
from typing import Any

REQUIRED_PPA_KEYS = ("wns_setup_ns", "tns_setup_ns", "wns_hold_ns", "power_total_mw", "wl_nom_mm")


def check_ppa_complete(metrics: dict[str, Any]) -> tuple[bool, list[str]]:
    bad: list[str] = []
    for k in REQUIRED_PPA_KEYS:
        v = metrics.get(k)
        if type(v) not in (int, float) or not math.isfinite(v):
            bad.append(k)
        elif k in ("power_total_mw", "wl_nom_mm") and v <= 0:
            bad.append(k)
        elif k == "tns_setup_ns" and v > 0:
            bad.append(k)
    return len(bad) == 0, bad


def compute_pareto_rewards(
    metrics: dict[str, Any],
    qualified: bool,
    ref_3d: dict[str, float] | None = None,
    ref_2d: dict[str, float] | None = None,
    t_clk_ns: float | None = None,
) -> dict[str, Any]:
    """Compute R_2D / R_3D non-inferiority rewards and strict 5-dim improvement flags."""
    out: dict[str, Any] = {
        "qualified": False,
        "R_3D": None if ref_3d is None else 0,
        "R_2D": None if ref_2d is None else 0,
        "strict_5dim_3d": None if ref_3d is None else False,
        "strict_5dim_2d": None if ref_2d is None else False,
        "pareto_score": None,
    }
    if qualified is not True:
        return out

    ppa_ok, _ = check_ppa_complete(metrics)
    if not ppa_ok:
        return out
    out["qualified"] = True

    wns = float(metrics["wns_setup_ns"])
    tns = float(metrics["tns_setup_ns"])
    hld = float(metrics["wns_hold_ns"])
    pwr = float(metrics["power_total_mw"])
    wl = float(metrics["wl_nom_mm"])

    def check_dom(
        ref: dict[str, float],
        eps_ns: float = 0.0005,
        eps_mw: float = 0.001,
        eps_mm: float = 0.001,
    ) -> tuple[int, bool, dict[str, dict[str, bool]]]:
        if not check_ppa_complete(ref)[0]:
            raise ValueError("Incomplete reference PPA dictionary")
        ge = {
            "wns": wns >= float(ref["wns_setup_ns"]),
            "tns": tns >= float(ref["tns_setup_ns"]),
            "hold_closed": hld >= 0.0,
            "power": pwr <= float(ref["power_total_mw"]),
            "wl": wl <= float(ref["wl_nom_mm"]),
        }
        gt = {
            "wns": wns > float(ref["wns_setup_ns"]) + eps_ns,
            "tns": tns > float(ref["tns_setup_ns"]) + eps_ns,
            "hold_closed": hld > float(ref["wns_hold_ns"]) + eps_ns,
            "power": pwr < float(ref["power_total_mw"]) - eps_mw,
            "wl": wl < float(ref["wl_nom_mm"]) - eps_mm,
        }
        dom = 1 if all(ge.values()) else 0
        strict_raw5 = (
            wns > float(ref["wns_setup_ns"]) + eps_ns
            and tns > float(ref["tns_setup_ns"]) + eps_ns
            and hld > float(ref["wns_hold_ns"]) + eps_ns
            and pwr < float(ref["power_total_mw"]) - eps_mw
            and wl < float(ref["wl_nom_mm"]) - eps_mm
        )
        return dom, strict_raw5, {"non_inferior": ge, "strictly_better": gt}

    if ref_3d is not None:
        r3, s3, d3 = check_dom(ref_3d)
        out["R_3D"], out["strict_5dim_3d"], out["vs_3d"] = r3, s3, d3
    if ref_2d is not None:
        r2, s2, d2 = check_dom(ref_2d)
        out["R_2D"], out["strict_5dim_2d"], out["vs_2d"] = r2, s2, d2
        if t_clk_ns is not None and math.isfinite(float(t_clk_ns)) and float(t_clk_ns) > 0:
            teff_2d = float(t_clk_ns) + max(0.0, -float(ref_2d["wns_setup_ns"]))
            teff = float(t_clk_ns) + max(0.0, -wns)
            hold_deficit = max(0.0, min(0.0, float(ref_2d["wns_hold_ns"])) - min(0.0, hld))
            c_hold = 5.0 if hold_deficit <= 1e-6 else max(-10.0, 5.0 - 100.0 * hold_deficit)
            score = (
                28.0 * (teff_2d / max(teff, 1e-6))
                + 17.0 * math.sqrt((abs(float(ref_2d["tns_setup_ns"])) + 10.0) / (abs(tns) + 10.0))
                + 35.0 * (float(ref_2d["power_total_mw"]) / max(pwr, 1e-6))
                + 15.0 * (float(ref_2d["wl_nom_mm"]) / max(wl, 1e-6))
                + c_hold
            )
            if not math.isfinite(score):
                raise ValueError(f"Non-finite pareto_score computed: {score!r}")
            out["pareto_score"] = round(score, 4)

    return out
