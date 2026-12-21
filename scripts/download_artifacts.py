#!/usr/bin/env python3
"""Download and dual-SHA256-verify the 14 released Section 4.2 final 2D designs."""
from __future__ import annotations

import argparse
import gzip
import json
import os
import re
import sys
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from scripts.manifest_utils import ALLOWED_IDS, copy_verified, ensure_within, validate_manifest

MANIFEST_PATH = ROOT / "artifacts/manifest.json"
REPO_RE = re.compile(r"^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$")
TAG_RE = re.compile(r"^[A-Za-z0-9_.-]+$")


def verify_existing_dir(target: Path, entry: dict) -> None:
    if target.is_symlink() or not target.is_dir():
        raise ValueError(f"Refusing symlink or non-directory at {target}")
    for ext in ("def", "v"):
        meta = entry["files"][ext]
        fp = ensure_within(target, target / f"final.{ext}")
        if fp.is_symlink() or not fp.is_file():
            raise ValueError(f"Existing design directory {target} is missing final.{ext}")
        with fp.open("rb") as f:
            copy_verified(f, None, meta["sha256"], meta["bytes"])


def download_design(entry: dict, base_url: str, out_root: Path) -> None:
    did = entry["id"]
    target = ensure_within(out_root, out_root / did)
    if target.is_symlink():
        raise ValueError(f"Refusing symlink target: {target}")
    if target.exists():
        verify_existing_dir(target, entry)
        print(f"[VERIFIED EXISTING] {did} -> {target}")
        return

    with tempfile.TemporaryDirectory(dir=out_root) as tmp:
        tmp_p = Path(tmp)
        stage = tmp_p / "pair"
        stage.mkdir()
        for ext in ("def", "v"):
            meta = entry["files"][ext]
            url = f"{base_url.rstrip('/')}/{meta['asset']}"
            if not url.startswith("https://github.com/"):
                raise ValueError(f"Refusing non-GitHub HTTPS URL: {url}")
            gz_path = ensure_within(tmp_p, tmp_p / meta["asset"])
            with urllib.request.urlopen(url, timeout=180) as resp:
                if not resp.geturl().startswith("https://"):
                    raise ValueError(f"Redirected to non-HTTPS URL: {resp.geturl()}")
                with gz_path.open("xb") as out:
                    copy_verified(resp, out, meta["gzip_sha256"], meta["gzip_bytes"])
            with gzip.open(gz_path, "rb") as dec, (stage / f"final.{ext}").open("xb") as out:
                copy_verified(dec, out, meta["sha256"], meta["bytes"])
        os.replace(stage, target)
    print(f"[VERIFIED] {did} -> {target}")


def main() -> int:
    manifest = validate_manifest(json.loads(MANIFEST_PATH.read_text(encoding="utf-8")))

    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--repo", default="lamda-bbo/Agentic-EDA", help="GitHub repository in OWNER/REPO format (default: lamda-bbo/Agentic-EDA)")
    ap.add_argument("--tag", default=manifest["release_tag"], help="GitHub Release tag (default: v1.0.0)")
    ap.add_argument("--out", type=Path, default=ROOT / "downloads", help="Output directory")
    grp = ap.add_mutually_exclusive_group(required=True)
    grp.add_argument("--all", action="store_true", help="Download all 14 final 2D designs")
    grp.add_argument("--design", choices=sorted(ALLOWED_IDS), help="Download one specific design")
    args = ap.parse_args()

    if not REPO_RE.fullmatch(args.repo) or not TAG_RE.fullmatch(args.tag):
        raise ValueError("Invalid --repo or --tag format")

    base_url = f"https://github.com/{args.repo}/releases/download/{args.tag}"
    args.out.mkdir(parents=True, exist_ok=True)
    for entry in manifest["designs"]:
        if args.all or entry["id"] == args.design:
            download_design(entry, base_url, args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
