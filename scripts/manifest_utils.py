#!/usr/bin/env python3
"""Strict manifest validation and byte-bounded SHA-256 stream verification utilities."""
from __future__ import annotations

import hashlib
import re
from pathlib import Path
from typing import Any

ALLOWED_CHIPS = (
    "bp_fe",
    "bp_be",
    "swerv_wrapper",
    "black_parrot",
    "bp_multi",
    "ariane133",
    "ariane136",
)
ALLOWED_NODES = {
    "ng45": ("nangate45", 45),
    "asap7": ("asap7", 7),
}
ALLOWED_IDS = frozenset(f"{node}-{chip}" for node in ALLOWED_NODES for chip in ALLOWED_CHIPS)
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")


def validate_manifest(manifest: dict[str, Any]) -> dict[str, Any]:
    """Validate that manifest encodes exactly the 14 expected designs (28 unique safe files)."""
    if not isinstance(manifest, dict):
        raise ValueError("Manifest root must be a JSON object")
    designs = manifest.get("designs")
    if not isinstance(designs, list) or len(designs) != 14:
        raise ValueError(f"Manifest must list exactly 14 designs (got {len(designs) if isinstance(designs, list) else type(designs)})")
    if manifest.get("design_count") != 14 or manifest.get("file_count") != 28:
        raise ValueError("Manifest design_count/file_count must be 14/28")
    if type(manifest.get("schema_version")) is not int or manifest.get("schema_version") != 1:
        raise ValueError(f"Unsupported manifest schema_version: {manifest.get('schema_version')!r}")
    rtag = manifest.get("release_tag")
    if not isinstance(rtag, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+", rtag):
        raise ValueError(f"Invalid manifest release_tag: {rtag!r}")

    seen_ids: set[str] = set()
    seen_assets: set[str] = set()
    for entry in designs:
        if not isinstance(entry, dict):
            raise ValueError(f"Manifest entry must be an object (got {type(entry)})")
        did = entry.get("id")
        if did not in ALLOWED_IDS or did in seen_ids:
            raise ValueError(f"Unexpected or duplicate design id: {did!r}")
        seen_ids.add(did)
        node_prefix, chip = did.split("-", 1)
        exp_tech, exp_nm = ALLOWED_NODES[node_prefix]
        exp_table = "Table 3"
        if entry.get("technology") != exp_tech or entry.get("node_nm") != exp_nm or entry.get("design") != chip:
            raise ValueError(f"Inconsistent technology/design metadata for {did}")
        if entry.get("paper_table") != exp_table:
            raise ValueError(f"Inconsistent paper_table for {did}: expected {exp_table!r}, got {entry.get('paper_table')!r}")
        if type(entry.get("submission")) is not int or entry["submission"] <= 0:
            raise ValueError(f"Invalid positive integer submission for {did}: {entry.get('submission')!r}")
        if not isinstance(entry.get("selection_stage"), str) or not entry["selection_stage"]:
            raise ValueError(f"Invalid selection_stage for {did}: {entry.get('selection_stage')!r}")
        files = entry.get("files")
        if not isinstance(files, dict) or set(files.keys()) != {"def", "v"}:
            raise ValueError(f"Design {did} must specify exactly 'def' and 'v' files")
        for ext in ("def", "v"):
            meta = files[ext]
            exp_fn = f"{did}.{ext}"
            exp_asset = f"{did}.{ext}.gz"
            if meta.get("filename") != exp_fn or meta.get("asset") != exp_asset:
                raise ValueError(f"Unexpected filename/asset for {did}.{ext}: {meta.get('filename')}, {meta.get('asset')}")
            if exp_asset in seen_assets:
                raise ValueError(f"Duplicate asset name: {exp_asset}")
            seen_assets.add(exp_asset)
            for bkey in ("bytes", "gzip_bytes"):
                val = meta.get(bkey)
                if isinstance(val, bool) or not isinstance(val, int) or val <= 0:
                    raise ValueError(f"Invalid positive integer {bkey} for {did}.{ext}: {val!r}")
            for hkey in ("sha256", "gzip_sha256"):
                hv = meta.get(hkey)
                if not isinstance(hv, str) or not SHA256_RE.fullmatch(hv):
                    raise ValueError(f"Invalid 64-char hex {hkey} for {did}.{ext}")

    if seen_ids != ALLOWED_IDS or len(seen_assets) != 28:
        raise ValueError("Manifest does not cover the exact 14-design / 28-file set")
    return manifest


def ensure_within(root: Path, candidate: Path) -> Path:
    if candidate.is_symlink():
        raise ValueError(f"Refusing symlink path: {candidate}")
    root_r = root.resolve()
    cand_r = candidate.resolve()
    if not cand_r.is_relative_to(root_r):
        raise ValueError(f"Path escapes root boundary: {candidate}")
    return cand_r


def copy_verified(src, dst, expected_sha: str, expected_bytes: int) -> None:
    if not SHA256_RE.fullmatch(expected_sha):
        raise ValueError(f"Invalid SHA-256 digest: {expected_sha}")
    if expected_bytes <= 0:
        raise ValueError(f"Invalid expected_bytes: {expected_bytes}")
    h = hashlib.sha256()
    total = 0
    while chunk := src.read(1 << 20):
        total += len(chunk)
        if total > expected_bytes:
            raise ValueError(f"Stream exceeded expected byte size ({expected_bytes})")
        h.update(chunk)
        if dst is not None:
            dst.write(chunk)
    if total != expected_bytes or h.hexdigest() != expected_sha:
        raise ValueError(f"Integrity verification failed (got {total} B, {h.hexdigest()})")
