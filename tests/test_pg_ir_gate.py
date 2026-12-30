"""Unit & adversarial provenance regression tests for the OpenROAD blind-140um-bump PG gate."""
from __future__ import annotations

import math
import tempfile
import unittest
from pathlib import Path

from verification.common.pg_ir_gate import (
    build_pdnsim_tcl,
    evaluate_pdnsim_result,
    parse_pdnsim_log,
    strip_pg_pins_def,
)

GOOD_LOG = """
=== CHECK_OK VDD ===
=== PDNSIM VDD ===
[INFO PSM-0073] Using bump pattern on metal10 with x-pitch 140.0000um, y-pitch 140.0000um, and size 70.0000um with a reduction factor of 3x.
Net              : VDD
Supply voltage   : 1.10e+00 V
Worstcase voltage: 1.0981e+00 V
Worstcase IR drop: 1.92e-03 V
Average IR drop  : 7.45e-04 V
=== CHECK_OK VSS ===
=== PDNSIM VSS ===
[INFO PSM-0073] Using bump pattern on metal10 with x-pitch 140.0000um, y-pitch 140.0000um, and size 70.0000um with a reduction factor of 3x.
Net              : VSS
Supply voltage   : 0.00e+00 V
Worstcase voltage: 1.82e-03 V
Worstcase IR drop: 1.82e-03 V
Average IR drop  : 7.51e-04 V
"""

STRIP_OK = {
    "seen_pins_section": True,
    "kept_signal_pins": 495,
    "removed_pg_pins": 2,
    "remaining_pg_pins": 0,
    "malformed": False,
    "verified_stripped": True,
}


