#!/usr/bin/env python3
"""Open-source OpenROAD PDNSim PG connectivity + blind standardized 140um-bump IR-drop gate.

Vendor-neutral verification utility (uses only open-source OpenROAD PDNSim).
Enforces:
  1. Complete DEF PINS stripping of any pin named VDD/VSS OR connected to + NET VDD/VSS
     OR marked + USE POWER/GROUND, with independent post-write verification.
  2. Strict per-rail log provenance binding: exact Net name, Supply voltage, single unique
     PSM-0073 bump-pitch record, and single unique Worstcase IR drop per rail.
  3. Exact Decimal threshold comparison (strictly `< threshold_pct`, rejecting exact 5.000%
     and all NaN/Inf/non-positive parameters).
"""
from __future__ import annotations

import argparse
from decimal import Decimal, InvalidOperation
import hashlib
import json
import math
import re
import subprocess
from pathlib import Path
from typing import Any

_PINS_BLOCK_RE = re.compile(r"(^\s*PINS\s+(\d+)\s*;)(.*?)(^\s*END\s+PINS\b)", re.MULTILINE | re.DOTALL)
_PIN_STMT_RE = re.compile(r"^\s*-\s+(\S+)\b", re.DOTALL)
_NET_CLAUSE_RE = re.compile(r"\+\s*NET\s+(\S+)", re.IGNORECASE)
_USE_PG_RE = re.compile(r"\+\s*USE\s+(POWER|GROUND)\b", re.IGNORECASE)
_PSM_BUMP_RE = re.compile(
    r"PSM-0073.*x-pitch\s+([0-9.]+)um,\s*y-pitch\s+([0-9.]+)um,\s*and\s+size\s+([0-9.]+)um",
    re.IGNORECASE,
)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _is_pg_pin_statement(pin_name: str, stmt_text: str, pg_set: set[str]) -> bool:
    if pin_name in pg_set:
        return True
    m_net = _NET_CLAUSE_RE.search(stmt_text)
    if m_net and m_net.group(1) in pg_set:
        return True
    if _USE_PG_RE.search(stmt_text):
        return True
    return False


def _parse_pins_body(body: str, pg_set: set[str]) -> dict[str, Any]:
    """Parse DEF PINS body strictly by semicolon statement boundaries (handles multi-PIN single lines)."""
    # Strip # comment lines without altering statements
    no_comments = "\n".join(ln for ln in body.splitlines() if not ln.lstrip().startswith("#"))
    raw_chunks = no_comments.split(";")
    trailing = raw_chunks[-1].strip()
    malformed = bool(trailing)
    kept: list[str] = []
    removed: list[str] = []
    for chunk in raw_chunks[:-1]:
        stmt = chunk.strip()
        if not stmt:
            continue
        m = _PIN_STMT_RE.match(stmt)
        if not m:
            malformed = True
            continue
        pin_name = m.group(1)
        if _is_pg_pin_statement(pin_name, stmt, pg_set):
            removed.append(pin_name)
        else:
            kept.append(stmt)
    return {
        "kept_stmts": kept,
        "removed_names": removed,
        "total_stmts": len(kept) + len(removed),
        "malformed": malformed,
    }


def _scan_def_pins(def_path: Path, pg_set: set[str]) -> dict[str, Any]:
    """Independent statement-boundary verification of DEF PINS section."""
    text = def_path.read_text(encoding="utf-8", errors="replace")
    matches = list(_PINS_BLOCK_RE.finditer(text))
    if not matches:
        return {"seen_pins_section": False, "declared_pins": 0, "signal_pins": 0, "pg_pins": 0, "malformed": False}
    if len(matches) != 1:
        return {"seen_pins_section": True, "declared_pins": -1, "signal_pins": 0, "pg_pins": -1, "malformed": True}
    m = matches[0]
    declared = int(m.group(2))
    parsed = _parse_pins_body(m.group(3), pg_set)
    # Extra defense-in-depth token scan inside raw PINS body for any leftover PG net/use reference
    body_has_pg_net = any(
        _NET_CLAUSE_RE.search(s) and _NET_CLAUSE_RE.search(s).group(1) in pg_set
        for s in parsed["kept_stmts"]
    )
    body_has_use_pg = bool(_USE_PG_RE.search(m.group(3)))
    malformed = parsed["malformed"] or (parsed["total_stmts"] != declared) or body_has_pg_net or body_has_use_pg
    return {
        "seen_pins_section": True,
        "declared_pins": declared,
        "signal_pins": len(parsed["kept_stmts"]),
        "pg_pins": len(parsed["removed_names"]),
        "malformed": malformed,
    }


