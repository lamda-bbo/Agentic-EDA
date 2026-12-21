#!/usr/bin/env python3
"""14-Gate Passive Hybrid-Bond Verification Specification for F2F 3D-ICs (Section 4.5)."""
from __future__ import annotations

from dataclasses import dataclass

PASSIVE_HB_NOMINAL_RESISTANCE_OHM = 38.3

FOURTEEN_GATES: tuple[tuple[str, str], ...] = (
    ("no_active_hb_cells", "Zero active/repeater hybrid-bond proxy cells in netlist or DEF"),
    ("placement_and_io_legal", "Legal tier-tagged cell placement, site alignment, and I/O pins"),
    ("iface_geom_clean", "Legal passive 6-via hybrid-bond stack geometry on bonding grid"),
    ("pg_mesh_intact", "Top/bottom die power-grid mesh and inter-die PG via stacks intact"),
    ("clock_tree_inductive_clean", "Valid propagated clock topology without illegal bypass"),
    ("cec1_ok", "First independent SAT-based combinational equivalence check passes"),
    ("cec2_ok", "Second independent SAT-based combinational equivalence check passes"),
    ("drc_zero", "Zero physical DRC violations on unified 17-metal F2F stack"),
    ("sig_conn_zero", "Zero signal connectivity opens or shorts"),
    ("pg_conn_zero", "Zero power/ground connectivity opens or shorts"),
    ("rc_spef_clean", "Zero unextracted nets and 100% cross-die SPEF two-color isolation with passive ~38.3 ohm HB stacks"),
    ("timing_coverage_clean", "Complete propagated-clock STA coverage across both dies"),
    ("ppa_metrics_complete", "All five PPA metrics (setup WNS, setup TNS, hold WNS, power, rWL) extracted"),
    ("snapshot_immutable", "Candidate DEF/Verilog hashes bound to immutable evaluator snapshot"),
)


@dataclass(frozen=True)
class GateEvaluation:
    gates: dict[str, bool]

    @property
    def qualified(self) -> bool:
        return all(self.gates.get(name, False) is True for name, _ in FOURTEEN_GATES)

    @property
    def failed_gates(self) -> list[str]:
        return [name for name, _ in FOURTEEN_GATES if self.gates.get(name) is not True]
