#!/usr/bin/env python3
"""E3-A Structural Pre-Check: Zero-Logic-Rewrite Instance & Cell-Family Lock.

Allows ONLY:
  - Drive-strength sizing (_X1/_X2/_X4/...) within the EXACT same logical cell
    family, preserving exact instance names.
  - Pure physical buffering / CTS / hold / DRV insertion or removal:
    BUF_X*, CLKBUF_X*, INV_X* (and physical fillers/taps).

Hardened parsing guarantees:
  - Strips /* ... */, //..., and (* ... *) Verilog attribute blocks before parsing.
  - Parses comma-separated multi-instance declarations (e.g., ``AND2_X1 u1 (...), u2 (...);``)
    by scanning balanced parentheses across each semicolon-delimited statement.
  - Fails closed if any instantiation statement has trailing unparseable tokens,
    duplicate instance names (including collisions between logic and buffer instances),
    or empty netlists (0 locked cells).
  - Returns exit code 1 when invoked directly on a failing pair.

Important scope note:
  This module is a structural pre-check and MUST be paired with independent
  SAT-based formal equivalence verification (Double CEC) to prove pin/net
  functional equivalence.
"""
from __future__ import annotations

import re
from collections import Counter
from pathlib import Path

ALLOWED_PHYS_RE = re.compile(
    r"^(?:(?:BUF|CLKBUF|INV)_X\d+|(?:FILLCELL|WELLTAP|ENDCAP|TAPCELL|ANTENNA)_[A-Za-z0-9_]+)$"
)
SIMPLE_ASSIGN_RE = re.compile(
    r"^assign\s+(?:\\[^\s]+|[A-Za-z_][A-Za-z0-9_$\[\]:]*)\s*=\s*(?:\\[^\s]+|[A-Za-z_][A-Za-z0-9_$\[\]:]*|1'[bB][01])$"
)
DECL_KEYWORDS = {
    "module", "endmodule", "input", "output", "inout", "wire", "reg",
    "supply0", "supply1", "tri", "parameter", "localparam",
    "defparam", "specparam", "integer", "real", "genvar",
}
IDENT_RE = re.compile(r"\\[^\s]+|[A-Za-z_][A-Za-z0-9_$]*")


def _strip_comments_and_attrs(txt: str) -> tuple[str, list[str]]:
    """Single-pass lexical stripper failing closed on unclosed /* or (* blocks."""
    out: list[str] = []
    errors: list[str] = []
    i, n = 0, len(txt)
    while i < n:
        ch = txt[i]
        if ch == '"':
            out.append(ch)
            i += 1
            while i < n:
                out.append(txt[i])
                if txt[i] == "\\" and i + 1 < n:
                    i += 1
                    out.append(txt[i])
                elif txt[i] == '"':
                    i += 1
                    break
                i += 1
            continue
        if ch == "\\":
            while i < n and not txt[i].isspace():
                out.append(txt[i])
                i += 1
            continue
        if ch == "/" and i + 1 < n and txt[i + 1] == "/":
            i += 2
            while i < n and txt[i] != "\n":
                i += 1
            continue
        if ch == "/" and i + 1 < n and txt[i + 1] == "*":
            end = txt.find("*/", i + 2)
            if end < 0:
                errors.append("Unclosed block comment /*")
                break
            out.append(" ")
            i = end + 2
            continue
        if ch == "(" and i + 1 < n and txt[i + 1] == "*":
            end = txt.find("*)", i + 2)
            if end < 0:
                errors.append("Unclosed Verilog attribute (*")
                break
            out.append(" ")
            i = end + 2
            continue
        out.append(ch)
        i += 1
    return "".join(out), errors


def _canon_ident(ident: str) -> str:
    """Canonicalize Verilog simple and escaped identifiers (\\u1 == u1 per IEEE 1364)."""
    return ident[1:] if ident.startswith("\\") else ident


def _parse_instance_list(rest: str) -> tuple[list[str], bool]:
    """Parse one or more ``inst_name ( ... )`` entries separated by commas."""
    insts: list[str] = []
    i, n = 0, len(rest)
    while True:
        while i < n and rest[i].isspace():
            i += 1
        if i >= n:
            return insts, False
        m = IDENT_RE.match(rest, i)
        if not m:
            return insts, False
        inst = m.group(0)
        i = m.end()
        while i < n and rest[i].isspace():
            i += 1
        if i >= n or rest[i] != "(":
            return insts, False
        depth = 0
        while i < n:
            ch = rest[i]
            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
                if depth == 0:
                    i += 1
                    break
            i += 1
        if depth != 0:
            return insts, False
        insts.append(inst)
        while i < n and rest[i].isspace():
            i += 1
        if i == n:
            return insts, True
        if rest[i] == ",":
            i += 1
            continue
        return insts, False