def strip_pg_pins_def(src_def: Path, dst_def: Path, *, pg_nets: tuple[str, ...] = ("VDD", "VSS")) -> dict[str, Any]:
    """Statement-boundary DEF PG pin stripper with independent post-write verification."""
    pg_set = set(pg_nets)
    text = src_def.read_text(encoding="utf-8", errors="replace")
    matches = list(_PINS_BLOCK_RE.finditer(text))
    if not matches:
        dst_def.write_text(text, encoding="utf-8")
        return {
            "seen_pins_section": False,
            "kept_signal_pins": 0,
            "removed_pg_pins": 0,
            "removed_names": [],
            "remaining_pg_pins": 0,
            "malformed": False,
            "verified_stripped": True,
        }
    if len(matches) != 1:
        dst_def.write_text(text, encoding="utf-8")
        return {
            "seen_pins_section": True,
            "kept_signal_pins": 0,
            "removed_pg_pins": 0,
            "removed_names": [],
            "remaining_pg_pins": -1,
            "malformed": True,
            "verified_stripped": False,
        }

    m = matches[0]
    declared_in = int(m.group(2))
    parsed = _parse_pins_body(m.group(3), pg_set)
    in_malformed = parsed["malformed"] or (parsed["total_stmts"] != declared_in)

    rebuilt_body = "\n".join(f"{s} ;" for s in parsed["kept_stmts"])
    new_block = f"PINS {len(parsed['kept_stmts'])} ;\n{rebuilt_body}\nEND PINS"
    new_text = text[:m.start()] + new_block + text[m.end():]
    dst_def.write_text(new_text, encoding="utf-8")

    post = _scan_def_pins(dst_def, pg_set)
    verified = (
        (not in_malformed)
        and (not post["malformed"])
        and (post["pg_pins"] == 0)
        and (post["declared_pins"] == post["signal_pins"] == len(parsed["kept_stmts"]))
    )
    return {
        "seen_pins_section": True,
        "kept_signal_pins": len(parsed["kept_stmts"]),
        "removed_pg_pins": len(parsed["removed_names"]),
        "removed_names": sorted(parsed["removed_names"]),
        "remaining_pg_pins": post["pg_pins"],
        "malformed": in_malformed or post["malformed"],
        "verified_stripped": verified,
    }


def _to_decimal_str(raw: str) -> str | None:
    try:
        d = Decimal(raw)
        if not d.is_finite():
            return None
        return raw
    except InvalidOperation:
        return None


