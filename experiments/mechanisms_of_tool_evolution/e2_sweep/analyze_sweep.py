#!/usr/bin/env python3
"""Analyze Section 4.4 extreme-effort commercial sweep results while transparently preserving qualification flags."""
from __future__ import annotations

import argparse
import json
from pathlib import Path


def summarize(records: list[dict]) -> dict:
    total = len(records)
    qualified = sum(1 for r in records if r.get("qualified") is True)
    rows = []
    drc_zero = 0
    for r in records:
        drc = r.get("drc", r.get("drc_violations"))
        if drc == 0:
            drc_zero += 1
        setup = r.get("setup_ns", r.get("setup_wns_ns"))
        hold = r.get("hold_ns", r.get("hold_wns_ns"))
        rwl_mm = r.get("rwl_mm")
        if rwl_mm is None and r.get("wirelength_um") is not None:
            rwl_mm = round(float(r["wirelength_um"]) / 1000.0, 3)
        rows.append({
            "design": r.get("design"),
            "netlist_variant": r.get("netlist_variant"),
            "profile": r.get("profile"),
            "qualified": r.get("qualified"),
            "drc": drc,
            "setup_ns": setup,
            "hold_ns": hold,
            "power_mw": r.get("power_mw"),
            "area_um2": r.get("area_um2"),
            "rwl_mm": rwl_mm,
            "disqualification_reason": r.get("disqualification_reason"),
        })
    return {
        "total_runs": total,
        "qualified_runs": qualified,
        "drc_zero_runs": drc_zero,
        "rows": rows,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input_json", type=Path, help="JSON list or {'runs': [...]} of sweep result records")
    args = ap.parse_args()
    data = json.loads(args.input_json.read_text(encoding="utf-8"))
    if isinstance(data, list):
        records = data
    elif isinstance(data, dict) and isinstance(data.get("runs"), list):
        records = data["runs"]
    else:
        raise ValueError("Expected a JSON list or an object with a 'runs' list")
    print(json.dumps(summarize(records), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
