#!/usr/bin/env python3
"""Prepare reproducible NG45 synthetic smoke inputs (4-bank and 19-bank) for solver/v5.

This script downloads (or copies from --platform-dir) 16 pinned files from the public
Open3DBench Nangate45 platform (pinned platform directory ships under Apache-2.0;
individual components retain their original copyright and trademark notices), verifies
their SHA-256 digests, builds a minimal 0-instance seed DATA/ directory, and invokes
solver/v5/tools/smoke.py to generate bank4 and bank19 locally.
"""

from __future__ import annotations

import argparse
from decimal import Decimal
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

OPEN3DBENCH_REV = "e6d23148beed101b7741960f8aa967544259b0df"
UPSTREAM_BASE = (
    f"https://raw.githubusercontent.com/lamda-bbo/Open3DBench/{OPEN3DBENCH_REV}"
    "/OpenROAD-3D/flow/platforms/nangate45"
)
UPSTREAM_RENAME = {"pdn.tcl": "grid_strategy-M1-M4-M7.tcl"}
PERMANENT_HTTP_CODES = {400, 401, 403, 404, 410}

RUNTIME_FILES = [
    "lef/NangateOpenCellLibrary.macro.mod.lef",
    "lef/NangateOpenCellLibrary.tech.lef",
    "lef/fakeram45_2048x39.lef",
    "lef/fakeram45_256x34.lef",
    "lef/fakeram45_64x21.lef",
    "lib/NangateOpenCellLibrary_typical.lib",
    "lib/fakeram45_2048x39.lib",
    "lib/fakeram45_256x34.lib",
    "lib/fakeram45_64x21.lib",
    "pdn.tcl",
    "rcx_patterns.rules",
    "setRC.tcl",
    "tapcell.tcl",
]
EXPECTED_PLATFORM_FILES = frozenset(RUNTIME_FILES + ["make_tracks.tcl", "LICENSE", "README.md"])

CASE_ARGS = {
    "bank4": ["--banks", "4"],
    "bank19": [
        "--banks", "19",
        "--columns", "5",
        "--memory", "2", "0", "1",
        "--input-group", "3",
        "--stages", "6",
        "--period", ".8",
        "--gated",
        "--inverted-select",
        "--literal-indices",
        "--mask-delay", ".3",
        "--width-scale", "1.2",
    ],
}
EXPECTED_CASE_INPUT_COUNT = 4
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def atomic_write_bytes(dest: Path, data: bytes) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=f".{dest.name}.", suffix=".tmp", dir=str(dest.parent))
    tmp_path = Path(tmp_name)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(tmp_path, dest)
    except Exception:
        tmp_path.unlink(missing_ok=True)
        raise


def load_manifest(path: Path) -> list[tuple[str, str]]:
    entries: list[tuple[str, str]] = []
    seen: set[str] = set()
    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 1)
        if len(parts) != 2:
            raise ValueError(f"Malformed manifest line {lineno} in {path}: {raw!r}")
        digest, rel = parts[0].lower(), parts[1].strip()
        if not SHA256_RE.match(digest):
            raise ValueError(f"Invalid SHA-256 digest on line {lineno} of {path}: {digest!r}")
        if rel in seen:
            raise ValueError(f"Duplicate path in {path}: {rel}")
        seen.add(rel)
        entries.append((digest, rel))
    return entries


def download_with_retry(url: str, retries: int = 4, timeout: int = 30) -> bytes:
    last_err: Exception | None = None
    for attempt in range(1, retries + 1):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "Agentic-EDA-smoke/1.0"})
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                return resp.read()
        except urllib.error.HTTPError as err:
            last_err = err
            if err.code in PERMANENT_HTTP_CODES or attempt == retries:
                break
            wait = 2 * attempt
            print(f"  Retry {attempt}/{retries - 1} in {wait}s after HTTP {err.code}: {err.reason}")
            time.sleep(wait)
        except Exception as err:
            last_err = err
            if attempt == retries:
                break
            wait = 2 * attempt
            print(f"  Retry {attempt}/{retries - 1} in {wait}s after error: {err}")
            time.sleep(wait)
    raise RuntimeError(
        f"Failed to download {url}: {last_err}. "
        "If offline or behind a restricted network, pass --platform-dir pointing to a local "
        "Open3DBench/OpenROAD-3D/flow/platforms/nangate45 checkout."
    ) from last_err


