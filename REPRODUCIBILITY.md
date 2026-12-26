# Reproducibility Guide

## Three Levels of Reproducibility Supported

1. **Cryptographic Integrity Verification (No EDA tools required)**:
   Download the 14 final 2D designs from GitHub Releases and verify every compressed archive and decompressed `.def`/`.v` file against the 64-character SHA-256 digests in `artifacts/manifest.json`:
   ```bash
   python3 scripts/download_artifacts.py --repo lamda-bbo/Agentic-EDA --all
   python3 scripts/verify_artifacts.py --dir downloads --mode extracted
   ```
2. **Sanity Evaluation & Custom Signoff Integration for Released Final Designs**:
   Use the bundled OpenROAD DEF/placement/timing sanity-check adapter (`verification/backends/openroad_backend.py`) for local open-source inspection, or plug in your own licensed independent signoff evaluator implementing `verification.backends.interface.SignoffBackend` (the public CLI exposes `--backend openroad` and `--backend commercial-stub`, where `UnconfiguredCommercialBackend` always returns `status="unverified"`, `qualified=False` — note that a zero exit code from the sanity adapter does not substitute for full commercial physical signoff and Double CEC):
   ```bash
   # Integrity check only
   python3 experiments/tool_comparison/evaluate_finals.py --downloads downloads --mode integrity

   # With OpenROAD sanity check (requires per-design collateral under <collateral_root>/<nangate45|asap7>/<design>/)
   # Note: missing OpenROAD or collateral emits a stderr warning and records status="unverified"
   python3 experiments/tool_comparison/evaluate_finals.py --downloads downloads --mode evaluate --backend openroad --collateral-root /path/to/collateral
   ```
   Collateral directories for `--backend openroad` should contain the design's `*.lef`, `*.lib`, and `timing.sdc`. Note that our Section 4.2 main-experiment final layouts reflect the 24 h (45 nm) / 8 h (7 nm) development budget followed by the separate post-budget electrical-DRV closure stage described in Section 4.2 and Appendix B.
3. **Building and Running the Released Solvers**:
   - **Continually Evolved `v5` Full-Chip P&R Solver** (supported runtime: Linux or WSL2 Linux userspace, `g++` with C++17, Python 3.10+, GNU Bash, GNU coreutils; expects decompressed plain `input.def`):
     ```bash
     bash solver/v5/run_pnr.sh /path/to/design_data /path/to/output_dir
     ```
     Expected `DATA/` layout:
     ```text
     DATA/
     ├── case.json      # Required 11 JSON keys read across solver/v5 (see example below)
     ├── input.def      # initial floorplan DEF with fixed I/O ports (uncompressed)
     ├── <design>.v     # flattened structural gate-level Verilog (matching input.def instances)
     ├── timing.sdc     # single-clock declarative timing constraints
     ├── setRC.tcl      # layer RC rules
     ├── pdn.tcl        # power-grid specification
     ├── tapcell.tcl    # tap/endcap specification
     ├── lef/*.lef      # technology and cell/macro LEFs
     └── lib/*.lib      # Liberty timing/power libraries
     ```
     Minimal `case.json` example (all 11 required keys; see `solver/v5/tools/smoke.py` for full generation logic):
     ```json
     {
       "design_name": "bp_fe_top",
       "dbu_per_micron": 2000,
       "instance_count": 30000,
       "port_count": 250,
       "site_width_dbu": 380,
       "row_height_dbu": 2800,
       "site_origin_x_dbu": 20140,
       "row_origin_y_dbu": 22400,
       "macro_halo_dbu": 20000,
       "core_dbu": [20140, 22400, 1274140, 1170400],
       "die_um": [0.0, 0.0, 647.14, 596.4]
     }
     ```
     For a self-contained quickstart that prepares ready-to-run 4-bank and 19-bank synthetic inputs locally (fetching 16 pinned public Open3DBench NG45 files, mapping `grid_strategy-M1-M4-M7.tcl` to `pdn.tcl`, and verifying SHA-256 digests), run the preparation script below and follow the printed solver + check commands in [`examples/smoke_ng45/README.md`](examples/smoke_ng45/README.md):
     ```bash
     # Prepares inputs only; see examples/smoke_ng45/README.md for the next-step solver & check commands
     python3 -B examples/smoke_ng45/prepare_smoke.py --work-dir /tmp/smoke_ng45
     ```
     **Key geometry & input assumptions** (see `solver/v5/README.md` for full details): `solver/v5` expects an uncompressed floorplan `input.def` matching the flattened structural Verilog, single-height rectangular site rows, fixed signal I/O pins, explicit numeric single-clock SDC (no Tcl expressions), and a 10-metal Nangate45 stack with M1 standard-cell pin access, M3 SRAM signal pins on the left or right edge of each macro (preserving the horizontal pin-access axis), and M4 SRAM power bars.
   - **ISPD 2026 Million-Gate Timing Optimizer** (requires `g++` with C++20 & OpenMP, x86-64-v3 CPU; note `eval_one_design.py` is a convenience runner and does not enforce the official 5 h per-design execution cap or external physical/CEC checks):
     ```bash
     cd experiments/human_experts_and_open_challenges/ispd2026/solver
     make -B
     bash run.sh <input_dir> <platform_dir> <output_dir> <top_module>
     ```

## Running Unit Tests & Printing Summary Tables

```bash
python3 -B -m unittest discover -s tests -v
python3 -B experiments/human_experts_and_open_challenges/ispd2026/evaluation/ispd26_score.py --self-test
python3 -B scripts/reproduce_tables.py
```
