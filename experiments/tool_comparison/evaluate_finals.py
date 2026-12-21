#!/usr/bin/env python3
"""Verify integrity and optionally run SignoffBackend on the 14 released Section 4.2 final 2D designs."""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from scripts.manifest_utils import ALLOWED_IDS, validate_manifest
from verification.backends.interface import UnconfiguredCommercialBackend
from verification.backends.openroad_backend import OpenROADBackend


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--downloads", type=Path, default=ROOT / "downloads", help="Directory containing extracted <id>/final.{def,v}")
    ap.add_argument("--mode", choices=["integrity", "evaluate"], default="integrity")
    ap.add_argument("--backend", choices=["openroad", "commercial-stub"], default="commercial-stub")
    ap.add_argument("--collateral-root", type=Path, default=None, help="Required when --mode evaluate --backend openroad")
    ap.add_argument("--design", choices=sorted(ALLOWED_IDS), default=None, help="Optional single design id")
    args = ap.parse_args()

    if args.mode == "evaluate" and args.backend == "openroad" and args.collateral_root is None:
        ap.error("--collateral-root is required when --mode evaluate --backend openroad")

    manifest = validate_manifest(json.loads((ROOT / "artifacts/manifest.json").read_text(encoding="utf-8")))
    backend = OpenROADBackend() if args.backend == "openroad" else UnconfiguredCommercialBackend()

    summary = []
    any_error = False
    for entry in manifest["designs"]:
        did = entry["id"]
        if args.design and did != args.design:
            continue
        ddir = args.downloads / did
        p_def, p_v = ddir / "final.def", ddir / "final.v"
        if not p_def.is_file() or not p_v.is_file():
            summary.append({"id": did, "integrity": "missing"})
            any_error = True
            continue
        ok_def = p_def.stat().st_size == entry["files"]["def"]["bytes"] and sha256_file(p_def) == entry["files"]["def"]["sha256"]
        ok_v = p_v.stat().st_size == entry["files"]["v"]["bytes"] and sha256_file(p_v) == entry["files"]["v"]["sha256"]
        if not (ok_def and ok_v):
            summary.append({"id": did, "integrity": "mismatch"})
            any_error = True
            continue

        rec: dict = {"id": did, "integrity": "ok"}
        if args.mode == "evaluate":
            cdir = (args.collateral_root / entry["technology"] / entry["design"]) if args.collateral_root else Path("/unconfigured")
            res = backend.evaluate(cdir, p_def, p_v, cdir / "timing.sdc")
            rec["evaluation"] = res.to_dict()
            if res.status == "unverified":
                print(
                    f"[WARNING] {did}: evaluation returned status='unverified' ({res.message})",
                    file=sys.stderr,
                )
            elif res.status == "failed":
                any_error = True
        summary.append(rec)

    print(json.dumps(summary, indent=2))
    return 1 if any_error else 0


if __name__ == "__main__":
    raise SystemExit(main())
