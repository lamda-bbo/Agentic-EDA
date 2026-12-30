# Supplemental Case Study: `ariane136` (45nm Nangate45) with Blind 140 µm PDNSim IR-Drop & Zero-Defect Electrical/SI Gates

This directory documents a supplemental 8-hour cleanroom physical-implementation case study on `ariane136` (`ariane`, 136 SRAM macros, `3.0 ns / 333.33 MHz`, Nangate45) using `gpt-6.3-astra (high)` inside an offline 4-vCPU / 16 GiB container (`--network none`). It is strictly separate from the 14-design `v1.0.0` main RQ1 release (`results/tool_comparison_ng45.json` Table 3 and `artifacts/manifest.json` remain unchanged).

## Verification Gates & Post-Run Provenance Hardening (Submission #11, 4h 50m)

1. **Blind Standardized `140 µm` C4 Bump PDNSim IR-Drop**:
   - During the live experiment (Submissions #8–#11), the referee stripped candidate-authored `VDD`/`VSS` `PINS` and ran OpenROAD `check_power_grid -dont_require_terminals` and `analyze_power_grid -source_type BUMPS` on both `VDD` (`1.1 V`) and `VSS` (`0.0 V`), logging `PSM-0073` `140 µm × 140 µm` bump placement on both rails with combined dual-rail IR drop `0.340%` (`< 5.0%`).
   - The public open-source verifier in `verification/common/pg_ir_gate.py` further hardens this check by automatically verifying PG pin alias stripping (`+ NET` / `+ USE POWER|GROUND`), unique per-rail `Net` / `Supply voltage` / `PSM-0073` `140 µm` bump evidence, and exact `Decimal` `< 5.0%` boundary comparison.
2. **Complete Physical-Only Cell Import**: All `19,478` `TAPCELL_X1` instances include `+ SOURCE DIST + FIXED` and are loaded into full-chip physical DRC and parasitic extraction (`174,067` total extracted instances, `0` ignored physical cells).
3. **Zero Electrical DRVs**: `max_cap = 0`, `max_tran = 0` (including constant tie-cell fanout networks, max fanout `<= 16`), `max_fanout = 0`, `max_length = 0`.
4. **Zero Signal-Integrity Glitches**: `si_glitches = 0` across all `185,138` routed signal nets.

## Verified Results Summary (`results/ariane136_pg_industrial_8h.json`)

| Metric | Commercial Reference | Submission #11 (4h 50m) | Margin |
|---|---:|---:|---|
| Physical DRC | `0` | **`0`** | Clean (`19,478 / 19,478` tap cells imported) |
| Formal Equivalence (Double ABC CEC) | PASS | **PASS** | All `21,655` state elements proven |
| Blind `140 µm` Bumps Dual-Rail IR-Drop | N/A | **`0.340%`** (`1.92 + 1.82 mV`, `1.09626 V` eff. min) | `< 5.0%` gate (**14.7× margin**) |
| Electrical DRV (`cap / tran / fanout / len`) | N/A *(full breakdown not in frozen ref JSON)* | **`0 / 0 / 0 / 0`** | Zero DRV |
| SI Crosstalk Glitches | N/A *(not in frozen ref JSON)* | **`0`** | Zero Glitch (`185,138` signal nets) |
| Setup WNS (`3.0 ns`) | `-0.108 ns` | **`+0.445 ns`** (`TNS = 0`) | **`+553 ps`** |
| Hold WNS | `-0.042 ns` | **`+0.100 ns`** (`TNS = 0`) | **`+142 ps`** |
| Total Power | `280.511 mW` | **`277.510 mW`** | **`-3.001 mW`** |
| Non-Phys Cell Area | `748,010.9 µm²` | **`728,789.5 µm²`** | **`-19,221.4 µm²` (-2.57%)** |
| Routed Wirelength | `4.3377 m` | **`4.1951 m`** | **`-142.6 mm` (-3.29%)** |

*(Exact unrounded machine-readable values are stored in `results/ariane136_pg_industrial_8h.json` and `trajectory_summary.json`.)*

## Scope & Licensing Boundaries

- All metrics above reflect the specified single typical corner (`25 °C`) matching the public Nangate45 PDK, with zero filler cells and antenna checks disabled symmetrically with the commercial reference.
- OpenROAD `PDNSim` static IR-drop analysis uses internal switching-activity propagation (`~242 mW`, emitting `STA-2402` after 50 passes), which is distinct from full verification power (`277.51 mW`).
- Full layout assets (`ng45-ariane136-pg-industrial.def.gz`, `ng45-ariane136-pg-industrial.v.gz`) and the structured JSON-sanitized trajectory truncated at Submission #11 (`ng45-ariane136-pg-industrial.trajectory.sanitized.jsonl.gz`) are staged under independent Release tag `v1.1.0` (verified by `manifest.json`, `SHA256SUMS`, and `SHA256SUMS.raw`).
- A compact submission-by-submission summary is included directly in `trajectory_summary.json`.