def fetch_platform(
    platform_dir: Path,
    manifest_path: Path,
    local_source: Path | None,
    base_url: str = UPSTREAM_BASE,
) -> None:
    entries = load_manifest(manifest_path)
    manifest_paths = {rel for _, rel in entries}
    if manifest_paths != EXPECTED_PLATFORM_FILES:
        missing = sorted(EXPECTED_PLATFORM_FILES - manifest_paths)
        extra = sorted(manifest_paths - EXPECTED_PLATFORM_FILES)
        raise ValueError(f"PLATFORM.sha256 mismatch (missing={missing}, extra={extra})")

    platform_dir.mkdir(parents=True, exist_ok=True)
    base = base_url.rstrip("/")
    for expected_digest, rel in entries:
        dest = platform_dir / rel
        upstream_rel = UPSTREAM_RENAME.get(rel, rel)
        if dest.is_file() and sha256_bytes(dest.read_bytes()) == expected_digest:
            continue
        if local_source is not None:
            src = local_source / upstream_rel
            if not src.is_file():
                src = local_source / rel
            if not src.is_file():
                raise FileNotFoundError(
                    f"Missing platform file in --platform-dir ({local_source}): {upstream_rel}"
                )
            data = src.read_bytes()
        else:
            url = f"{base}/{upstream_rel}"
            print(f"Downloading {upstream_rel} -> {rel}")
            data = download_with_retry(url)
        actual = sha256_bytes(data)
        if actual != expected_digest:
            raise ValueError(
                f"SHA-256 mismatch for {rel}: expected {expected_digest}, got {actual}"
            )
        atomic_write_bytes(dest, data)
    print(f"Platform ready in {platform_dir} ({len(entries)} files SHA-256 verified).")


def ensure_writable_target(target: Path, force: bool, label: str) -> None:
    if not target.exists():
        return
    if not force:
        raise FileExistsError(
            f"Refusing to overwrite existing {label}: {target}. "
            "Use a fresh --work-dir or pass --force to replace it."
        )
    shutil.rmtree(target)