def _parse_locked_cells(vpath: Path) -> tuple[Counter, dict[str, str], int, list[str], list[str]]:
    txt, lex_errors = _strip_comments_and_attrs(vpath.read_text(encoding="utf-8", errors="replace"))
    fam_cnt: Counter = Counter()
    inst_fam: dict[str, str] = {}
    all_insts: set[str] = set()
    duplicates: list[str] = []
    parse_errors: list[str] = list(lex_errors)
    buf_cnt = 0

    for stmt in txt.split(";"):
        s = stmt.strip()
        if not s:
            continue
        while s.startswith("endmodule"):
            s = s[len("endmodule"):].strip()
        if not s:
            continue
        m = IDENT_RE.match(s)
        if not m:
            parse_errors.append(f"Unrecognized statement start: {s[:40]}")
            continue
        head = m.group(0)
        if head == "assign":
            if not SIMPLE_ASSIGN_RE.match(" ".join(s.split())):
                parse_errors.append(f"Non-alias assign expression disallowed: {s[:60]}")
            continue
        if head in DECL_KEYWORDS:
            if head in {"wire", "reg", "tri", "supply0", "supply1", "input", "output", "inout"} and "=" in s:
                parse_errors.append(f"Declaration initializer disallowed in zero-logic gate: {s[:60]}")
            continue
        rest = s[m.end():].lstrip()
        # Optional parameter override #(...) before instance list
        if rest.startswith("#"):
            p = rest.find("(")
            if p < 0:
                parse_errors.append(f"Malformed parameter list on {head}")
                continue
            depth = 0
            idx = p
            while idx < len(rest):
                if rest[idx] == "(":
                    depth += 1
                elif rest[idx] == ")":
                    depth -= 1
                    if depth == 0:
                        idx += 1
                        break
                idx += 1
            if depth != 0:
                parse_errors.append(f"Unbalanced parameter list on {head}")
                continue
            rest = rest[idx:].lstrip()

        insts, ok = _parse_instance_list(rest)
        if not ok or not insts:
            parse_errors.append(f"Failed to parse instance list for cell {head}: {s[:60]}")
            continue

        for inst in insts:
            canon = _canon_ident(inst)
            if canon in all_insts:
                duplicates.append(canon)
            all_insts.add(canon)
            if ALLOWED_PHYS_RE.match(head):
                buf_cnt += 1
                continue
            fam = re.sub(r"_X\d+$", "", head)
            fam_cnt[fam] += 1
            inst_fam[canon] = fam

    return fam_cnt, inst_fam, buf_cnt, duplicates, parse_errors


def check_zero_logic_rewrite(golden_v: Path, cand_v: Path) -> dict:
    gf, gi, gb, g_dups, g_errs = _parse_locked_cells(golden_v)
    cf, ci, cb, c_dups, c_errs = _parse_locked_cells(cand_v)

    missing_insts = sorted(set(gi) - set(ci))
    added_insts = sorted(set(ci) - set(gi))
    changed_fams = sorted(
        (k, gi[k], ci[k]) for k in (set(gi) & set(ci)) if gi[k] != ci[k]
    )
    fam_diffs = {
        k: cf[k] - gf[k] for k in sorted(set(gf) | set(cf)) if cf[k] != gf[k]
    }
    non_empty = len(gi) > 0 and len(ci) > 0
    passed = (
        non_empty
        and len(g_errs) == 0
        and len(c_errs) == 0
        and len(g_dups) == 0
        and len(c_dups) == 0
        and len(missing_insts) == 0
        and len(added_insts) == 0
        and len(changed_fams) == 0
        and len(fam_diffs) == 0
    )
    return {
        "passed": passed,
        "non_empty_netlists": non_empty,
        "golden_parse_errors": g_errs[:10],
        "cand_parse_errors": c_errs[:10],
        "duplicate_golden_instances": g_dups[:10],
        "duplicate_cand_instances": c_dups[:10],
        "golden_locked_cells": int(sum(gf.values())),
        "cand_locked_cells": int(sum(cf.values())),
        "golden_buf_inv_cells": int(gb),
        "cand_buf_inv_cells": int(cb),
        "missing_locked_count": len(missing_insts),
        "added_locked_count": len(added_insts),
        "changed_family_count": len(changed_fams),
        "missing_samples": missing_insts[:10],
        "added_samples": added_insts[:10],
        "changed_family_samples": [f"{k}: {g}->{c}" for k, g, c in changed_fams[:10]],
        "family_count_diffs": dict(list(fam_diffs.items())[:15]),
        "note": "Structural pre-check only; pair with independent Double CEC to certify pin/net functional equivalence.",
    }


if __name__ == "__main__":
    import json
    import sys

    rep = check_zero_logic_rewrite(Path(sys.argv[1]), Path(sys.argv[2]))
    print(json.dumps(rep, indent=2))
    raise SystemExit(0 if rep["passed"] else 1)
