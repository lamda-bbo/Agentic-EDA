# Third-Party Notices and License Boundaries

Original source code, documentation, and engineering skills authored for this project are licensed under the **MIT License** (see `LICENSE`).

This repository **does not redistribute** proprietary commercial EDA software, commercial EDA Tcl scripts, commercial licenses, proprietary parasitic extraction rule files, or third-party PDK distributions.

## Bundled Third-Party Collateral

- `experiments/human_experts_and_open_challenges/ispd2026/solver/asap7_equivalent_cell_list.csv` and the official benchmark reference figures in `experiments/human_experts_and_open_challenges/ispd2026/evaluation/ispd26_score.py` and `results/ispd2026.json` originate from the **ISPD 2026 Contest** (`ABKGroup/ISPD26-Contest`), licensed under the **BSD-3-Clause License**. The complete license text and copyright notice are preserved verbatim in `LICENSES/ISPD26-Contest-BSD-3-Clause.txt`.

## Upstream Benchmarks, Toolchains, and PDKs (Not Bundled)

Users wishing to re-evaluate the released final layouts or re-run the experiment harnesses should obtain the corresponding upstream assets directly under their respective licenses:

1. **OpenROAD-flow-scripts (ORFS)** (`The-OpenROAD-Project/OpenROAD-flow-scripts`) — 2D RISC-V RTL/netlist benchmarks (`bp_fe`, `bp_be`, `swerv_wrapper`, `black_parrot`, `bp_multi`, `ariane133`, `ariane136`) across Nangate45 and ASAP7. Note that the 14 final `.def`/`.v` designs distributed via GitHub Releases are derived from these benchmark netlists and remain subject to upstream benchmark terms rather than the MIT source code license.
2. **Nangate45 Platform** (via `lamda-bbo/Open3DBench` commit `e6d23148beed101b7741960f8aa967544259b0df` / `The-OpenROAD-Project/OpenROAD-flow-scripts`) — the pinned platform directory ships under Apache-2.0 (`PDKv1.3_v2010_12.Apache.CCL`); individual components (originating from Si2 / Nangate Open Cell Library, FreePDK45, and FakeRAM45 macro views) retain their original copyright and trademark notices. Files downloaded locally by `examples/smoke_ng45/prepare_smoke.py` preserve the upstream `LICENSE`, `README.md`, and original file headers and remain outside this repository's MIT license.
3. **ASAP7 Predictive 7nm PDK** (`The-OpenROAD-Project/asap7`) — BSD-3-Clause License.
4. **OpenROAD** (`The-OpenROAD-Project/OpenROAD`) — BSD-3-Clause License.
5. **ISPD 2026 Contest Benchmarks & Evaluation Suite** (`ABKGroup/ISPD26-Contest`) — BSD-3-Clause License (see `LICENSES/ISPD26-Contest-BSD-3-Clause.txt`).
6. **CU-3D** (Wang et al., ASP-DAC 2027) — Reference formulation for legality-aware face-to-face 3D-IC evaluation.
