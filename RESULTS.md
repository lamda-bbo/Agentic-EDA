# Complete Experimental Results (Paper Tables 1–8 & Appendix Figures)

This document contains the complete per-design tables and figures from *"LLM Agents Can Beat Commercial EDA Tool from Scratch"*. Structured JSON summaries live under [`results/`](./results/) and can be printed via `python3 -B scripts/reproduce_tables.py`.

---

<a id="table-1"></a>
## Paper Table 1 — Comparison with Prior Agentic EDA Works (Sec. 2)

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

*(✅: full support, ~: partial/qualified, ❌: no support. **Full PD**: spans placement, CTS, and routing. **Comm. Eval.**: evaluated with commercial tools. **Tool Code**: algorithm changes beyond scripting. **From-Scratch Tool**: excludes reference implementations and external physical design engines.)*

---

<a id="table-2"></a>
## Paper Table 2 — General Experimental Settings & Benchmark Suite (Sec. 4.1)

| Design | T_clk (ns) | Macros | 45 nm Cells / Nets | 7 nm Cells / Nets |
|---|---:|---:|---:|---:|
| `bp_fe` | 1.8 | 11 | 24,054 / 30,360 | 24,002 / 25,917 |
| `bp_be` | 2.6 | 10 | 44,838 / 57,625 | 45,119 / 47,005 |
| `swerv_wrapper` | 2.0 | 28 | 86,212 / 102,024 | 84,795 / 86,269 |
| `bp_multi` | 0.8 | 26 | 89,462 / 112,265 | 84,333 / 86,753 |
| `black_parrot` | 2.0 | 24 | 135,257 / 166,131 | 132,505 / 134,694 |
| `ariane133` | 4.0 | 133 | 156,447 / 194,681 | 162,607 / 164,952 |
| `ariane136` | 3.0 | 136 | 156,419 / 194,701 | 141,445 / 143,838 |

---

<a id="table-3"></a>
## Paper Table 3 — Comparison with Open-Source and Commercial EDA Tools (Sec. 4.2)

All 14 final layouts reflect the development budget (24 h at 45 nm, 8 h at 7 nm) followed by the separate post-budget electrical-DRV closure stage (Sec. 4.2 & Appendix B), passing formal equivalence checking (Double CEC) with **zero physical DRC and electrical DRV violations**. Full structured numbers live in [`results/tool_comparison_ng45.json`](./results/tool_comparison_ng45.json) and [`results/tool_comparison_asap7.json`](./results/tool_comparison_asap7.json).

### Part A — 45 nm Planar (`Nangate45`)

