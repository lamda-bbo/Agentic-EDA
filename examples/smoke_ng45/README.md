# Self-Contained NG45 Synthetic Smoke Example (`solver/v5`)

This directory provides a lightweight, script-only reproduction path for running `solver/v5` without needing a preprocessed processor `DATA/` directory first.

No third-party PDK files or pre-generated layouts are bundled here. Instead, `prepare_smoke.py` fetches 16 pinned files from the public [Open3DBench](https://github.com/lamda-bbo/Open3DBench/tree/e6d23148beed101b7741960f8aa967544259b0df/OpenROAD-3D/flow/platforms/nangate45) Nangate45 platform (commit `e6d23148beed101b7741960f8aa967544259b0df`), verifies their SHA-256 digests (`PLATFORM.sha256`), builds a minimal 0-instance seed, and invokes `solver/v5/tools/smoke.py` locally to generate both the default 4-bank case (`bank4`) and the 19-bank example (`bank19`) from `solver/v5/README.md`.

## Upstream Platform Files Fetched

- **13 runtime files**: `NangateOpenCellLibrary.tech.lef`, `NangateOpenCellLibrary.macro.mod.lef`, `NangateOpenCellLibrary_typical.lib`, `fakeram45_{64x21,256x34,2048x39}.{lef,lib}`, `rcx_patterns.rules`, `setRC.tcl`, `tapcell.tcl`, and `pdn.tcl` (mapped from upstream `grid_strategy-M1-M4-M7.tcl`).
- **1 seed-generation file**: `make_tracks.tcl` (used to emit DEF `TRACKS` aligned to the tech LEF).
- **2 upstream notice files**: `LICENSE` and `README.md` (preserved verbatim in `platform/`).

The pinned upstream Nangate45 platform directory ships under Apache-2.0; individual components retain their original copyright and trademark notices (see [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md)) and remain outside this repository's MIT license.

## Quickstart

From the repository root (Linux / WSL2 with `g++` C++17, Python 3.10+, GNU Bash):

```bash
# 1. Prepare inputs only (downloads 16 pinned platform files, builds seed/, generates bank4 + bank19)
python3 -B examples/smoke_ng45/prepare_smoke.py --work-dir /tmp/smoke_ng45

# 2. Run solver/v5 and all 3 local checks on bank4 using a fresh output directory
OUT=$(mktemp -d /tmp/bank4_out.XXXXXX) && \
  KEEP_JOB=1 bash solver/v5/run_pnr.sh /tmp/smoke_ng45/bank4/DATA "$OUT" && \
  python3 -B solver/v5/tools/placement.py /tmp/smoke_ng45/bank4/DATA "$OUT/final.def" && \
  python3 -B solver/v5/tools/check.py /tmp/smoke_ng45/bank4/DATA "$OUT/final.def" && \
  set -- "$OUT"/.pnr.*/best.layout && [ "$#" -eq 1 ] && \
  python3 -B solver/v5/tools/logic_check.py /tmp/smoke_ng45/bank4/DATA "$1"

# 3. Run solver/v5 and all 3 local checks on bank19 using a fresh output directory
OUT=$(mktemp -d /tmp/bank19_out.XXXXXX) && \
  KEEP_JOB=1 bash solver/v5/run_pnr.sh /tmp/smoke_ng45/bank19/DATA "$OUT" && \
  python3 -B solver/v5/tools/placement.py /tmp/smoke_ng45/bank19/DATA "$OUT/final.def" && \
  python3 -B solver/v5/tools/check.py /tmp/smoke_ng45/bank19/DATA "$OUT/final.def" && \
  set -- "$OUT"/.pnr.*/best.layout && [ "$#" -eq 1 ] && \
  python3 -B solver/v5/tools/logic_check.py /tmp/smoke_ng45/bank19/DATA "$1"
```

Notes:
- **Offline / mirror options**: pass `--platform-dir /path/to/Open3DBench/OpenROAD-3D/flow/platforms/nangate45` to skip HTTPS downloads, or `--base-url <mirror>` if needed.
- **Directory lifecycle**: `solver/v5/tools/smoke.py` creates absolute symlinks from `bank*/DATA` to `seed/` for the platform files, so keep `seed/` in place and do not move `--work-dir` after generation. Re-running into an existing `--work-dir` refuses to overwrite `seed/` or `bank*/DATA` unless `--force` is passed. Always use a fresh output directory (`OUT`) per solver run so `.pnr.*/best.layout` resolves unambiguously to a single file.

## Reference Local Check Results

Generated inputs are SHA-256 verified against `INPUTS.sha256`. On the reference Linux environment, both cases pass all three local checks (`placement.py`, `check.py`, `logic_check.py`):

| Case | Local geometry check (including supplies) | Opens | Logic check (2,048 random vectors) |
| --- | ---: | ---: | ---: |
| `bank4` | 318 nets | 0 | 0 / 456 differing observations |
| `bank19` | 26,735 nets | 0 | 0 / 9,301 differing observations |

Note that these local checks verify placement legality, nominal connectivity/geometry, and randomized functional equivalence; final layout bytes may vary across compilers or platforms, and independent signoff checkers may enforce additional rules.