def build_seed(platform_dir: Path, seed_dir: Path, force: bool) -> None:
    ensure_writable_target(seed_dir, force=force, label="seed directory")
    seed_dir.mkdir(parents=True, exist_ok=True)
    for rel in RUNTIME_FILES:
        dst = seed_dir / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(platform_dir / rel, dst)

    u = 2000

    def units(val: str) -> int:
        return int(Decimal(val) * u)

    tech_lef_path = platform_dir / "lef/NangateOpenCellLibrary.tech.lef"
    tech_lef = tech_lef_path.read_text(encoding="utf-8")
    m = re.search(r"^SITE (\S+)\n.*?SIZE (\S+) BY (\S+) ;", tech_lef, re.M | re.S)
    if not m:
        raise RuntimeError(f"Could not parse SITE definition from {tech_lef_path}")
    site, w_str, h_str = m.groups()
    sx, sy = units(w_str), units(h_str)
    left, bottom, halo = 20140, 22400, 20000
    top = "ClockSeed"

    case = {
        "design_name": top,
        "dbu_per_micron": u,
        "instance_count": 0,
        "port_count": 1,
        "site_width_dbu": sx,
        "row_height_dbu": sy,
        "site_origin_x_dbu": left,
        "row_origin_y_dbu": bottom,
        "macro_halo_dbu": halo,
        "core_dbu": [left, bottom, left + 100 * sx, bottom + sy],
        "die_um": [0, 0, 50, 50],
    }
    (seed_dir / "case.json").write_text(json.dumps(case, indent=2), encoding="utf-8")
    (seed_dir / f"{top}.v").write_text(f"module {top}(input clk);\nendmodule\n", encoding="utf-8")
    (seed_dir / "timing.sdc").write_text(
        "create_clock -name test -period 1.25 [get_ports {clk}]\n", encoding="utf-8"
    )

    lines = [
        "VERSION 5.8 ;",
        'DIVIDERCHAR "/" ;',
        'BUSBITCHARS "[]" ;',
        f"DESIGN {top} ;",
        "UNITS DISTANCE MICRONS 2000 ;",
        "DIEAREA ( 0 0 ) ( 100000 100000 ) ;",
        f"ROW row0 {site} {left} {bottom} N DO 100 BY 1 STEP {sx} 0 ;",
    ]
    tracks_path = platform_dir / "make_tracks.tcl"
    for lineno, raw in enumerate(tracks_path.read_text(encoding="utf-8").splitlines(), 1):
        raw = raw.strip()
        if not raw or raw.startswith("#"):
            continue
        toks = raw.split()
        if len(toks) < 2:
            raise RuntimeError(f"Malformed make_tracks line {lineno} in {tracks_path}: {raw!r}")
        layer = toks[1]
        marker = "LAYER " + layer + "\n"
        if marker not in tech_lef:
            raise RuntimeError(f"Layer {layer!r} from {tracks_path}:{lineno} not found in {tech_lef_path}")
        layer_body = tech_lef.split(marker, 1)[1].split("END " + layer + "\n", 1)[0]
        width_match = re.search(r"\bWIDTH\s+([\d.]+)\s*;", layer_body)
        if not width_match:
            raise RuntimeError(f"Missing WIDTH for layer {layer!r} in {tech_lef_path}")
        width = units(width_match.group(1))
        for axis in ("X", "Y"):
            opt_off = "-" + axis.lower() + "_offset"
            opt_pit = "-" + axis.lower() + "_pitch"
            try:
                first = units(toks[toks.index(opt_off) + 1])
                pitch = units(toks[toks.index(opt_pit) + 1])
            except (ValueError, IndexError) as err:
                raise RuntimeError(
                    f"Missing {opt_off}/{opt_pit} on line {lineno} of {tracks_path}"
                ) from err
            if first * 2 < width:
                first += pitch
            lines.append(
                f"TRACKS {axis} {first} DO {(100000 - first) // pitch} STEP {pitch} LAYER {layer} ;"
            )
    lines += [
        "COMPONENTS 0 ;",
        "END COMPONENTS",
        "PINS 1 ;",
        "- clk + NET clk + DIRECTION INPUT + USE SIGNAL + PORT + LAYER metal6 "
        "( -280 -280 ) ( 280 280 ) + FIXED ( 750 280 ) N ;",
        "END PINS",
        "NETS 1 ;",
        "- clk ( PIN clk ) + USE SIGNAL ;",
        "END NETS",
        "END DESIGN",
    ]
    (seed_dir / "input.def").write_text("\n".join(lines) + "\n", encoding="utf-8")


def generate_cases(
    repo_root: Path,
    seed_dir: Path,
    work_dir: Path,
    cases: list[str],
    inputs_manifest: Path,
    force: bool,
) -> None:
    smoke_py = repo_root / "solver/v5/tools/smoke.py"
    expected_entries = load_manifest(inputs_manifest)
    expected_map = {rel: digest for digest, rel in expected_entries}

    for name in cases:
        prefix = f"{name}/DATA/"
        case_keys = [rel for rel in expected_map if rel.startswith(prefix)]
        if len(case_keys) != EXPECTED_CASE_INPUT_COUNT:
            raise ValueError(
                f"INPUTS.sha256 must list exactly {EXPECTED_CASE_INPUT_COUNT} files for {name}, "
                f"found {len(case_keys)}"
            )
        ensure_writable_target(work_dir / name / "DATA", force=force, label=f"{name} DATA directory")

    for name in cases:
        out_data = work_dir / name / "DATA"
        out_data.parent.mkdir(parents=True, exist_ok=True)
        cmd = [sys.executable, "-B", str(smoke_py), str(seed_dir), str(out_data), *CASE_ARGS[name]]
        print("Running:", " ".join(shlex.quote(c) for c in cmd))
        subprocess.run(cmd, check=True)

    checked = 0
    for name in cases:
        prefix = f"{name}/DATA/"
        for rel, exp_digest in expected_map.items():
            if not rel.startswith(prefix):
                continue
            target = work_dir / rel
            if not target.is_file():
                raise FileNotFoundError(f"Expected generated file missing: {target}")
            actual = sha256_bytes(target.read_bytes())
            if actual != exp_digest:
                raise ValueError(
                    f"Generated input hash mismatch for {rel}: expected {exp_digest}, got {actual}"
                )
            checked += 1
    expected_total = len(cases) * EXPECTED_CASE_INPUT_COUNT
    if checked != expected_total:
        raise RuntimeError(f"Expected to verify {expected_total} files, verified {checked}")
    print(f"Verified SHA-256 digests for {checked} generated design input files.")