def parse_pdnsim_log(log_text: str) -> dict[str, Any]:
    """Parse OpenROAD PDNSim log keeping ALL occurrences per rail so duplicates/conflicts are rejected."""
    def _rail_init() -> dict[str, Any]:
        return {
            "connected": False,
            "net_names": [],
            "supply_voltages_raw": [],
            "worst_v_raw": [],
            "worst_drop_raw": [],
            "avg_drop_raw": [],
            "bump_patterns": [],
        }

    rails = {"VDD": _rail_init(), "VSS": _rail_init()}
    errors: list[str] = []
    section: str | None = None

    for raw in log_text.splitlines():
        line = raw.strip()
        if line.startswith("=== CHECK_OK VDD"):
            rails["VDD"]["connected"] = True
        elif line.startswith("=== CHECK_OK VSS"):
            rails["VSS"]["connected"] = True
        elif line.startswith("=== CHECK_FAIL ") or line.startswith("=== IR_FAIL "):
            errors.append(line)
        elif line == "=== PDNSIM VDD ===":
            section = "VDD"
        elif line == "=== PDNSIM VSS ===":
            section = "VSS"
        elif section in ("VDD", "VSS"):
            r = rails[section]
            mb = _PSM_BUMP_RE.search(line)
            if mb:
                r["bump_patterns"].append({
                    "x_pitch_um": float(mb.group(1)),
                    "y_pitch_um": float(mb.group(2)),
                    "size_um": float(mb.group(3)),
                })
                continue
            mn = re.match(r"^Net\s*:\s*(\S+)$", line)
            if mn:
                r["net_names"].append(mn.group(1))
                continue
            ms = re.match(r"^Supply voltage\s*:\s*([+-]?[0-9.eE+-]+)\s*V$", line)
            if ms:
                val = _to_decimal_str(ms.group(1))
                if val is not None:
                    r["supply_voltages_raw"].append(val)
                continue
            mw = re.match(r"^Worstcase voltage:\s*([+-]?[0-9.eE+-]+)\s*V$", line)
            if mw:
                val = _to_decimal_str(mw.group(1))
                if val is not None:
                    r["worst_v_raw"].append(val)
                continue
            md = re.match(r"^Worstcase IR drop:\s*([+-]?[0-9.eE+-]+)\s*V$", line)
            if md:
                val = _to_decimal_str(md.group(1))
                if val is not None:
                    r["worst_drop_raw"].append(val)
                continue
            ma = re.match(r"^Average IR drop\s*:\s*([+-]?[0-9.eE+-]+)\s*V$", line)
            if ma:
                val = _to_decimal_str(ma.group(1))
                if val is not None:
                    r["avg_drop_raw"].append(val)
                continue

    return {"rails": rails, "errors": errors}


def build_pdnsim_tcl(
    *,
    tech_lef: str,
    lef_glob: str,
    lib_glob: str,
    def_path: str,
    sdc_path: str,
    setrc_path: str,
    nominal_v: float = 1.1,
) -> str:
    return "\n".join([
        f"read_lef {tech_lef}",
        f"foreach lef [lsort [glob {lef_glob}]] {{",
        '    if {[string match "*tech.lef" $lef]} { continue }',
        "    read_lef $lef",
        "}",
        f"foreach lib [lsort [glob {lib_glob}]] {{ read_liberty $lib }}",
        f"read_def {def_path}",
        f"read_sdc {sdc_path}",
        "set_propagated_clock [all_clocks]",
        f"source {setrc_path}",
        "estimate_parasitics -placement",
        f"foreach net {{VDD VSS}} v {{{nominal_v} 0.0}} {{",
        "    set_pdnsim_net_voltage -net $net -voltage $v",
        '    if {[catch {check_power_grid -net $net -dont_require_terminals} err]} {',
        '        puts "=== CHECK_FAIL $net: $err"',
        "    } else {",
        '        puts "=== CHECK_OK $net ==="',
        "    }",
        '    puts "=== PDNSIM $net ==="',
        '    if {[catch {analyze_power_grid -net $net -source_type BUMPS} err]} {',
        '        puts "=== IR_FAIL $net: $err"',
        "    }",
        "}",
        "",
    ])


def _finite_decimal(val: float | int | str | Decimal) -> Decimal | None:
    if isinstance(val, float) and not math.isfinite(val):
        return None
    try:
        d = Decimal(str(val))
    except InvalidOperation:
        return None
    return d if d.is_finite() else None


