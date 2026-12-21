#!/usr/bin/env python3
"""Static Zero-Hardcoding & Cleanroom Purity Audit for evolved P&R codebases.

Verifies:
  1. Zero occurrences of benchmark design names in solver source files.
  2. Zero external EDA binary invocations inside solver source code.
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

FORBIDDEN_BENCHMARKS = [
    r"\bbp_fe\b",
    r"\bbp_be\b",
    r"\bbp_multi\b",
    r"\bblack_parrot\b",
    r"\bariane133\b",
    r"\bariane136\b",
    r"\bswerv_wrapper\b",
]

FORBIDDEN_EXTERNAL_TOOLS = [
    r"\bopenroad\b",
    r"\byosys\b",
    r"\bdreamplace\b",
    r"\bklayout\b",
    r"\bmagic\b",
]

SOURCE_EXTS = {".py", ".cpp", ".hpp", ".cc", ".h", ".c", ".sh"}


def audit_directory(target: Path, check_docs: bool = False) -> list[str]:
    if not target.is_dir():
        return [f"[INVALID_TARGET] Directory does not exist: {target}"]
    exts = SOURCE_EXTS | ({".md"} if check_docs else set())
    failures: list[str] = []
    source_scanned = 0
    for p in sorted(target.rglob("*")):
        if p.is_dir() or p.suffix not in exts or "__pycache__" in p.parts:
            continue
        if p.suffix in SOURCE_EXTS:
            source_scanned += 1
        text = p.read_text(encoding="utf-8", errors="replace")
        for lineno, line in enumerate(text.splitlines(), 1):
            for pat in FORBIDDEN_BENCHMARKS:
                if re.search(pat, line, re.IGNORECASE):
                    failures.append(f"[DESIGN_HARDCODE] {p.relative_to(target)}:{lineno}: matched {pat}")
            if p.suffix in SOURCE_EXTS:
                for pat in FORBIDDEN_EXTERNAL_TOOLS:
                    if re.search(pat, line, re.IGNORECASE):
                        failures.append(f"[EXTERNAL_EDA] {p.relative_to(target)}:{lineno}: matched {pat}")
    if source_scanned == 0:
        failures.append(f"[EMPTY_TARGET] Zero source files found under: {target}")
    return failures


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("target", type=Path, help="Codebase directory to audit (e.g., solver/v5)")
    ap.add_argument("--check-docs", action="store_true", help="Also scan markdown documentation")
    args = ap.parse_args()
    failures = audit_directory(args.target, check_docs=args.check_docs)
    if failures:
        print(f"STATIC AUDIT FAILED ({len(failures)} findings):")
        for f in failures[:50]:
            print("  ", f)
        return 1
    print(f"STATIC AUDIT PASSED: {args.target} (no matches for configured benchmark-name or external-tool patterns)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
