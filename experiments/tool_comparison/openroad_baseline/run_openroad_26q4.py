#!/usr/bin/env python3
"""Reference OpenROAD baseline runner for Section 4.2 45nm NG45 and 7nm ASAP7.

The paper's Section 4.2 baselines used OpenROAD 26Q4-2853 on prepared collateral
(floorplan/PDN/tapcell). This reference runner accepts any compatible OpenROAD
executable via ``--openroad-bin``, records the detected ``openroad -version``
string in ``evaluation.json``, and delegates final evaluation to an attached
``SignoffBackend`` (no commercial scripts are bundled).
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from verification.backends.interface import UnconfiguredCommercialBackend
from verification.backends.openroad_backend import OpenROADBackend, _tcl_quote

DESIGNS = ["bp_fe", "bp_be", "swerv_wrapper", "black_parrot", "bp_multi", "ariane133", "ariane136"]

PLATFORM_DEFAULTS = {
    "ng45": {
        "signal_layers": "metal2-metal10",
        "clock_layers": "metal3-metal10",
        "place_density": 0.60,
    },
    "asap7": {
        "signal_layers": "M2-M7",
        "clock_layers": "M3-M7",
        "place_density": 0.60,
    },
}


def build_tcl(platform: str, design_dir: Path, out_dir: Path) -> Path:
    cfg = PLATFORM_DEFAULTS[platform]
    lefs = sorted((design_dir / "lef").glob("*.lef")) or sorted(design_dir.glob("*.lef"))
    libs = sorted((design_dir / "lib").glob("*.lib")) or sorted(design_dir.glob("*.lib"))
    in_def = design_dir / "input.def"
    in_sdc = design_dir / "timing.sdc"
    tcl = out_dir / "run_openroad.tcl"
    lines = [f"read_lef {_tcl_quote(p)}" for p in lefs]
    lines += [f"read_liberty {_tcl_quote(p)}" for p in libs]
    lines += [
        f"read_def {_tcl_quote(in_def)}",
        f"read_sdc {_tcl_quote(in_sdc)}",
        f"set_routing_layers -signal {cfg['signal_layers']} -clock {cfg['clock_layers']}",
        f"global_placement -routability_driven -timing_driven -density {cfg['place_density']}",
        "detailed_placement",
        "clock_tree_synthesis",
        "detailed_placement",
        "global_route -allow_congestion",
        "detailed_route",
        f"write_def {_tcl_quote(out_dir / 'final.def')}",
        f"write_verilog {_tcl_quote(out_dir / 'final.v')}",
        "exit 0",
    ]
    tcl.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return tcl


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--platform", choices=["ng45", "asap7"], required=True)
    ap.add_argument("--design", choices=DESIGNS, required=True)
    ap.add_argument("--design-dir", type=Path, required=True)
    ap.add_argument("--out-dir", type=Path, required=True)
    ap.add_argument("--openroad-bin", default="openroad")
    ap.add_argument("--backend", choices=["openroad", "commercial-stub"], default="openroad")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    tcl = build_tcl(args.platform, args.design_dir, args.out_dir)
    if args.dry_run:
        print(f"[DRY-RUN] Generated {tcl}")
        return 0

    ver_proc = subprocess.run([args.openroad_bin, "-version"], capture_output=True, text=True, check=False)
    openroad_version = (ver_proc.stdout or ver_proc.stderr).strip() or "unknown"

    proc = subprocess.run([args.openroad_bin, "-exit", str(tcl)], check=False)
    if proc.returncode != 0:
        print(f"OpenROAD exited with code {proc.returncode}", file=sys.stderr)
        return proc.returncode

    backend = OpenROADBackend(args.openroad_bin) if args.backend == "openroad" else UnconfiguredCommercialBackend()
    res = backend.evaluate(
        args.design_dir,
        args.out_dir / "final.def",
        args.out_dir / "final.v",
        args.design_dir / "timing.sdc",
    )
    payload = res.to_dict()
    payload["openroad_version"] = openroad_version
    (args.out_dir / "evaluation.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(payload, indent=2))
    return 1 if res.status == "failed" else 0


if __name__ == "__main__":
    raise SystemExit(main())
