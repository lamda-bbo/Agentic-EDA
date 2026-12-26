# Release Scope and Provenance

This release accompanies the paper *"LLM Agents Can Beat Commercial EDA Tool from Scratch"*.

## What Is Included

1. **Final Main-Experiment 2D Layouts (14 Designs / 28 Files, via GitHub Releases)**:
   - **45 nm Planar (Nangate45, Paper Table 3)**: `bp_fe`, `bp_be`, `swerv_wrapper`, `black_parrot`, `bp_multi`, `ariane133`, `ariane136` (`final.def` + `final.v`, zero physical DRC and electrical DRV violations, Double CEC pass).
   - **7 nm FinFET (ASAP7, Paper Table 3)**: `bp_fe`, `bp_be`, `swerv_wrapper`, `black_parrot`, `bp_multi`, `ariane133`, `ariane136` (`final.def` + `final.v`, zero physical DRC and electrical DRV violations, Double CEC pass).
   - Every file is deterministically gzipped (`gzip` level 9, `mtime=0`, empty filename header) and bound by dual 64-character SHA-256 digests (`artifacts/SHA256SUMS` for `.gz` archives and `artifacts/SHA256SUMS.raw` for decompressed `.def`/`.v` files, verified directly against the immutable signoff records of the exact submissions reported in Table 3 of the paper).
2. **Final Continually Evolved Solver Codebase (`solver/v5/`)**:
   - Complete design-agnostic C++17 / Python / Bash full-chip P&R solver evolved sequentially across five public 45nm designs (`bp_fe -> bp_be -> black_parrot -> ariane133 -> bp_multi`, 134 source/doc/tool files + `MANIFEST.json`, 12,610 C++ LOC; passes our static pattern audit for benchmark-name and external-tool literals).
   - Public release uses vendor-neutral signoff field names in `tools/metrics.py` and `tools/verify_pair.py`, ships with a verifiable `MANIFEST.json` checksum index, and includes the public-release hardening notes recorded in `solver/v5/MANIFEST.json`.
3. **Distilled Engineering Guide (`skills/eda-pnr-workflow/SKILL.md`)**:
   - The engineering guide authored by GPT-6.3-Astra used in Section 4.3 open-weight transfer experiments (`Tool Codebase + Skill` across DeepSeek-V4.1-Flash-1214, MiniMax-M4, Kimi-K3.1-Pro, MiMo-V2.6-Pro, and Hy4).
   - Public edition uses vendor-neutral signoff and path placeholders while preserving all algorithmic and workflow instructions verbatim.
4. **ISPD 2026 Post-Placement Timing Optimizer (`experiments/human_experts_and_open_challenges/ispd2026/solver/`)**:
   - Complete C++20/OpenMP buffering and sizing tool (`main.cpp`, **24** `.h` headers, `Makefile`, `run.sh`, `README.md`, `asap7_equivalent_cell_list.csv`), achieving 1,558.95 across all 12 official benchmarks (12/12 over the human winner). Prebuilt binary (`opt`) is omitted; build cleanly via `make -B`.
5. **Experiment Scripts, Verification Utilities & Abstract Signoff Interface (`experiments/`, `verification/`, `results/`, `scripts/`)**:
   - Sanitized scripts across Sections 4.2–4.5 (OpenROAD 26Q4 baseline runner, final-artifact verifier, commercial sweep profiles & analyzer, logic-resynthesis lock structural pre-check, OpenROAD C++ diff analyzer, continual-development zero-shot evaluator, static audit, comment-stripped Raw-Code builder, open-weight workspace stager, ISPD 2026 runner & scorer, and face-to-face 3D 14-gate specification & Pareto scorer).
   - Clean `SignoffBackend` protocol (`verification/backends/interface.py`) plus an OpenROAD open-source DEF sanity-check adapter.
   - Self-contained NG45 smoke quickstart (`examples/smoke_ng45/`): script and SHA-256 manifests only (no PDK files or pre-generated layouts bundled).

## What Is Explicitly Excluded

- **No intermediate layouts**: All intermediate submissions, solver scratch dumps (`routing.bin`, `route.db`, `best.layout`), and stage-by-stage layouts are excluded.
- **No commercial EDA tool backends or scripts**: No commercial Tcl flows, commercial log files, or license configurations are included. Users with valid licenses may plug in their own evaluator via `SignoffBackend`. A standardized open-source benchmark suite is under development (see Section 5 of the paper).
- **No Section 4.2 single-chip `work/` workspaces or `v1-v4` intermediate snapshots**: `solver/v5/` is the standalone continually evolved shared solver; it is distinct from the per-chip from-scratch Section 4.2 runs and does not claim to bit-reproduce Section 4.2's 14 independent runs.
- **No Section 4.5 3D-IC layout files** in this initial release (3D-IC verification gate definitions and Pareto scoring from recorded qualification flags are provided).
- **No raw agent trajectories, non-Astra distilled skills, or proprietary PDKs or extraction rule files**.