| Design (T_clk, Macros) | Method | Setup (ns) ↑ | Hold (ns) ↑ | Power (mW) ↓ | Area (µm²) ↓ | rWL (mm) ↓ | DRC / Cap / Tran ↓ |
|---|---|---:|---:|---:|---:|---:|---:|
| `bp_fe` (1.8 ns, 11M) | OpenROAD | `-1.138` | `-0.062` | 129.37 | 211,032 | 1,738.1 | 0 / 144 / 768 |
| | Commercial | `+0.015` | `+0.079` | 116.89 | 206,345 | 1,409.1 | 0 / 2 / 0 |
| | **Ours** | **`+0.143`** | **`+0.089`** | **113.99** | **204,718** | **1,406.0** | **0 / 0 / 0** |
| `bp_be` (2.6 ns, 10M) | OpenROAD | `-1.609` | `+0.037` | 136.05 | 250,914 | 3,155.3 | 0 / 166 / 66 |
| | Commercial | `+0.002` | `+0.051` | 116.49 | 242,757 | 2,305.6 | 0 / 3 / 0 |
| | **Ours** | **`+0.054`** | **`+0.064`** | **116.09** | **238,751** | **2,254.6** | **0 / 0 / 0** |
| `swerv_wrapper` (2.0 ns, 28M) | OpenROAD | `-0.793` | `-0.140` | 313.84 | 662,199 | 4,686.4 | 0 / 258 / 520 |
| | Commercial | `+0.051` | `+0.012` | 267.31 | 641,905 | 3,119.2 | 0 / 4 / 0 |
| | **Ours** | **`+0.228`** | **`+0.051`** | **265.71** | **641,835** | **3,068.7** | **0 / 0 / 0** |
| `black_parrot` (2.0 ns, 24M) | OpenROAD | `-12.499` | `+0.041` | 427.57 | 622,267 | 5,750.0 | 0 / 148 / 1,256 |
| | Commercial | `-0.016` | `+0.020` | 361.77 | 597,535 | 3,636.6 | 0 / 26 / 0 |
| | **Ours** | **`+0.428`** | **`+0.079`** | **358.92** | **589,058** | **3,458.1** | **0 / 0 / 0** |
| `bp_multi` (0.8 ns, 26M) | OpenROAD | `-2.323` | `-0.533` | 828.27 | 550,704 | 4,374.1 | 0 / 12 / 14 |
| | Commercial | `-0.690` | `+0.025` | 743.15 | 543,057 | 3,025.3 | 0 / 0 / 0 |
| | **Ours** | **`-0.254`** | **`+0.058`** | **741.14** | **535,729** | **3,020.0** | **0 / 0 / 0** |
| `ariane133` (4.0 ns, 133M) | OpenROAD | `-1.055` | `-0.819` | 237.84 | 756,225 | 6,822.7 | 0 / 409 / 17,969 |
| | Commercial | `+0.207` | `-0.033` | 214.72 | 737,650 | 4,289.5 | 0 / 2 / 0 |
| | **Ours** | **`+0.781`** | **`+0.021`** | **212.56** | **710,033** | **3,922.7** | **0 / 0 / 0** |
| `ariane136` (3.0 ns, 136M) | OpenROAD | `-2.085` | `-0.032` | 318.18 | 780,836 | 7,456.9 | 0 / 323 / 6,305 |
| | Commercial | `-0.108` | `-0.042` | 280.51 | 748,011 | 4,337.7 | 0 / 8 / 0 |
| | **Ours** | **`+0.789`** | **`+0.091`** | **272.94** | **717,189** | **4,012.7** | **0 / 0 / 0** |

### Part B — 7 nm FinFET (`ASAP7`)

| Design (T_clk, Macros) | Method | Setup (ns) ↑ | Hold (ns) ↑ | Power (mW) ↓ | Area (µm²) ↓ | rWL (mm) ↓ | DRC / Cap / Tran ↓ |
|---|---|---:|---:|---:|---:|---:|---:|
| `bp_fe` (1.8 ns, 11M) | OpenROAD | `+0.057` | `+0.035` | 27.88 | 16,237 | 458.6 | 1,720 / 0 / 31 |
| | Commercial | `+0.007` | `+0.022` | 25.51 | 15,737 | 392.9 | 0 / 0 / 0 |
| | **Ours** | **`+0.816`** | **`+0.042`** | **23.87** | **15,471** | **359.5** | **0 / 0 / 0** |
| `bp_be` (2.6 ns, 10M) | OpenROAD | `-0.202` | `-0.035` | 22.32 | 17,549 | 716.7 | 2,909 / 0 / 73 |
| | Commercial | `+0.003` | `+0.022` | 19.61 | 16,768 | 588.2 | 0 / 0 / 0 |
| | **Ours** | **`+0.651`** | **`+0.030`** | **19.42** | **16,567** | **557.5** | **0 / 0 / 0** |
| `swerv_wrapper` (2.0 ns, 28M) | OpenROAD | `-0.022` | `-0.026` | 59.23 | 46,666 | 1,258.0 | 6,828 / 0 / 534 |
| | Commercial | `+0.007` | `0.000` | 53.51 | 44,891 | 982.8 | 0 / 0 / 0 |
| | **Ours** | **`+0.693`** | **`+0.034`** | **53.19** | **44,888** | **906.8** | **0 / 0 / 0** |
| `black_parrot` (2.0 ns, 24M) | OpenROAD | `-0.170` | `-0.016` | 71.46 | 43,090 | 1,257.7 | 8,460 / 0 / 104 |
| | Commercial | `+0.004` | `+0.004` | 62.48 | 41,546 | 1,044.8 | 0 / 0 / 0 |
| | **Ours** | **`+0.447`** | **`+0.032`** | **61.68** | **41,267** | **922.2** | **0 / 0 / 0** |
| `bp_multi` (0.8 ns, 26M) | OpenROAD | `-0.910` | `-0.468` | 150.85 | 37,396 | 1,104.4 | 4,424 / 0 / 164 |
| | Commercial | `-0.172` | `0.000` | 134.42 | 35,713 | 884.0 | 0 / 0 / 2 |
| | **Ours** | **`-0.017`** | **`+0.017`** | **134.05** | **35,634** | **808.6** | **0 / 0 / 0** |
| `ariane133` (4.0 ns, 133M) | OpenROAD | `-0.093` | `-0.226` | 122.71 | 41,429 | 1,581.1 | 10,862 / 100 / 16,270 |
| | Commercial | `+0.076` | `0.000` | 117.99 | 37,892 | 1,135.8 | 0 / 0 / 1 |
| | **Ours** | **`+1.678`** | **`+0.037`** | **117.83** | **37,490** | **995.2** | **0 / 0 / 0** |
| `ariane136` (3.0 ns, 136M) | OpenROAD | `-0.381` | `-0.061` | 161.30 | 39,296 | 1,433.9 | 9,476 / 0 / 579 |
| | Commercial | `+0.009` | `0.000` | 155.73 | 37,012 | 1,079.9 | 0 / 0 / 0 |
| | **Ours** | **`+1.241`** | **`+0.034`** | **155.53** | **36,557** | **1,016.2** | **0 / 0 / 0** |

