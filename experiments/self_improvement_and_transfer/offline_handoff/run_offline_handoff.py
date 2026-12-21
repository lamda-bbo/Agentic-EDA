#!/usr/bin/env python3
"""Section 4.3 Air-Gapped Offline Handoff Workspace Stager.

Stages a clean, non-overlapping workspace for open-weight transfer regimens
on held-out designs (ariane136, swerv_wrapper) matching the controlled setup
(where both ``raw_code`` and ``code_skill`` share the identical
comment/doc-stripped ``raw_code_v5`` base so the 9.3 KB Skill is cleanly isolated):
  1. cold_start: Empty workspace (no solver code, no skill; 8 h for DeepSeek-V4.1-Flash-1214, 4 h for the other four open-weight models)
  2. skill_only: Empty workspace + Astra-authored 9.3 KB SKILL.md (supplementary text-only control, 4 h)
  3. raw_code:   Comment/doc-stripped v5 codebase (via strip_raw_code.py, 4 h)
  4. code_skill: Identical comment/doc-stripped v5 codebase + Astra-authored 9.3 KB SKILL.md (4 h)
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def prepare_workspace(regimen: str, work_dir: Path) -> None:
    if work_dir.exists() or work_dir.is_symlink():
        raise FileExistsError(f"Refusing to overwrite existing workspace: {work_dir}")
    work_r, root_r = work_dir.resolve(), ROOT.resolve()
    if work_r == root_r or root_r.is_relative_to(work_r) or work_r.is_relative_to(root_r):
        raise ValueError("work_dir and repository root must not overlap")
    work_dir.mkdir(parents=True, exist_ok=False)

    v5_src = ROOT / "solver/v5"
    skill_src = ROOT / "skills/eda-pnr-workflow/SKILL.md"

    if regimen == "cold_start":
        return
    if regimen in ("raw_code", "code_skill"):
        subprocess.run(
            [sys.executable, str(Path(__file__).with_name("strip_raw_code.py")), str(v5_src), str(work_dir / "rsi_repo")],
            check=True,
        )
    if regimen in ("skill_only", "code_skill"):
        sdir = work_dir / "skills/eda-pnr-workflow"
        sdir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(skill_src, sdir / "SKILL.md")
    if regimen not in ("cold_start", "skill_only", "raw_code", "code_skill"):
        raise ValueError(f"Unknown regimen: {regimen}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--regimen", choices=["cold_start", "skill_only", "raw_code", "code_skill"], required=True)
    ap.add_argument("--design", choices=["ariane136", "swerv_wrapper"], required=True)
    ap.add_argument("--work-dir", type=Path, required=True, help="New non-existent directory outside repository")
    ap.add_argument("--budget-hours", type=float, default=None, help="Wall-clock budget in hours (default: 8.0 for DeepSeek cold_start, 4.0 otherwise)")
    args = ap.parse_args()

    model_name = os.environ.get("LLM_MODEL", "unset")
    if args.budget_hours is None:
        budget_hours = 8.0 if (args.regimen == "cold_start" and "deepseek" in model_name.lower()) else 4.0
    else:
        budget_hours = args.budget_hours

    prepare_workspace(args.regimen, args.work_dir)
    repo_root = str((args.work_dir / "rsi_repo").resolve()) if args.regimen in ("raw_code", "code_skill") else None
    cfg = {
        "regimen": args.regimen,
        "design": args.design,
        "budget_hours": budget_hours,
        "env": {"REPO_ROOT": repo_root},
        "model": model_name,
        "base_url": os.environ.get("LLM_BASE_URL", "http://127.0.0.1:8000/v1"),
        "api_key_configured": bool(os.environ.get("LLM_API_KEY")),
    }
    (args.work_dir / "handoff_config.json").write_text(json.dumps(cfg, indent=2) + "\n", encoding="utf-8")
    print(f"Staged {args.regimen} workspace at {args.work_dir} (REPO_ROOT={repo_root})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