def print_next_steps(work_dir: Path, cases: list[str]) -> None:
    print("\nNote: Keep seed/ in place under the work directory (bank*/DATA symlinks to it).")
    print("Next steps (from repository root; each run uses a fresh output directory):")
    for name in cases:
        q_data = shlex.quote(str(work_dir / name / "DATA"))
        print(f"\n# {name}")
        print(
            f'OUT=$(mktemp -d "${{TMPDIR:-/tmp}}/{name}_out.XXXXXX") && '
            f'KEEP_JOB=1 bash solver/v5/run_pnr.sh {q_data} "$OUT" && '
            f'python3 -B solver/v5/tools/placement.py {q_data} "$OUT/final.def" && '
            f'python3 -B solver/v5/tools/check.py {q_data} "$OUT/final.def" && '
            f'set -- "$OUT"/.pnr.*/best.layout && [ "$#" -eq 1 ] && '
            f'python3 -B solver/v5/tools/logic_check.py {q_data} "$1"'
        )


def main() -> None:
    script_dir = Path(__file__).resolve().parent
    repo_root = script_dir.parent.parent

    parser = argparse.ArgumentParser(
        description="Fetch pinned Open3DBench NG45 platform files and generate 4-bank / 19-bank smoke inputs."
    )
    parser.add_argument(
        "--work-dir",
        type=Path,
        default=Path("build/smoke_ng45"),
        help="Output working directory (default: build/smoke_ng45, which is gitignored; outside-repo /tmp/... is also recommended).",
    )
    parser.add_argument(
        "--platform-dir",
        type=Path,
        default=None,
        help="Optional local Open3DBench platforms/nangate45 directory (skips HTTPS downloads).",
    )
    parser.add_argument(
        "--base-url",
        default=UPSTREAM_BASE,
        help="Override upstream base URL for downloading pinned platform files (e.g., a mirror).",
    )
    parser.add_argument(
        "--cases",
        nargs="+",
        choices=sorted(CASE_ARGS.keys()),
        default=["bank4", "bank19"],
        help="Synthetic smoke cases to generate (default: bank4 bank19).",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Allow replacing an existing seed/ or bank*/DATA directory inside --work-dir.",
    )
    args = parser.parse_args()

    work_dir = args.work_dir.resolve()
    platform_dir = work_dir / "platform"
    seed_dir = work_dir / "seed"

    # Fail fast before writing anything if seed/ or target DATA/ already exists without --force
    if not args.force:
        if seed_dir.exists():
            raise FileExistsError(
                f"Refusing to overwrite existing seed directory: {seed_dir}. "
                "Use a fresh --work-dir or pass --force."
            )
        for name in args.cases:
            d = work_dir / name / "DATA"
            if d.exists():
                raise FileExistsError(
                    f"Refusing to overwrite existing {name} DATA directory: {d}. "
                    "Use a fresh --work-dir or pass --force."
                )

    fetch_platform(
        platform_dir=platform_dir,
        manifest_path=script_dir / "PLATFORM.sha256",
        local_source=args.platform_dir.resolve() if args.platform_dir else None,
        base_url=args.base_url,
    )
    build_seed(platform_dir, seed_dir, force=args.force)
    generate_cases(
        repo_root=repo_root,
        seed_dir=seed_dir,
        work_dir=work_dir,
        cases=args.cases,
        inputs_manifest=script_dir / "INPUTS.sha256",
        force=args.force,
    )
    print_next_steps(work_dir, args.cases)


if __name__ == "__main__":
    main()
