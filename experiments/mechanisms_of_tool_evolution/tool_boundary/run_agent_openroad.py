#!/usr/bin/env python3
"""Section 4.4 Tool-Access Case Study: Git C++ vs. Non-C++ Diff Analyzer.

Measures how many C++ source lines vs. Tcl/config lines an autonomous coding
agent modifies in a writable OpenROAD repository checkout.
"""
from __future__ import annotations

import argparse
import json
import subprocess
from pathlib import Path

CPP_SUFFIXES = (".cpp", ".cc", ".cxx", ".c", ".hpp", ".hh", ".hxx", ".h", ".ipp", ".tpp")


def count_cpp_diff_lines(repo_dir: Path, base_ref: str = "HEAD") -> dict:
    proc = subprocess.run(
        ["git", "-C", str(repo_dir), "diff", "--numstat", "-z", "--no-renames", base_ref],
        capture_output=True,
        text=True,
        check=True,
    )
    cpp_added = cpp_deleted = other_added = other_deleted = 0
    touched_cpp = []
    for rec in proc.stdout.split("\0"):
        if not rec:
            continue
        parts = rec.split("\t", 2)
        if len(parts) != 3 or parts[0] == "-":
            continue
        add, dele, path = int(parts[0]), int(parts[1]), parts[2]
        if path.endswith(CPP_SUFFIXES):
            cpp_added += add
            cpp_deleted += dele
            touched_cpp.append(path)
        else:
            other_added += add
            other_deleted += dele

    untracked = subprocess.run(
        ["git", "-C", str(repo_dir), "ls-files", "--others", "--exclude-standard", "-z"],
        capture_output=True,
        text=True,
        check=True,
    )
    untracked_cpp = [p for p in untracked.stdout.split("\0") if p and p.endswith(CPP_SUFFIXES)]
    return {
        "cpp_lines_added": cpp_added,
        "cpp_lines_deleted": cpp_deleted,
        "cpp_files_touched": sorted(set(touched_cpp)),
        "untracked_cpp_files": sorted(untracked_cpp),
        "non_cpp_lines_added": other_added,
        "non_cpp_lines_deleted": other_deleted,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--openroad-repo", type=Path, required=True)
    ap.add_argument("--base-ref", default="HEAD")
    args = ap.parse_args()
    print(json.dumps(count_cpp_diff_lines(args.openroad_repo, args.base_ref), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
