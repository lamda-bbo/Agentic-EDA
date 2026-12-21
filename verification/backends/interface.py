#!/usr/bin/env python3
"""Abstract signoff backend interface for Agentic EDA.

Commercial EDA backends are intentionally omitted from this public repository.
Users with valid licenses can implement ``SignoffBackend`` to connect their
own signoff evaluator; when unconfigured, ``UnconfiguredCommercialBackend``
explicitly returns ``status="unverified"`` and ``qualified=False``.
"""
from __future__ import annotations

from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any, Protocol, runtime_checkable


@dataclass
class SignoffResult:
    status: str  # "verified" | "failed" | "unverified"
    qualified: bool
    drc_violations: int | None = None
    connectivity_passed: bool | None = None
    max_cap_violations: int | None = None
    max_tran_violations: int | None = None
    double_cec_passed: bool | None = None
    setup_wns_ns: float | None = None
    hold_wns_ns: float | None = None
    power_mw: float | None = None
    area_um2: float | None = None
    wirelength_um: float | None = None
    message: str = ""
    extra: dict[str, Any] = field(default_factory=dict)

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    def to_solver_feedback(
        self,
        token: str,
        def_sha256: str,
        v_sha256: str,
        reward: int = 0,
    ) -> dict[str, Any]:
        """Convert to the neutral JSON schema consumed by solver/v5/tools/{metrics,verify_pair}.py.

        Forwards real formal proof / Pareto reports from ``self.extra`` without
        ever fabricating missing proofs.
        """
        fb: dict[str, Any] = {
            "stage": "done" if self.status == "verified" else self.status,
            "token": token,
            "qualified": self.qualified,
            "reward": reward,
            "candidate_def_sha256": def_sha256,
            "candidate_v_sha256": v_sha256,
            "double_cec_passed": self.double_cec_passed,
            "max_cap_viols": self.max_cap_violations,
            "max_tran_viols": self.max_tran_violations,
            "external_signoff": {
                "drc": self.drc_violations,
                "connectivity_passed": self.connectivity_passed,
                "setup_ns": self.setup_wns_ns,
                "hold_ns": self.hold_wns_ns,
                "power_mw": self.power_mw,
                "area_um2": self.area_um2,
                "signoff_wirelength_um": self.wirelength_um,
                "max_cap_viols": self.max_cap_violations,
                "max_tran_viols": self.max_tran_violations,
            },
        }
        for key in ("pareto_report", "logic", "submitted_netlist"):
            if key in self.extra:
                fb[key] = self.extra[key]
        return fb


@runtime_checkable
class SignoffBackend(Protocol):
    name: str

    def evaluate(
        self,
        design_dir: Path,
        routed_def: Path,
        routed_verilog: Path,
        sdc_path: Path | None = None,
    ) -> SignoffResult:
        ...


class UnconfiguredCommercialBackend:
    """Safe placeholder when no licensed external signoff backend is attached.

    Always returns ``status="unverified"`` and ``qualified=False`` so local
    checks can never be mistaken for full external signoff.
    """

    name = "unconfigured-commercial-backend"

    def evaluate(
        self,
        design_dir: Path,
        routed_def: Path,
        routed_verilog: Path,
        sdc_path: Path | None = None,
    ) -> SignoffResult:
        return SignoffResult(
            status="unverified",
            qualified=False,
            message=(
                "No external commercial signoff backend is configured. "
                "Provide a custom SignoffBackend implementation or use OpenROADBackend "
                "for open-source DEF/placement/timing sanity checks."
            ),
        )
