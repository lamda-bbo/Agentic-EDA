<div align="center">

<h1>LLM Agents Can Beat Commercial EDA Tool from Scratch</h1>

<p align="center">
  Ming Chen<sup>1,‡</sup>, Chengrui Gao<sup>1,‡</sup>, Rong-Xi Tan<sup>1,‡,†</sup>, Peng Xie<sup>1,‡</sup>, Ruo-Tong Chen<sup>1</sup>, Xi Lin<sup>1</sup>,<br/>
  Haoyuan Xu<sup>1</sup>, Haopu Shang<sup>1</sup>, Siyuan Xu<sup>2</sup>, Mingxuan Yuan<sup>2</sup>, Ke Xue<sup>1,*</sup>, Chao Qian<sup>1,*</sup><br/>
  <b><sup>1</sup> State Key Laboratory of Novel Software Technology, Nanjing University, China</b><br/>
  <b>School of Artificial Intelligence, Nanjing University, China</b><br/>
  <b><sup>2</sup> Huawei Noah's Ark Lab</b><br/>
  <sub><sup>‡</sup> Equal Contribution &nbsp;·&nbsp; <sup>†</sup> Technical Lead &nbsp;·&nbsp; <sup>*</sup> Corresponding Authors</sub>
</p>

<p align="center">
  <img src="./assets/overview.png" alt="Developing Physical Design Tools from Scratch with Independent PPA Evaluation" width="96%" />
</p>

<p align="center">
  <a href="./paper/Agentic-EDA.pdf"><img alt="Paper PDF" src="./assets/badges/paper-pdf.svg" /></a>
  <a href="https://github.com/lamda-bbo/Agentic-EDA/releases/tag/v1.0.0"><img alt="Release v1.0.0" src="./assets/badges/release-v1.0.0.svg" /></a>
  <a href="./artifacts/README.md"><img alt="14 Final 2D Designs" src="./assets/badges/designs-14.svg" /></a>
  <a href="./solver/v5/README.md"><img alt="v5 Tool and Engineering Guide" src="./assets/badges/solver-v5.svg" /></a>
  <a href="./LICENSE"><img alt="License MIT" src="./assets/badges/license-mit.svg" /></a>
</p>

<p align="center">
  <a href="#news">📢 News</a> •
  <a href="#introduction">📖 Introduction</a> •
  <a href="#released-artifacts">📦 Artifacts</a> •
  <a href="#results">📊 Main Results</a>
</p>
<p align="center">
  <a href="#getting-started">🚀 Getting Started</a> •
  <a href="#repository-structure">🗂️ Repository Structure</a> •
  <a href="#acknowledgement">✨ Acknowledgement</a> •
  <a href="#citation">📝 Citation</a>
</p>

</div>

---

<a id="news"></a>
## 📢 News

