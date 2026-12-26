#!/usr/bin/env python3
"""Automated unit, syntax-compilation, integrity, and negative security tests."""
from __future__ import annotations
import importlib.util
import tempfile

import io
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from scripts.manifest_utils import copy_verified, validate_manifest
from scripts.verify_artifacts import verify_directory
from verification.backends.interface import SignoffBackend, SignoffResult, UnconfiguredCommercialBackend
from verification.common.static_audit import audit_directory
from verification.common.zero_logic_gate import check_zero_logic_rewrite
from verification.cu3d.gates import FOURTEEN_GATES, GateEvaluation
from verification.cu3d.scoring import compute_pareto_rewards


class TestReleaseSuite(unittest.TestCase):
    def test_all_python_files_compile_cleanly(self) -> None:
        py_files = sorted(p for p in ROOT.rglob("*.py") if "__pycache__" not in p.parts)
        self.assertGreaterEqual(len(py_files), 50)
        for p in py_files:
            src = p.read_text(encoding="utf-8")
            compile(src, str(p.relative_to(ROOT)), "exec")

    def test_v5_static_audit_zero_hardcoding(self) -> None:
        failures = audit_directory(ROOT / "solver/v5")
        self.assertEqual(failures, [], f"Static audit failures: {failures[:5]}")

    def test_zero_logic_gate_positive_and_hardened_negatives(self) -> None:
        golden = """
module top(input a, input b, output y);
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  OR2_X1  u2 (.A1(n1), .A2(b), .ZN(y));
endmodule
"""
        legal_sized = """
module top(input a, input b, output y);
  AND2_X4 u1 (.A1(a), .A2(b), .ZN(n1));
  BUF_X2  b1 (.A(n1), .Z(n1b));
  OR2_X2  u2 (.A1(n1b), .A2(b), .ZN(y));
endmodule
"""
        illegal_rewritten = """
module top(input a, input b, output y);
  NAND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  OR2_X1   u2 (.A1(n1), .A2(b), .ZN(y));
endmodule
"""
        single_line_illegal = "module top(input a, input b, output y); NAND2_X1 u1 (.A1(a), .A2(b), .ZN(n1)); OR2_X1 u2 (.A1(n1), .A2(b), .ZN(y)); endmodule"
        multi_inst_illegal = """
module top(input a, input b, output y);
  wire t;
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(t)),
          u2 (.A1(t), .A2(t), .ZN(y));
endmodule
"""
        attr_added_illegal = """
module top(input a, input b, output y);
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  (* keep = 1 *) AND2_X1 u_sneaky (.A1(a), .A2(b), .ZN(n2));
  OR2_X1  u2 (.A1(n1), .A2(b), .ZN(y));
endmodule
"""
        dup_across_buf_illegal = """
module top(input a, input b, output y);
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  BUF_X2  u1 (.A(n1), .Z(n1b));
  OR2_X1  u2 (.A1(n1b), .A2(b), .ZN(y));
endmodule
"""
        line_comment_trap_illegal = """
module top(input a, input b, output y);
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  // /*
  (* keep = 1 *) OR2_X1 u3 (.A1(a), .A2(b), .ZN(t));
  // */
  OR2_X1  u2 (.A1(n1), .A2(b), .ZN(y));
endmodule
"""
        escaped_dup_illegal = """
module top(input a, input b, output y);
  AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1));
  BUF_X2  \\u1 (.A(n1), .Z(n1b));
  OR2_X1  u2 (.A1(n1b), .A2(b), .ZN(y));
endmodule
"""
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "g.v").write_text(golden)
            (p / "ok.v").write_text(legal_sized)
            (p / "bad.v").write_text(illegal_rewritten)
            (p / "single_bad.v").write_text(single_line_illegal)
            (p / "multi_bad.v").write_text(multi_inst_illegal)
            (p / "attr_bad.v").write_text(attr_added_illegal)
            (p / "dup_buf_bad.v").write_text(dup_across_buf_illegal)
            (p / "comment_trap.v").write_text(line_comment_trap_illegal)
            (p / "esc_dup.v").write_text(escaped_dup_illegal)
            (p / "empty.v").write_text("")
            self.assertTrue(check_zero_logic_rewrite(p / "g.v", p / "ok.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "bad.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "single_bad.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "multi_bad.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "attr_bad.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "dup_buf_bad.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "comment_trap.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "esc_dup.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "empty.v", p / "empty.v")["passed"])

    def test_static_audit_rejects_missing_and_empty_dirs(self) -> None:
        self.assertTrue(len(audit_directory(ROOT / "definitely_missing_dir_xyz")) > 0)
        self.assertTrue(len(audit_directory(ROOT / "artifacts", check_docs=True)) > 0)
        with tempfile.TemporaryDirectory() as td:
            self.assertTrue(len(audit_directory(Path(td))) > 0)

    def test_unconfigured_commercial_backend_and_adapter(self) -> None:
        import hashlib
        b = UnconfiguredCommercialBackend()
        self.assertIsInstance(b, SignoffBackend)
        res = b.evaluate(Path("/nonexistent"), Path("/nonexistent/a.def"), Path("/nonexistent/a.v"))
        self.assertEqual(res.status, "unverified")
        self.assertFalse(res.qualified)

        # End-to-end SignoffResult.to_solver_feedback() -> verify_pair.verify(..., require_win=True, require_drv_clean=True)
        sys.path.insert(0, str(ROOT / "solver/v5/tools"))
        import verify_pair  # type: ignore
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "final.def").write_bytes(b"VERSION 5.8 ;\nEND DESIGN\n")
            (p / "final.v").write_bytes(b"module top; endmodule\n")
            def_sha = hashlib.sha256((p / "final.def").read_bytes()).hexdigest()
            v_sha = hashlib.sha256((p / "final.v").read_bytes()).hexdigest()
            checks = {
                k: True for k in (
                    "def_sha256_bound", "netlist_sha256_bound", "qualified",
                    "infrastructure_passed", "logic_proven", "netlist_proven", "drc_zero",
                    "setup_beats_reference", "hold_beats_reference",
                    "power_beats_reference", "area_beats_reference",
                    "wirelength_beats_reference",
                )
            }
            fb = SignoffResult(
                status="verified", qualified=True, drc_violations=0, connectivity_passed=True,
                max_cap_violations=0, max_tran_violations=0, double_cec_passed=True,
                setup_wns_ns=0.1, hold_wns_ns=0.05, power_mw=100.0, area_um2=200000.0, wirelength_um=1400000.0,
                extra={
                    "pareto_report": {
                        "artifacts_sha256": {"final.def": def_sha, "final.v": v_sha},
                        "checks": checks,
                        "all_passed": True,
                    },
                    "logic": {"status": "proven", "state_instances": 10, "observations": 20},
                    "submitted_netlist": {"status": "proven", "state_instances": 10, "observations": 20},
                },
            ).to_solver_feedback("1", def_sha, v_sha, reward=1)
            self.assertEqual(fb["external_signoff"]["signoff_wirelength_um"], 1400000.0)
            self.assertEqual(fb["external_signoff"]["drc"], 0)
            self.assertTrue(fb["double_cec_passed"])
            self.assertTrue(fb["pareto_report"]["all_passed"])

            fb_p = p / "fb.json"
            fb_p.write_text(json.dumps(fb))
            verify_pair.verify(p, fb_p, require_win=True, require_drv_clean=True)

            # Contradictory DRV (top-level 0, external_signoff 3) must fail
            bad_fb = json.loads(json.dumps(fb))
            bad_fb["external_signoff"]["max_cap_viols"] = 3
            (p / "bad_drv.json").write_text(json.dumps(bad_fb))
            with self.assertRaises(ValueError):
                verify_pair.verify(p, p / "bad_drv.json", require_win=True, require_drv_clean=True)

            # Bool reward=True must fail
            bad_bool = json.loads(json.dumps(fb))
            bad_bool["reward"] = True
            (p / "bad_bool.json").write_text(json.dumps(bad_bool))
            with self.assertRaises(ValueError):
                verify_pair.verify(p, p / "bad_bool.json", require_win=True, require_drv_clean=True)

            # Contradictory double_cec_passed, top-level drc, nested reward must ALL fail
            for name, mut in [
                ("bad_cec_false", lambda d: d.__setitem__("double_cec_passed", False)),
                ("bad_cec_none", lambda d: d.__setitem__("double_cec_passed", None)),
                ("bad_top_drc", lambda d: d.__setitem__("drc", 7)),
                ("bad_nested_reward", lambda d: d["external_signoff"].__setitem__("reward", 0)),
            ]:
                bad_case = json.loads(json.dumps(fb))
                mut(bad_case)
                (p / f"{name}.json").write_text(json.dumps(bad_case))
                with self.assertRaises(ValueError, msg=f"{name} should be rejected"):
                    verify_pair.verify(p, p / f"{name}.json", require_win=True, require_drv_clean=True)

    def test_zero_logic_gate_structural_regressions(self) -> None:
        golden = "module top(input a, input b, output y); AND2_X1 u1 (.A1(a), .A2(b), .ZN(y)); endmodule\n"
        assign_logic = "module top(input a, input b, output y); wire t; assign t = a & b; AND2_X1 u1 (.A1(t), .A2(b), .ZN(y)); endmodule\n"
        wire_decl_logic = "module top(input a, input b, output y); wire t = a & b; AND2_X1 u1 (.A1(t), .A2(b), .ZN(y)); endmodule\n"
        fake_buf = "module top(input a, input b, output y); AND2_X1 u1 (.A1(a), .A2(b), .ZN(n1)); BUF_Xfoo b1 (.A(n1), .Z(y)); endmodule\n"
        unclosed_comment = "module top(input a, input b, output y); AND2_X1 u1 (.A1(a), .A2(b), .ZN(y)); /* unclosed\nendmodule\n"
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "g.v").write_text(golden)
            (p / "asgn.v").write_text(assign_logic)
            (p / "wdecl.v").write_text(wire_decl_logic)
            (p / "fbuf.v").write_text(fake_buf)
            (p / "ucom.v").write_text(unclosed_comment)
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "asgn.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "wdecl.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "fbuf.v")["passed"])
            self.assertFalse(check_zero_logic_rewrite(p / "g.v", p / "ucom.v")["passed"])

    def test_emit_has_no_side_effecting_assert(self) -> None:
        emit_src = (ROOT / "solver/v5/src/emit.py").read_text(encoding="utf-8")
        self.assertNotIn("assert assign(", emit_src)

    def test_offline_handoff_and_strip_raw_code(self) -> None:
        sys.path.insert(0, str(ROOT / "experiments/self_improvement_and_transfer/offline_handoff"))
        import run_offline_handoff  # type: ignore
        import strip_raw_code  # type: ignore

        # Module docstring before `from __future__` must be stripped cleanly while remaining valid Python
        sample = '"""Module doc."""\nfrom __future__ import annotations\ndef f():\n    """fn doc"""\n'
        cleaned = strip_raw_code.strip_py_comments_and_docstrings(sample)
        compile(cleaned, "<test>", "exec")
        self.assertIn("from __future__ import annotations", cleaned)
        self.assertNotIn("Module doc.", cleaned)
        self.assertNotIn("fn doc", cleaned)

        # Staging work_dir inside the repository tree must be rejected
        with self.assertRaises(ValueError):
            run_offline_handoff.prepare_workspace("cold_start", ROOT / "tmp_forbidden_inside_repo")

        # code_skill regimen must strip comments/docs just like raw_code and stage SKILL.md
        with tempfile.TemporaryDirectory() as td:
            wd = Path(td) / "arm_code_skill"
            run_offline_handoff.prepare_workspace("code_skill", wd)
            self.assertTrue((wd / "skills/eda-pnr-workflow/SKILL.md").is_file())
            self.assertFalse((wd / "rsi_repo/PLAYBOOK.md").exists())
            self.assertFalse((wd / "rsi_repo/MANIFEST.json").exists())
            self.assertTrue((wd / "rsi_repo/run_pnr.sh").is_file())

    def test_cu3d_14_gates_and_scoring_reproduces_paper(self) -> None:
        self.assertEqual(len(FOURTEEN_GATES), 14)
        ev = GateEvaluation({name: True for name, _ in FOURTEEN_GATES})
        self.assertTrue(ev.qualified)

        cu = json.loads((ROOT / "results/face_to_face_3d.json").read_text(encoding="utf-8"))
        self.assertEqual(len(cu["runs"]), 8)
        r2_wins = s5_wins = 0
        for row in cu["runs"]:
            sc = compute_pareto_rewards(row["metrics_3d"], row["all_14_gates_pass"], ref_2d=row["ref_2d"], t_clk_ns=row["t_clk_ns"])
            self.assertTrue(sc["qualified"])
            r2_wins += int(sc["R_2D"] == 1)
            s5_wins += int(sc["strict_5dim_2d"] is True)
        self.assertEqual(r2_wins, 5)
        self.assertEqual(s5_wins, 4)

        # Non-bool qualified, bool/negative power, and negative hold must all be rejected
        sample = cu["runs"][0]
        bad_q = compute_pareto_rewards(sample["metrics_3d"], "False", ref_2d=sample["ref_2d"])  # type: ignore
        self.assertFalse(bad_q["qualified"])
        self.assertEqual(bad_q["R_2D"], 0)
        for bad_field in ({"power_total_mw": False}, {"power_total_mw": -1.0}, {"wl_nom_mm": 0.0}, {"tns_setup_ns": 1.0}):
            bad_m = dict(sample["metrics_3d"], **bad_field)
            bad_res = compute_pareto_rewards(bad_m, True, ref_2d=sample["ref_2d"])
            self.assertFalse(bad_res["qualified"], msg=f"Should reject {bad_field}")
            self.assertEqual(bad_res["R_2D"], 0)
        neg_hold = dict(sample["metrics_3d"], wns_hold_ns=-0.01)
        res_neg = compute_pareto_rewards(neg_hold, True, ref_2d=sample["ref_2d"])
        self.assertEqual(res_neg["R_2D"], 0)

    def test_manifest_validation_and_negative_cases(self) -> None:
        m = json.loads((ROOT / "artifacts/manifest.json").read_text(encoding="utf-8"))
        validate_manifest(m)
        with self.assertRaises(ValueError):
            validate_manifest({"design_count": 0, "file_count": 0, "designs": []})
        with self.assertRaises(ValueError):
            copy_verified(io.BytesIO(b"hello world"), None, "0" * 64, 5)
        with tempfile.TemporaryDirectory() as td:
            bad_m = Path(td) / "bad_manifest.json"
            bad_m.write_text('{"design_count": 0, "file_count": 0, "designs": []}')
            with self.assertRaises(ValueError):
                verify_directory(Path(td), "extracted", bad_m)

    def test_ispd26_score_and_12_of_12_results(self) -> None:
        sys.path.insert(0, str(ROOT / "experiments/human_experts_and_open_challenges/ispd2026/evaluation"))
        import ispd26_score  # type: ignore
        self.assertEqual(len(ispd26_score.BENCHMARKS), 12)
        ispd26_score.self_test()

        # Defaults fail-closed and NaN/negative/positive-TNS/overflow metrics must be rejected
        r = ispd26_score.BENCHMARKS["aes_cipher_top"]["or_rsz"]
        unqual = ispd26_score.compute_score(
            "aes_cipher_top", r["tns"], r["dp"], r["lp"], r["cap"], r["slew"], r["fanout"],
            r["max_gr"], r["tot_gr"], r["tool_rt"], r["flow_rt"], r["disp"],
        )
        self.assertFalse(unqual["qualified"])
        self.assertEqual(unqual["design_score"], 0.0)
        for bad_args in [
            (float("nan"), r["dp"]),
            (1000.0, r["dp"]),
            (-1e308, r["dp"]),
            (r["tns"], -1.0),
        ]:
            with self.assertRaises(ValueError, msg=f"Should reject {bad_args}"):
                ispd26_score.compute_score(
                    "aes_cipher_top", bad_args[0], bad_args[1], r["lp"], r["cap"], r["slew"], r["fanout"],
                    r["max_gr"], r["tot_gr"], r["tool_rt"], r["flow_rt"], r["disp"],
                    placement_legal=True, equiv_passed=True, floorplan_intact=True,
                )

        # Verify all 12/12 ISPD 2026 benchmark results sum accurately
        ispd = json.loads((ROOT / "results/ispd2026.json").read_text(encoding="utf-8"))
        rows = ispd["all_12_designs"]
        self.assertEqual(len(rows), 12)
        self.assertTrue(all(x["ours_raw"] > x["winning_team"] for x in rows))
        pub_sum = sum(x["ours_raw"] * x["weight"] for x in rows if x["split"] == "public")
        hid_sum = sum(x["ours_raw"] * x["weight"] for x in rows if x["split"] == "hidden")
        self.assertAlmostEqual(pub_sum, 1077.361462, places=4)
        self.assertAlmostEqual(hid_sum, 481.584107, places=4)
        self.assertAlmostEqual(pub_sum + hid_sum, 1558.945569, places=4)

    def test_headline_metrics_alignment(self) -> None:
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        results_md = (ROOT / "RESULTS.md").read_text(encoding="utf-8")
        for needle in ("1.56×", "1.95×", "1,558.95", "All 14 final layouts", "12 of the 14", "1.81×", "0.65×"):
            self.assertIn(needle, readme, f"Missing expected headline metric {needle!r} in README.md")
        for needle in ("1.56×", "1.95×", "1,558.95", "qualification", "VDD"):
            self.assertIn(needle, results_md, f"Missing expected disclosure/metric {needle!r} in RESULTS.md")
        self.assertNotIn("$1.", readme, "Avoid GitHub-fragile inline LaTeX math in README.md")
        self.assertNotIn("$1.", results_md, "Avoid GitHub-fragile inline LaTeX math in RESULTS.md")


    def test_smoke_ng45_manifests_and_guards(self) -> None:
        smoke_dir = ROOT / "examples/smoke_ng45"
        script = smoke_dir / "prepare_smoke.py"
        spec = importlib.util.spec_from_file_location("prepare_smoke", script)
        mod = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(mod)

        # Platform manifest: exactly 16 unique valid entries including pdn.tcl, make_tracks.tcl, LICENSE, README.md
        plat = mod.load_manifest(smoke_dir / "PLATFORM.sha256")
        self.assertEqual(len(plat), 16)
        self.assertEqual({rel for _, rel in plat}, set(mod.EXPECTED_PLATFORM_FILES))
        self.assertEqual(mod.UPSTREAM_RENAME.get("pdn.tcl"), "grid_strategy-M1-M4-M7.tcl")

        # Inputs manifest: exactly 4 unique valid entries per case
        inputs = mod.load_manifest(smoke_dir / "INPUTS.sha256")
        self.assertEqual(len(inputs), 8)
        for case_name in ("bank4", "bank19"):
            case_files = [rel for _, rel in inputs if rel.startswith(f"{case_name}/DATA/")]
            self.assertEqual(len(case_files), 4)

        # Default --work-dir must live inside gitignored build/
        src = script.read_text(encoding="utf-8")
        self.assertIn('default=Path("build/smoke_ng45")', src)
        self.assertNotIn("--skip-hash-check", src)

        # Safety guard: refuse to overwrite existing seed/ unless --force is passed
        with tempfile.TemporaryDirectory() as td:
            seed = Path(td) / "seed"
            seed.mkdir()
            with self.assertRaises(FileExistsError):
                mod.ensure_writable_target(seed, force=False, label="seed directory")
            mod.ensure_writable_target(seed, force=True, label="seed directory")
            self.assertFalse(seed.exists())


if __name__ == "__main__":
    unittest.main()