---

<a id="table-4"></a>
## Paper Tables 4–6 & Figure 2 — Self-Improvement Across Chips and Transfer to Open-Weight Models (Sec. 4.3)

### Paper Table 4 — Pairwise Cross-Chip Transfer (Change in Best Setup WNS, ps, after 2 h vs. 2 h from scratch)

*Here R = 1 (`★`) denotes a layout with zero DRC violations, Double CEC pass, and better PPA than the commercial baseline on all five metrics (Paper Sec. 3.2).*

| Target \ Source | `ariane133` | `ariane136` | `bp_multi` |
|---|---:|---:|---:|
| `ariane133` | — | **`+265` ★** | **`+25` ★** |
| `ariane136` | **`+508` ★** | — | `+272` |
| `bp_multi` | `+33` | `-92` | — |

<p align="center">
  <img src="./assets/rsi_evolution.png" alt="Figure 2: Transfer to ariane136 across continually developed versions v1–v5" width="96%" />
</p>

### Paper Table 5 — Continual EDA Tool Development (`v1 → v5` across five public 45 nm designs)

*Panel A* evaluates each frozen tool version without further LLM calls (30-minute per-design cap). *Panel B* adapts `v5` for 4 h per held-out design; speedups exclude prior development on the five public designs. Structured data: [`results/continual_tool_development.json`](./results/continual_tool_development.json).

| Panel / Snapshot | Key Algorithmic Update | Files | C++ LOC | `swerv_wrapper` (T_comm = 100.5 min) ↓ | `ariane136` (T_comm = 130.2 min) ↓ | `bp_fe` (T_comm = 44.0 min) ↓ |
|---|---|---:|---:|---|---|---|
| **Panel A — Frozen evaluation (no LLM calls)** | | | | | | |
| `v1` (`bp_fe`) | Area-only density model | 55 | 5,016 | Fail (timeout) | 100,000 DRC | 0 DRC, R = 1 (301.0 s) |
| `v2` (`bp_be`) | Pin-density & routing demand | 83 | 7,866 | 38,218 DRC | Timeout | 0 DRC, R = 1 (194.0 s) |
| `v3` (`black_parrot`) | Congestion-aware Poisson spreading | 102 | 9,999 | **24,350 DRC** | 33,346 DRC | 0 DRC, R = 1 (**184.8 s**) |
| `v4` (`ariane133`) | Bus-driven SRAM macro banking | 125 | 11,817 | 26,682 DRC | **170 DRC** | 0 DRC, R = 1 (193.0 s) |
| `v5` (`bp_multi`) | Joint clock-skew scheduling | 135 | 12,610 | 26,682 DRC | **170 DRC** | 0 DRC, R = 1 (195.2 s) |
| **Panel B — 4 h adaptation from `v5` (excl. prior dev)** | | | | | | |
| First 0 DRC | — | — | — | 52.8 min | 71.9 min | — |
| First R = 1 (τ5) | — | — | — | 154.4 min (**0.65×**) | **71.9 min (1.81×)** | — |
| Best in 4 h | — | — | — | `+0.061` ns / 266.2 mW | `+0.174` ns / 271.7 mW | — |