- **[2026/12]** 📄 Our paper [**LLM Agents Can Beat Commercial EDA Tool from Scratch**](./paper/Agentic-EDA.pdf) ([PDF](./paper/Agentic-EDA.pdf)) is now available.
- **[2026/12]** 🎉 We release **Agentic EDA `v1.0.0`**, including all 14 final routed 2D RISC-V layouts ([Release `v1.0.0`](https://github.com/lamda-bbo/Agentic-EDA/releases/tag/v1.0.0)), the evolved physical design tool (`solver/v5`), the distilled engineering guide (`SKILL.md`), the ISPD 2026 timing optimizer, and our evaluation scripts.

---

<a id="introduction"></a>
## 📖 Introduction

In chip physical design, commercial EDA suites typically produce higher-quality layouts than open-source tools such as OpenROAD, and most AI-for-EDA methods focus on tuning scripts or flow parameters without changing the underlying placement and routing algorithms.

In this paper, we ask whether LLM agents can **design and implement full-chip physical design tools from scratch** without relying on existing placement or routing engines, and show that the resulting tools outperform both OpenROAD and a leading commercial flow:

1. **Surpassing existing EDA tools (Section 4.2).** Guided solely by PPA and verification feedback, GPT-6.3-Astra develops separate C++ physical design tools for seven RISC-V designs at 45 nm and 7 nm. All 14 final layouts pass Double CEC with zero physical DRC and electrical DRV violations, and outperform both OpenROAD and the commercial flow on all five PPA metrics. Our tools meet setup timing on 12 of the 14 pairs, compared with 10 for the commercial flow and 1 for OpenROAD.
2. **Self-improvement and transfer to open-weight models (Section 4.3).** Across five public 45 nm designs, the agent continually refines a shared scaffold consisting of the tool codebase (`v5`) and a playbook of engineering skills (`SKILL.md`). With this scaffold, GPT-6.3-Astra beats the commercial flow on both held-out designs, with a 1.81× speedup on `ariane136` (excluding prior development). Reusing the same scaffold lets all five in-house open-weight models produce DRC-free layouts on `ariane136`; starting from scratch, none of the five models produces a legal, fully routed layout on either design.
3. **Mechanisms behind EDA tool evolution (Section 4.4).** Developing the entire flow in a single codebase lets the agent use downstream routing congestion and post-route parasitics to guide upstream placement and logic resynthesis. The gains hold against 12 high-effort commercial tuning runs (1.56× setup–power hypervolume on `bp_multi`) and persist when logic resynthesis is disabled in both flows. On `ariane136`, our from-scratch tool also outperforms `Agent+OpenROAD`, improving setup WNS by 678 ps and reducing total power by 4.7 mW (1.95× setup–power hypervolume).
4. **Open contest and face-to-face 3D stacking (Section 4.5).** Developed in eight hours on the eight public benchmarks, a single unmodified timing optimizer beats the ISPD 2026 human winner on all 12 benchmarks (1,558.95 vs. 1,438.06). On 17-layer face-to-face 3D ICs with roughly 40% smaller per-die area than commercial 2D, all eight layouts pass all 14 verification checks. Five match or improve upon the commercial 2D baseline in setup timing, power, and routed wirelength with nonnegative hold slack.

### Comparison with Prior Agentic EDA Approaches (Table 1)

| Method | Focus / Scope | Full PD | Comm. Eval. | Tool Code | From-Scratch Tool |
|---|---|:---:|:---:|:---:|:---:|
| ***(i) Flow Orchestration & Parameter Optimization*** | | | | | |
| ChatEDA ([Wu et al., 2024](https://arxiv.org/abs/2308.10204)) | OpenROAD flow scripting & DSE | ✅ | ❌ | ❌ | ❌ |
| ORFS-agent ([Ghose et al., 2025](https://arxiv.org/abs/2506.08332)) | OpenROAD parameter tuning | ✅ | ❌ | ❌ | ❌ |
| MCP4EDA ([Wang et al., 2025](https://arxiv.org/abs/2507.19570)) | OpenLane backend-aware synthesis | ✅ | ❌ | ❌ | ❌ |
| AgenticPD ([Ren et al., 2027](https://arxiv.org/abs/2607.04758)) | Stage-aware OpenROAD optimization | ✅ | ❌ | ❌ | ❌ |
| OpenLayout ([Li et al., 2026](https://arxiv.org/abs/2611.18517)) | Skill-guided commercial 28nm PD | ✅ | ✅ | ❌ | ❌ |
| ***(ii) Layout Planning & Physical Design Repair*** | | | | | |
| RSR ([Ouyang et al., 2026](https://arxiv.org/abs/2603.13767)) | Commercial post-route ECO | ❌ | ✅ | ❌ | ❌ |
| AgenticECO ([Ren et al., 2027](https://arxiv.org/abs/2608.03738)) | TaiWei 3D post-route ECO | ❌ | ❌ | ~ | ❌ |
| MAGE ([Kahng et al., 2026](https://arxiv.org/abs/2607.18536)) | Multimodal macro placement | ❌ | ✅ | ❌ | ❌ |
| ***(iii) EDA Tool Modification & Synthesis*** | | | | | |
| EvoPlace ([Yao et al., 2026](https://arxiv.org/abs/2504.17801)) | DREAMPlace GP algorithm evolution | ❌ | ❌ | ✅ | ❌ |
| AuDoPEDA ([Ghose et al., 2026](https://arxiv.org/abs/2601.06268)) | OpenROAD source-code evolution | ✅ | ❌ | ✅ | ❌ |
| Nex-IC ([Nex-AGI, 2026](https://github.com/sii-nex/Nex-IC)) | OpenROAD RTL-to-GDS acceleration | ✅ | ❌ | ✅ | ❌ |
| MacroAgent ([Jiang et al., 2026](https://arxiv.org/abs/2608.24946)) | Macro legalization algorithm synthesis | ❌ | ✅ | ✅ | ❌ |
| [Gao (2026)](https://arxiv.org/abs/2612.17479) | Native Rust EDA toolchain rebuilding | ✅ | ❌ | ✅ | ~ |
| [**Ours**](./paper/Agentic-EDA.pdf) | **From-scratch 2D/3D PD tool** | **✅** | **✅** | **✅** | **✅** |

*✅: full support, ~: partial support, ❌: no support. Full PD spans placement, CTS, and routing. Comm. Eval. denotes evaluation with commercial tools. Tool Code covers algorithm changes beyond scripting. From-Scratch Tool excludes reference implementations and external physical design engines.*

---

<a id="released-artifacts"></a>
## 📦 Released Artifacts

Code, verification interfaces, scoring scripts, and JSON summaries are in this repository; the paper PDF and the 14 final routed 2D layouts (218.5 MB compressed, SHA-256 verified) are attached to [GitHub Release `v1.0.0`](https://github.com/lamda-bbo/Agentic-EDA/releases/tag/v1.0.0).

| Artifact | Contents | Location |
|---|---|---|
| **Paper PDF** | Full manuscript (34 pages) | [`paper/Agentic-EDA.pdf`](./paper/Agentic-EDA.pdf) |
| **14 Final 2D Layouts** | 7 Nangate45 (45 nm) + 7 ASAP7 (7 nm) `final.def` & `final.v` (28 files) | [`Release v1.0.0`](https://github.com/lamda-bbo/Agentic-EDA/releases/tag/v1.0.0) · [`artifacts/`](./artifacts/README.md) |
| **Evolved Tool Codebase (`v5`)** | C++17 / Python / Bash physical design tool (135 files, 12,610 C++ LOC) | [`solver/v5/`](./solver/v5/README.md) |
| **Engineering Guide (`SKILL.md`)** | Playbook of engineering skills distilled by GPT-6.3-Astra for transfer | [`skills/eda-pnr-workflow/`](./skills/eda-pnr-workflow/SKILL.md) |
| **ISPD 2026 Timing Optimizer** | C++20 / OpenMP buffering & sizing tool (`main.cpp` + 24 headers) | [`experiments/.../ispd2026/solver/`](./experiments/human_experts_and_open_challenges/ispd2026/solver/README.md) |
| **Experiment & Verification Code** | Scripts for Sections 4.2–4.5, `SignoffBackend`, OpenROAD check adapter, JSON results | [`experiments/`](./experiments/) · [`verification/`](./verification/) · [`RESULTS.md`](./RESULTS.md) |

See [`RELEASE_SCOPE.md`](./RELEASE_SCOPE.md) for what is included and excluded (no intermediate layouts, commercial EDA scripts, raw trajectories, or proprietary PDKs).

---

<a id="results"></a>
## 📊 Main Results

Complete per-design numbers (Paper Tables 1–8, Figure 3, and Appendix Figure 5) are in [`RESULTS.md`](./RESULTS.md) and [`results/`](./results/).

### 1. Full-Chip 2D Physical Design at 45 nm and 7 nm (Section 4.2)

| Technology Node | Method | Meets Setup ↑ | Zero DRC & DRV ↑ | Avg. Setup WNS (ns) ↑ | Avg. Power (mW) ↓ | Avg. rWL (mm) ↓ |
|---|---|---:|---:|---:|---:|---:|
| **Nangate45 (45 nm)**<br>7 ORFS designs, 24 h | OpenROAD | 0 / 7 | 0 / 7 | -3.072 | 341.6 | 4,854.8 |
| | Commercial | 4 / 7 | 1 / 7 | -0.077 | 300.1 | 3,160.4 |
| | **Ours (From Scratch)** | **6 / 7** | **7 / 7** | **+0.310** | **297.3** | **3,020.4** |
| **ASAP7 (7 nm)**<br>7 ORFS designs, 8 h | OpenROAD | 1 / 7 | 0 / 7 | -0.246 | 88.0 | 1,115.8 |
| | Commercial | 6 / 7 | 5 / 7 | -0.009 | 81.3 | 872.6 |
| | **Ours (From Scratch)** | **6 / 7** | **7 / 7** | **+0.787** | **80.8** | **795.1** |

Each final layout undergoes a post-budget DRV-closure stage without external EDA tools. Only `bp_multi` misses setup timing (-0.254 ns at 45 nm, -0.017 ns at 7 nm). [Full 42-row Table 3 →](./RESULTS.md#table-3)

### 2. Self-Improvement Across Chips and Open-Weight Transfer (Section 4.3)

<p align="center">
  <img src="./assets/rsi_evolution.png" alt="Figure 2: Transfer to ariane136 across continually developed versions v1–v5" width="96%" />
</p>

<p align="center">
  <img src="./assets/open_weight_transfer.png" alt="Table 6: Transfer to five open-weight models with Tool Codebase Only vs. Tool Codebase + Skill" width="96%" />
</p>

- **Continual development (`v1` → `v5`).** On the initial design `bp_fe`, the frozen `v5` tool still beats the commercial flow in 195.2 s without further LLM calls (no forgetting). Adapting from the `v5` scaffold beats the commercial flow on all five PPA metrics in **71.9 min (1.81×)** on `ariane136` and **154.4 min (0.65×)** on `swerv_wrapper`, excluding prior development on the five public designs.
- **Open-weight models.** With `solver/v5` and `SKILL.md` (4 h per design), all five open-weight models reach zero DRC on `ariane136` and four beat commercial setup slack. Across both held-out designs, MiniMax-M4 + Skill reaches a pooled score of **79.5** vs. **72.7** for the commercial flow, whereas starting from scratch none of the five models produces a legal, fully routed layout on either design. [Full Tables 4–6 →](./RESULTS.md#table-4)

### 3. Mechanisms Behind EDA Tool Evolution (Section 4.4)

<p align="center">
  <img src="./assets/tool_evolution_ablations.png" alt="Figure 4: Ablation studies at 45 nm: commercial tuning, logic resynthesis, and Agent+OpenROAD" width="96%" />
</p>

On `bp_multi`, our single layout gives **1.56×** the setup–power hypervolume of the Pareto front formed by all seven commercial runs relative to (-1 ns, 900 mW). Disabling logic resynthesis in both flows preserves our timing lead on both `swerv_wrapper` and `bp_multi`. On `ariane136`, our from-scratch tool outperforms `Agent+OpenROAD` by **678 ps** in setup WNS and **4.7 mW** in total power (**1.95×** setup–power hypervolume relative to (-1 ns, 300 mW)). [Details & Figure 3 →](./RESULTS.md#section-4-4)

### 4. ISPD 2026 Contest and Face-to-Face 3D ICs (Section 4.5)

| Benchmark | Scope | Reference | Ours | Outcome |
|---|---|---|---|---|
| **ISPD 2026 Contest** | 8 public + 4 hidden designs (up to 1.5M cells) | Human Winner: 1,438.06<br>Baseline: 1,107.55 | **1,558.95** | Wins all 12/12 benchmarks (+120.89 total; +62.61 on hidden) |
| **Face-to-Face 3D ICs** | 17-layer ASAP7 (5 tool-assisted, 3 from-scratch) | Commercial 2D<br>(39.4–40.0% smaller per-die area) | **8/8 pass all 14 checks** | 5/8 match or beat 2D in setup, power & rWL with hold ≥ 0 (1/8 meets setup) |

[Full Table 7, Table 8, and Appendix Figure 5 →](./RESULTS.md#table-7)

---

<a id="getting-started"></a>
## 🚀 Getting Started

### Clone, Test, and Print Summary Tables

```bash
git clone https://github.com/lamda-bbo/Agentic-EDA.git
cd Agentic-EDA

# Run unit, scoring, and audit tests (normal and -O)
python3 -B -m unittest discover -s tests -v
python3 -B -O -m unittest discover -s tests -v
python3 -B -O experiments/human_experts_and_open_challenges/ispd2026/evaluation/ispd26_score.py --self-test

# Print summary tables from results/*.json
python3 -B scripts/reproduce_tables.py
```

### Download and Verify the 14 Final 2D Layouts

No EDA tools are needed to download and check the SHA-256 checksums of the compressed and decompressed `.def`/`.v` files:

```bash
python3 scripts/download_artifacts.py --repo lamda-bbo/Agentic-EDA --all
python3 scripts/verify_artifacts.py --dir downloads --mode extracted

# Or download a single design-node pair:
python3 scripts/download_artifacts.py --repo lamda-bbo/Agentic-EDA --design asap7-ariane136
```

### Verification and Running the Released Tools

See [`REPRODUCIBILITY.md`](./REPRODUCIBILITY.md) for the expected `DATA/` layout (`case.json`, `input.def`, Verilog, SDC, LEF/Liberty) and custom `SignoffBackend` setup. The bundled OpenROAD adapter provides a local sanity check and does not replace independent commercial signoff and Double CEC.

```bash
# Integrity check on downloaded final layouts (add --mode evaluate --backend openroad --collateral-root ... for local OpenROAD check)
python3 experiments/tool_comparison/evaluate_finals.py --downloads downloads --mode integrity

# Structural check for the logic-resynthesis-disabled ablation (pair with independent Double CEC)
python3 experiments/mechanisms_of_tool_evolution/zero_logic_rewrite/run_e3a_check.py \
  --golden /path/to/golden.v --candidate /path/to/candidate/final.v

# Static check on solver/v5 (no benchmark-name or external-tool literals)
python3 verification/common/static_audit.py solver/v5

# Recompute 3D-IC Pareto comparison from recorded per-run qualification flags
python3 experiments/human_experts_and_open_challenges/cu3d/evaluate_3d_protocol.py

# Prepare self-contained 4-bank / 19-bank NG45 smoke inputs (see examples/smoke_ng45/README.md)
python3 -B examples/smoke_ng45/prepare_smoke.py --work-dir /tmp/smoke_ng45

# Run the evolved v5 physical design tool (Linux/WSL2, g++ C++17, Python 3.10+)
bash solver/v5/run_pnr.sh /path/to/DATA /path/to/OUT

# Stage a workspace for open-weight model transfer (v5 + SKILL.md)
python3 experiments/self_improvement_and_transfer/offline_handoff/run_offline_handoff.py \
  --regimen code_skill --design ariane136 --work-dir /tmp/handoff_ariane136

# Build and run the ISPD 2026 C++20/OpenMP timing optimizer
cd experiments/human_experts_and_open_challenges/ispd2026/solver && make -B
bash run.sh <input_dir> <platform_dir> <output_dir> <top_module>
```

---

<a id="repository-structure"></a>
## 🗂️ Repository Structure

```text
.
├── paper/                                          # Paper PDF (Agentic-EDA.pdf)
├── assets/                                         # Paper figures and local SVG badges
├── artifacts/                                      # Release v1.0.0 manifest.json and SHA-256 checksums
├── solver/v5/                                      # Evolved C++17/Python physical design tool (135 files, 12.6K C++ LOC)
├── examples/smoke_ng45/                            # Script-only NG45 synthetic smoke quickstart (no PDKs bundled)
├── skills/eda-pnr-workflow/                        # Distilled engineering guide (SKILL.md)
├── experiments/
│   ├── tool_comparison/                            # Section 4.2: final-layout evaluator and OpenROAD baseline runner
│   ├── self_improvement_and_transfer/              # Section 4.3: frozen evaluation, pairwise transfer, and open-weight staging
│   ├── mechanisms_of_tool_evolution/               # Section 4.4: commercial sweep analyzer, logic-lock check, and OpenROAD diff audit
│   └── human_experts_and_open_challenges/          # Section 4.5: ISPD 2026 optimizer/scorer and 3D-IC evaluation script
├── verification/                                   # SignoffBackend interface, OpenROAD sanity adapter, and scoring utilities
├── results/                                        # Structured JSON results for Paper Tables 3 and 5–8
├── scripts/                                        # Artifact downloader, checksum verifier, and table printer
├── tests/test_release_suite.py                     # Unit, scoring, compilation, and audit tests
├── RESULTS.md                                      # Complete Paper Tables 1–8 and Appendix Figure 5
├── RELEASE_SCOPE.md / REPRODUCIBILITY.md           # Release scope and reproducibility instructions
└── CITATION.cff / LICENSES/ / SECURITY.md          # Citation metadata, third-party notices, and security policy
```

---

<a id="acknowledgement"></a>
## ✨ Acknowledgement

This work was conducted at the **State Key Laboratory of Novel Software Technology** and the **School of Artificial Intelligence, Nanjing University, China** (**LAMDA Group**, [LAMDA-BBO](https://github.com/lamda-bbo)).

Our 2D physical design benchmarks build upon [OpenROAD / OpenROAD-flow-scripts (ORFS)](https://github.com/The-OpenROAD-Project/OpenROAD-flow-scripts), with evaluation methodology following [Open3DBench](https://github.com/lamda-bbo/Open3DBench), post-placement timing optimization from the [ISPD 2026 Contest](https://github.com/ABKGroup/ISPD26-Contest), and face-to-face 3D IC protocols adapted from [CU-3D](https://arxiv.org/abs/2611.11475). Third-party notices are in [`THIRD_PARTY_NOTICES.md`](./THIRD_PARTY_NOTICES.md) and [`LICENSES/`](./LICENSES/).

---

<a id="citation"></a>
## 📝 Citation

```bibtex
@misc{chen2026agenticeda,
  title={LLM Agents Can Beat Commercial EDA Tool from Scratch},
  author={Chen, Ming and Gao, Chengrui and Tan, Rong-Xi and Xie, Peng and Chen, Ruo-Tong and Lin, Xi and Xu, Haoyuan and Shang, Haopu and Xu, Siyuan and Yuan, Mingxuan and Xue, Ke and Qian, Chao},
  year={2026},
  howpublished={\url{https://github.com/lamda-bbo/Agentic-EDA}}
}
```