class TestPgIrGate(unittest.TestCase):
    def test_strip_pg_pins_catches_aliases_net_and_use_clauses(self) -> None:
        sample = """VERSION 5.8 ;
DESIGN demo ;
PINS 5 ;
- clk_i + NET clk_i + DIRECTION INPUT + FIXED ( 0 0 ) N ;
-   VDD   + NET VDD + SPECIAL + DIRECTION INOUT + USE POWER
  + PORT + LAYER metal10 ( -100 -100 ) ( 100 100 ) + FIXED ( 500 500 ) N ;
- io_VSS + NET VSS + SPECIAL + DIRECTION INOUT + USE GROUND
  + PORT + LAYER metal10 ( -100 -100 ) ( 100 100 ) + FIXED ( 900 900 ) N ;
- custom_pwr + NET pwr_alt + USE POWER + FIXED ( 100 100 ) N ;
- rst_n + NET rst_n + DIRECTION INPUT + FIXED ( 10 0 ) N ;
END PINS
END DESIGN
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "in.def"
            dst = Path(td) / "out.def"
            src.write_text(sample, encoding="utf-8")
            info = strip_pg_pins_def(src, dst)
            out_txt = dst.read_text(encoding="utf-8")
        self.assertEqual(info["removed_pg_pins"], 3)
        self.assertEqual(info["kept_signal_pins"], 2)
        self.assertEqual(info["remaining_pg_pins"], 0)
        self.assertTrue(info["verified_stripped"])
        self.assertIn("PINS 2 ;", out_txt)
        self.assertNotIn("io_VSS", out_txt)
        self.assertNotIn("custom_pwr", out_txt)

    def test_strict_strip_info_and_dual_rail_binding_negatives(self) -> None:
        r_pass = evaluate_pdnsim_result(parse_pdnsim_log(GOOD_LOG), returncode=0, strip_info=STRIP_OK)
        self.assertTrue(r_pass["passed"])
        self.assertEqual(r_pass["status"], "PASS")
        self.assertEqual(r_pass["source_type"], "BLIND_STANDARD_140UM_BUMPS")
        self.assertTrue(r_pass["verified_blind_standard_bumps"])
        self.assertAlmostEqual(r_pass["combined_drop_pct"], 0.34, places=4)

        # Missing or contradictory strip_info MUST be UNVERIFIED
        for bad_strip in (None, {**STRIP_OK, "remaining_pg_pins": 2}, {**STRIP_OK, "verified_stripped": False}):
            r = evaluate_pdnsim_result(parse_pdnsim_log(GOOD_LOG), returncode=0, strip_info=bad_strip)
            self.assertFalse(r["passed"])
            self.assertEqual(r["status"], "UNVERIFIED")

        # Swapped VSS Net name -> VDD MUST be UNVERIFIED
        swapped = GOOD_LOG.replace("Net              : VSS", "Net              : VDD")
        r_sw = evaluate_pdnsim_result(parse_pdnsim_log(swapped), returncode=0, strip_info=STRIP_OK)
        self.assertFalse(r_sw["passed"])
        self.assertEqual(r_sw["status"], "UNVERIFIED")

        # Duplicate/conflicting bump pitch (100um then 140um) MUST be UNVERIFIED
        dup_bump = GOOD_LOG.replace(
            "=== PDNSIM VDD ===\n",
            "=== PDNSIM VDD ===\n[INFO PSM-0073] Using bump pattern on metal10 with x-pitch 100.0000um, y-pitch 100.0000um, and size 70.0000um with a reduction factor of 3x.\n",
        )
        r_db = evaluate_pdnsim_result(parse_pdnsim_log(dup_bump), returncode=0, strip_info=STRIP_OK)
        self.assertFalse(r_db["passed"])
        self.assertEqual(r_db["status"], "UNVERIFIED")

        # Duplicate Worstcase IR drop MUST be UNVERIFIED
        dup_drop = GOOD_LOG.replace("Worstcase IR drop: 1.92e-03 V", "Worstcase IR drop: 1.00e-01 V\nWorstcase IR drop: 1.92e-03 V")
        r_dd = evaluate_pdnsim_result(parse_pdnsim_log(dup_drop), returncode=0, strip_info=STRIP_OK)
        self.assertFalse(r_dd["passed"])
        self.assertEqual(r_dd["status"], "UNVERIFIED")

        # Custom 100um config must NEVER claim BLIND_STANDARD_140UM_BUMPS
        custom_log = GOOD_LOG.replace("140.0000um", "100.0000um")
        r_cust = evaluate_pdnsim_result(parse_pdnsim_log(custom_log), returncode=0, strip_info=STRIP_OK, expected_pitch_um=100.0)
        self.assertTrue(r_cust["passed"])
        self.assertFalse(r_cust["verified_blind_standard_bumps"])
        self.assertEqual(r_cust["source_type"], "BLIND_CUSTOM_BUMPS")

    def test_exact_5pct_54_boundary_pairs_and_non_finite_params_rejected(self) -> None:
        # All 54 integer mV pairs summing to exactly 55 mV (== 5.0% of 1.1 V) MUST FAIL!
        for vdd_mv in range(1, 55):
            vss_mv = 55 - vdd_mv
            log = (
                GOOD_LOG
                .replace("1.92e-03 V", f"{vdd_mv / 1000:.6f} V")
                .replace("1.82e-03 V", f"{vss_mv / 1000:.6f} V")
            )
            r = evaluate_pdnsim_result(parse_pdnsim_log(log), returncode=0, strip_info=STRIP_OK, nominal_v=1.1, threshold_pct=5.0)
            self.assertFalse(r["passed"], f"Exact 5.0% pair ({vdd_mv},{vss_mv}) mV must be rejected")
            self.assertEqual(r["status"], "FAIL")

        # Non-finite nominal_v / threshold_pct MUST be UNVERIFIED
        for bad_kwargs in (
            {"nominal_v": math.nan},
            {"nominal_v": math.inf},
            {"nominal_v": -1.1},
            {"threshold_pct": math.nan},
            {"threshold_pct": math.inf},
            {"threshold_pct": 0.0},
        ):
            r = evaluate_pdnsim_result(parse_pdnsim_log(GOOD_LOG), returncode=0, strip_info=STRIP_OK, **bad_kwargs)
            self.assertFalse(r["passed"], f"Bad kwargs {bad_kwargs} must be rejected")
            self.assertEqual(r["status"], "UNVERIFIED")

    def test_build_pdnsim_tcl_uses_dont_require_terminals(self) -> None:
        tcl = build_pdnsim_tcl(
            tech_lef="pdk/tech.lef",
            lef_glob="pdk/*.lef",
            lib_glob="pdk/*.lib",
            def_path="out/blind.def",
            sdc_path="design/timing.sdc",
            setrc_path="pdk/setRC.tcl",
        )
        self.assertIn("-dont_require_terminals", tcl)
        self.assertIn("-source_type BUMPS", tcl)



    def test_strip_pg_pins_same_physical_line_multi_pin_statements(self) -> None:
        sample = (
            "VERSION 5.8 ;\nDESIGN demo ;\nPINS 3 ;\n"
            "- clk + NET clk + DIRECTION INPUT + FIXED ( 0 0 ) N ; "
            "- io_VDD + NET VDD + SPECIAL + DIRECTION INOUT + USE POWER + FIXED ( 10 10 ) N ; "
            "- io_VSS + NET VSS + SPECIAL + DIRECTION INOUT + USE GROUND + FIXED ( 20 20 ) N ;\n"
            "END PINS\nEND DESIGN\n"
        )
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "same_line.def"
            dst = Path(td) / "out.def"
            src.write_text(sample, encoding="utf-8")
            info = strip_pg_pins_def(src, dst)
            out_txt = dst.read_text(encoding="utf-8")
        self.assertTrue(info["verified_stripped"])
        self.assertEqual(info["removed_pg_pins"], 2)
        self.assertEqual(info["kept_signal_pins"], 1)
        self.assertEqual(info["remaining_pg_pins"], 0)
        self.assertIn("PINS 1 ;", out_txt)
        self.assertNotIn("io_VDD", out_txt)
        self.assertNotIn("io_VSS", out_txt)
        self.assertIn("- clk ", out_txt)

if __name__ == "__main__":
    unittest.main()
