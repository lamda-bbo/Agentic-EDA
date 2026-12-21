#!/usr/bin/env python3
"""Strict offline SHA-256 and byte-size verifier for the 14 final designs (28 files)."""
from __future__ import annotations

import argparse
import gzip
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from scripts.manifest_utils import copy_verified, ensure_within, validate_manifest


def verify_directory(target_dir: Path, mode: str, manifest_path: Path = ROOT / "artifacts/manifest.json") -> tuple[int, list[str]]:
    manifest = validate_manifest(json.loads(manifest_path.read_text(encoding="utf-8")))
    failures: list[str] = []
    checked = 0

    for entry in manifest["designs"]:
        did = entry["id"]
        for ext in ("def", "v"):
            meta = entry["files"][ext]
            if mode == "extracted":
                raw_p = target_dir / did / f"final.{ext}"
                try:
                    p = ensure_within(target_dir, raw_p)
                    if p.is_symlink() or not p.is_file():
                        failures.append(f"MISSING {p}")
                        continue
                    with p.open("rb") as f:
                        copy_verified(f, None, meta["sha256"], meta["bytes"])
                    checked += 1
                except Exception as exc:
                    failures.append(f"MISMATCH {raw_p}: {exc}")
            else:
                raw_p = target_dir / meta["asset"]
                try:
                    p = ensure_within(target_dir, raw_p)
                    if p.is_symlink() or not p.is_file():
                        failures.append(f"MISSING {p}")
                        continue
                    # 1. Verify compressed archive size & SHA-256 BEFORE decoding
                    with p.open("rb") as f:
                        copy_verified(f, None, meta["gzip_sha256"], meta["gzip_bytes"])
                    # 2. Verify decompressed byte count & SHA-256 with strict upper bound
                    with gzip.open(p, "rb") as dec:
                        copy_verified(dec, None, meta["sha256"], meta["bytes"])
                    checked += 1
                except Exception as exc:
                    failures.append(f"MISMATCH {raw_p}: {exc}")

    if checked != 28 and not failures:
        failures.append(f"Incomplete verification: checked {checked}/28 files")
    return checked, failures


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dir", type=Path, required=True, help="Directory with extracted <id>/final.{def,v} or release .gz assets")
    ap.add_argument("--mode", choices=["extracted", "release-gz"], default="extracted")
    ap.add_argument("--manifest", type=Path, default=ROOT / "artifacts/manifest.json")
    args = ap.parse_args()

    try:
        checked, failures = verify_directory(args.dir, args.mode, args.manifest)
    except Exception as exc:
        print(f"VERIFICATION FAILED (invalid manifest): {exc}", file=sys.stderr)
        return 1

    if failures or checked != 28:
        print(f"VERIFICATION FAILED ({len(failures)} errors, {checked}/28 verified):", file=sys.stderr)
        for f in failures:
            print("  ", f, file=sys.stderr)
        return 1
    print("VERIFICATION PASSED: 28/28 files match manifest.json 100%.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