### Paper Table 6 — Transfer to Five Open-Weight Models (4 h adaptation from `v5`)

Across all 10 from-scratch runs by the five open-weight models (per-model budgets detailed in Appendix B), **0/10** produce a legal, fully routed layout. Structured numbers and pooled scores live in [`results/open_weight_transfer.json`](./results/open_weight_transfer.json).

<p align="center">
  <img src="./assets/open_weight_transfer.png" alt="Paper Table 6: Transfer to five open-weight models with Tool Codebase Only vs. Tool Codebase + Skill" width="96%" />
</p>

---

<a id="section-4-4"></a>
## Figures 3–4 — Mechanisms Behind EDA Tool Evolution (Sec. 4.4)

<p align="center">
  <img src="./assets/swerv_evolution.png" alt="Figure 3: Evolution of the agent-built EDA tool over 70 submissions (24 h) on swerv_wrapper at 45 nm" width="92%" />
</p>

<p align="center">
  <img src="./assets/tool_evolution_ablations.png" alt="Figure 4: Ablation studies at 45 nm — commercial tuning (1.56x HV), logic-resynthesis lock, and Agent+OpenROAD (1.95x HV)" width="96%" />
</p>

- **(a) Commercial tuning**: Across 12 high-effort commercial runs spanning `bp_multi` and `ariane133` (3 profiles × original & restructured netlists), none matches our tool across all five PPA metrics. On `bp_multi`, our single layout achieves **1.56×** the setup–power hypervolume of the Pareto front formed by all 7 commercial runs (1 default + 6 high-effort) relative to (-1 ns, 900 mW). *(Disclosure: all 12 high-effort commercial sweep runs failed the strict qualification gate because their exported DEFs omitted explicit `VDD`/`VSS` port declarations, and 2/12 also had non-zero DRC; comparisons use signoff-extracted PPA while transparently preserving qualification outcomes.)*
- **(b) Logic resynthesis lock**: Disabling logic resynthesis in both flows preserves our timing advantage on `swerv_wrapper` (`+0.01 ns` vs. `-0.28 ns`) and widens our setup WNS lead on `bp_multi` (`-0.90 ns` vs. `-1.70 ns`, a `+0.80 ns` margin vs. `+0.436 ns` unlocked).
- **(c) Tool access**: On `ariane136`, our from-scratch tool achieves **1.95×** the setup–power hypervolume of `Agent+OpenROAD` relative to (-1 ns, 300 mW), improving setup WNS by **678 ps** and reducing total power by **4.7 mW** (`Agent+OpenROAD` modified Tcl scripts only and ran 11 PPA evaluations vs. 42 from scratch).

---

<a id="table-7"></a>
## Paper Tables 7–8 — Competing with Human Experts and Tackling Open Challenges (Sec. 4.5)

### Paper Table 7 — ISPD 2026 Contest Evaluation (12/12 wins over Human Winner)

