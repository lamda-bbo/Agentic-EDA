#!/usr/bin/env python3
"""Open-source DEF read, placement, and timing sanity-check adapter via OpenROAD.

Note: This adapter reads the routed DEF with LEF/Liberty/SDC collateral and runs
``check_placement`` / ``report_wns`` / ``report_tns``. It does not substitute for
full external signoff or Double CEC, so it always returns ``qualified=False``.
"""
from __future__ import annotations

import shutil
import subprocess
import tempfile
from pathlib import Path

from verification.backends.interface import SignoffResult


def _tcl_quote(path: Path) -> str:
    """Safely brace-quote a filesystem path for Tcl commands."""
    s = str(path.resolve())
    if "{" in s or "}" in s or "\n" in s or "\r" in s:
        raise ValueError(f"Unsupported special character in path for Tcl: {s}")
    return "{" + s + "}"


class OpenROADBackend:
    """Runs OpenROAD DEF read, check_placement, and STA sanity checks."""

    name = "openroad-sanity-check"

    def __init__(self, openroad_bin: str = "openroad") -> None:
        self.openroad_bin = openroad_bin

    def evaluate(
        self,
        design_dir: Path,
        routed_def: Path,
        routed_verilog: Path,
        sdc_path: Path | None = None,
    ) -> SignoffResult:
        if shutil.which(self.openroad_bin) is None:
            return SignoffResult(
                status="unverified",
                qualified=False,
                message=f"OpenROAD binary not found in PATH: {self.openroad_bin}",
            )
        if not routed_def.is_file() or not routed_verilog.is_file():
            return SignoffResult(
                status="failed",
                qualified=False,
                message="Candidate DEF or Verilog file is missing.",
            )

        lefs = sorted((design_dir / "lef").glob("*.lef")) or sorted(design_dir.glob("*.lef"))
        libs = sorted((design_dir / "lib").glob("*.lib")) or sorted(design_dir.glob("*.lib"))
        if not lefs or not libs:
            return SignoffResult(
                status="unverified",
                qualified=False,
                message=f"No LEF/LIB collateral found under {design_dir} (checked lef/, lib/, and root).",
            )
        if sdc_path is not None and not sdc_path.is_file():
            return SignoffResult(
                status="unverified",
                qualified=False,
                message=f"Requested SDC file does not exist: {sdc_path}",
            )

        with tempfile.TemporaryDirectory() as td:
            tcl = Path(td) / "verify.tcl"
            lines = [f"read_lef {_tcl_quote(p)}" for p in lefs]
            lines += [f"read_liberty {_tcl_quote(p)}" for p in libs]
            lines.append(f"read_def {_tcl_quote(routed_def)}")
            if sdc_path and sdc_path.is_file():
                lines.append(f"read_sdc {_tcl_quote(sdc_path)}")
            lines += [
                "check_placement -verbose",
                "report_tns",
                "report_wns",
                "exit 0",
            ]
            tcl.write_text("\n".join(lines) + "\n", encoding="utf-8")
            proc = subprocess.run(
                [self.openroad_bin, "-exit", str(tcl)],
                capture_output=True,
                text=True,
                timeout=600,
                check=False,
            )
            ok = proc.returncode == 0
            return SignoffResult(
                status="verified" if ok else "failed",
                qualified=False,  # OpenROAD sanity check is not a full signoff pass
                message="OpenROAD DEF/placement/timing sanity check completed (does not replace full signoff or Double CEC).",
                extra={
                    "verification_scope": "openroad_sanity",
                    "timing_checked": bool(sdc_path and sdc_path.is_file()),
                    "double_cec_checked": False,
                    "returncode": proc.returncode,
                    "stdout_tail": proc.stdout[-1000:],
                    "stderr_tail": proc.stderr[-1000:],
                },
            )