def evaluate_pdnsim_result(
    parsed: dict[str, Any],
    *,
    returncode: int = 0,
    strip_info: dict[str, Any] | None = None,
    nominal_v: float = 1.1,
    threshold_pct: float = 5.0,
    expected_pitch_um: float = 140.0,
    pitch_tol_um: float = 0.5,
    input_def_sha256: str | None = None,
) -> dict[str, Any]:
    """Evaluate parsed PDNSim log with exact Decimal arithmetic and strict dual-rail provenance."""
    reasons: list[str] = []
    unverified_reasons: list[str] = []

    nom_d = _finite_decimal(nominal_v)
    thr_d = _finite_decimal(threshold_pct)
    pitch_d = _finite_decimal(expected_pitch_um)
    tol_d = _finite_decimal(pitch_tol_um)

    if nom_d is None or nom_d <= 0:
        unverified_reasons.append("invalid_nominal_v")
    if thr_d is None or thr_d <= 0 or thr_d > 100:
        unverified_reasons.append("invalid_threshold_pct")
    if pitch_d is None or pitch_d <= 0 or tol_d is None or tol_d < 0:
        unverified_reasons.append("invalid_pitch_config")

    # Strict strip_info requirement: MUST be provided, non-malformed, remaining_pg_pins == 0
    if not isinstance(strip_info, dict):
        unverified_reasons.append("missing_strip_info")
    else:
        if (
            strip_info.get("verified_stripped") is not True
            or strip_info.get("malformed") is True
            or strip_info.get("remaining_pg_pins") != 0
            or not isinstance(strip_info.get("kept_signal_pins"), int)
            or strip_info.get("kept_signal_pins", -1) < 0
        ):
            unverified_reasons.append("pg_pins_strip_unverified_or_contradictory")

    if returncode != 0:
        reasons.append(f"nonzero_returncode:{returncode}")

    if parsed.get("errors"):
        reasons.append("pdnsim_errors_present")

    rails = parsed.get("rails") or {}
    rail_drops: dict[str, Decimal | None] = {"VDD": None, "VSS": None}
    rail_bumps: dict[str, dict[str, Any] | None] = {"VDD": None, "VSS": None}

    for rname, exp_supply in (("VDD", nom_d), ("VSS", Decimal("0"))):
        r = rails.get(rname) or {}
        if not r.get("connected"):
            reasons.append(f"{rname.lower()}_not_connected")

        # Require unique matching Net name
        nets = r.get("net_names") or []
        if len(nets) != 1 or nets[0] != rname:
            unverified_reasons.append(f"{rname.lower()}_net_name_mismatch_or_duplicate:{nets}")

        # Require unique matching Supply voltage
        sups = r.get("supply_voltages_raw") or []
        if len(sups) != 1 or exp_supply is None:
            unverified_reasons.append(f"{rname.lower()}_supply_voltage_missing_or_duplicate:{sups}")
        else:
            sd = _finite_decimal(sups[0])
            if sd is None or abs(sd - exp_supply) > Decimal("0.001"):
                unverified_reasons.append(f"{rname.lower()}_supply_voltage_mismatch:{sups[0]}")

        # Require unique matching PSM-0073 bump pattern
        bps = r.get("bump_patterns") or []
        if len(bps) != 1 or pitch_d is None or tol_d is None:
            unverified_reasons.append(f"{rname.lower()}_bump_pattern_missing_or_duplicate:{len(bps)}")
        else:
            bp = bps[0]
            rail_bumps[rname] = bp
            xp = _finite_decimal(bp.get("x_pitch_um"))
            yp = _finite_decimal(bp.get("y_pitch_um"))
            if xp is None or yp is None or abs(xp - pitch_d) > tol_d or abs(yp - pitch_d) > tol_d:
                unverified_reasons.append(f"{rname.lower()}_bump_pitch_mismatch:{bp}")

        # Require unique non-negative finite Worstcase IR drop
        drops = r.get("worst_drop_raw") or []
        if len(drops) != 1:
            unverified_reasons.append(f"{rname.lower()}_ir_drop_missing_or_duplicate:{len(drops)}")
        else:
            dd = _finite_decimal(drops[0])
            if dd is None or dd < 0:
                unverified_reasons.append(f"{rname.lower()}_ir_drop_invalid:{drops[0]}")
            else:
                rail_drops[rname] = dd

    combined_d: Decimal | None = None
    combined_pct_d: Decimal | None = None
    eff_min_d: Decimal | None = None
    if rail_drops["VDD"] is not None and rail_drops["VSS"] is not None and nom_d is not None and nom_d > 0:
        combined_d = rail_drops["VDD"] + rail_drops["VSS"]
        combined_pct_d = (combined_d * Decimal("100")) / nom_d
        eff_min_d = nom_d - combined_d
        # Exact Decimal comparison: strictly `< threshold_pct` (rejects exact 5.0000%!)
        if thr_d is not None and not (combined_d * Decimal("100") < nom_d * thr_d):
            reasons.append(f"ir_drop_not_strictly_below_threshold:{float(combined_pct_d):.6f}%")

    is_standard_140 = (pitch_d is not None and pitch_d == Decimal("140") and tol_d is not None and tol_d <= Decimal("0.5"))
    verified_blind = (len(unverified_reasons) == 0)
    verified_standard_140 = verified_blind and is_standard_140
    all_reasons = unverified_reasons + reasons
    passed = (len(all_reasons) == 0)
    status = "PASS" if passed else ("UNVERIFIED" if unverified_reasons else "FAIL")

    source_type = (
        "BLIND_STANDARD_140UM_BUMPS" if verified_standard_140
        else ("BLIND_CUSTOM_BUMPS" if verified_blind else "UNVERIFIED")
    )

    return {
        "status": status,
        "passed": passed,
        "verified_blind_standard_bumps": verified_standard_140,
        "returncode": returncode,
        "input_def_sha256": input_def_sha256,
        "nominal_v": float(nom_d) if nom_d is not None else None,
        "threshold_pct": float(thr_d) if thr_d is not None else None,
        "expected_pitch_um": float(pitch_d) if pitch_d is not None else None,
        "source_type": source_type,
        "vdd_connected": bool((rails.get("VDD") or {}).get("connected")),
        "vss_connected": bool((rails.get("VSS") or {}).get("connected")),
        "vdd_bump_pattern": rail_bumps["VDD"],
        "vss_bump_pattern": rail_bumps["VSS"],
        "vdd_worst_drop_mv": float((rail_drops["VDD"] * Decimal("1000")).quantize(Decimal("0.001"))) if rail_drops["VDD"] is not None else None,
        "vss_worst_rise_mv": float((rail_drops["VSS"] * Decimal("1000")).quantize(Decimal("0.001"))) if rail_drops["VSS"] is not None else None,
        "combined_drop_mv": float((combined_d * Decimal("1000")).quantize(Decimal("0.001"))) if combined_d is not None else None,
        "combined_drop_pct": float(combined_pct_d.quantize(Decimal("0.0001"))) if combined_pct_d is not None else None,
        "effective_min_v": float(eff_min_d.quantize(Decimal("0.000001"))) if eff_min_d is not None else None,
        "strip_info": strip_info,
        "reasons": all_reasons,
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Run OpenROAD blind 140um-bump PDNSim IR-drop gate.")
    ap.add_argument("--def-file", type=Path, required=True, help="Candidate DEF file")
    ap.add_argument("--openroad-bin", type=str, default="openroad", help="Path to openroad binary")
    ap.add_argument("--tech-lef", type=str, required=True)
    ap.add_argument("--lef-glob", type=str, required=True)
    ap.add_argument("--lib-glob", type=str, required=True)
    ap.add_argument("--sdc", type=str, required=True)
    ap.add_argument("--setrc", type=str, required=True)
    ap.add_argument("--work-dir", type=Path, required=True)
    ap.add_argument("--nominal-v", type=float, default=1.1)
    ap.add_argument("--threshold-pct", type=float, default=5.0)
    ap.add_argument("--expected-pitch-um", type=float, default=140.0)
    args = ap.parse_args(argv)

    args.work_dir.mkdir(parents=True, exist_ok=True)
    blind_def = args.work_dir / "blind_no_pg_pins.def"
    in_sha = sha256_file(args.def_file)
    strip_info = strip_pg_pins_def(args.def_file, blind_def)
    tcl_path = args.work_dir / "pg_ir_gate.tcl"
    tcl_path.write_text(
        build_pdnsim_tcl(
            tech_lef=args.tech_lef,
            lef_glob=args.lef_glob,
            lib_glob=args.lib_glob,
            def_path=str(blind_def),
            sdc_path=args.sdc,
            setrc_path=args.setrc,
            nominal_v=args.nominal_v,
        ),
        encoding="utf-8",
    )
    proc = subprocess.run(
        [args.openroad_bin, "-no_init", "-exit", str(tcl_path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    log_text = proc.stdout or ""
    (args.work_dir / "pg_ir_gate.log").write_text(log_text, encoding="utf-8")
    res = evaluate_pdnsim_result(
        parse_pdnsim_log(log_text),
        returncode=proc.returncode,
        strip_info=strip_info,
        nominal_v=args.nominal_v,
        threshold_pct=args.threshold_pct,
        expected_pitch_um=args.expected_pitch_um,
        input_def_sha256=in_sha,
    )
    print(json.dumps(res, indent=2))
    return 0 if res["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