Structured 6-decimal per-design scores live in [`results/ispd2026.json`](./results/ispd2026.json). Official baseline totals follow the [ISPD 2026 leaderboard](https://github.com/ABKGroup/ISPD26-Contest#leaderboard---final-submission).

| ISPD 2026 Benchmark | Baseline ↑ | Human Winner ↑ | **GPT-6.3-Astra** ↑ | Δ vs. Winner ↑ |
|---|---:|---:|---:|---:|
| Public total (8, weighted) | 742.58 | 1,019.09 | **1,077.36** | `+58.27` |
| `ariane_h1` (hidden) | 67.97 | 75.08 | **86.16** | `+11.08` |
| `ariane_h2` (hidden) | 54.30 | 73.45 | **92.08** | `+18.63` |
| `bsg_chip_h1` (hidden, 1.5M) | 68.34 | 77.62 | **85.19** | `+7.57` |
| `bsg_chip_h2` (hidden, 1.5M) | 77.15 | 82.86 | **93.28** | `+10.42` |
| **Hidden total (4, weighted)** | 364.97 | 418.97 | **481.58** | **`+62.61`** |
| **Overall total (12, weighted)** | 1,107.55 | 1,438.06 | **1,558.95** | **`+120.89`** |

### Paper Table 8 — Face-to-Face 3D ICs (17-layer ASAP7, 39.4–40.0% smaller per-die area)

All **8/8** 3D layouts pass all 14 verification checks with **39.4–40.0%** smaller per-die area (about **20%** larger total silicon area across both dies). **5/8** (`4/5` Tool-Assisted: `aes_cipher_top`, `riscv32i`, `jpeg_encoder`, `swerv_wrapper`; and `1/3` From-Scratch: `aes_cipher_top`) match or improve upon the commercial 2D baseline in setup timing, power, and routed wirelength with nonnegative hold slack; **1/8** (`swerv_wrapper` Tool-Assisted) meets setup timing. Structured data: [`results/face_to_face_3d.json`](./results/face_to_face_3d.json).

| Design (T_clk, M) | Method | Setup (ns) ↑ | Hold (ns) ↑ | Power (mW) ↓ | Per-Die Area (µm²) ↓ | rWL (mm) ↓ |
|---|---|---:|---:|---:|---:|---:|
| `aes_cipher_top` (0.25, 0) | Commercial 2D | `-0.207` | `+0.032` | 52.41 | 3,291 | 68.21 |
| | **Ours (Tool-Assisted)** | `-0.174` | `+0.030` | **25.63** | **1,994** | **37.05** |
| | **Ours (From-Scratch)** | **`-0.127`** | **`+0.036`** | 46.40 | **1,994** | 37.70 |
| `riscv32i` (0.95, 4) | Commercial 2D | `-0.176` | `+0.021` | 21.47 | 4,230 | 43.70 |
| | **Ours (Tool-Assisted)** | **`-0.040`** | `+0.035` | **16.95** | **2,560** | **29.69** |
| | **Ours (From-Scratch)** | `-0.210` | **`+0.036`** | 17.00 | **2,560** | 34.64 |
| `jpeg_encoder` (0.35, 0) | Commercial 2D | `-0.064` | `+0.002` | 121.14 | 6,857 | 93.65 |
| | **Ours (Tool-Assisted)** | **`-0.062`** | `+0.003` | **105.37** | **4,145** | 93.33 |
| | **Ours (From-Scratch)** | `-0.073` | **`+0.008`** | 122.50 | **4,145** | **85.52** |
| `swerv_wrapper` (1.60, 28) | Commercial 2D | `-0.567` | `-0.112` | 73.89 | 88,209 | 1,065.92 |
| | **Ours (Tool-Assisted)** | **`+0.008`** | **`+0.004`** | **68.17** | **52,909** | **884.80** |
| `ariane` (0.90, 37) | Commercial 2D | **`-1.175`** | `-0.024` | **237.76** | 119,218 | 1,257.70 |
| | **Ours (Tool-Assisted)** | `-1.296` | **`-0.004`** | 246.44 | **71,647** | **787.90** |

---

<a id="appendix-cache"></a>
## Appendix Figure 5 — Cache Placement on `ariane136` (45 nm & 7 nm)

Independently developed from-scratch tools on `ariane136` place all 136 SRAMs in a single band with **89.1% / 69.3%** of SRAM-to-standard-cell nets reaching a cell in the facing channel, arranging **16/16** shared-data groups in facing columns (vs. 0 complete groups for either baseline) and reducing the 256-bit write-data bus half-perimeter sum by **49.8% / 61.4%** relative to commercial.

<p align="center">
  <img src="./assets/ariane136_cache_ng45.png" alt="Appendix Figure 5a: ariane136 cache placement at 45 nm (Nangate45)" width="54%" />
  <img src="./assets/ariane136_cache_asap7.png" alt="Appendix Figure 5b: ariane136 cache placement at 7 nm (ASAP7)" width="36%" />
</p>
