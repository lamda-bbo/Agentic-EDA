# Section 4.4 Supplementary Ablations

In addition to the three primary diagnostic ablations reported in Section 4.4, we document two supplementary controlled ablations:

- **Wrong-Way Short-Span Routing Ablation**: Holding placement and netlist fixed on `ariane136` while toggling wrong-way short-span routing reduces total vias from 1,757K to 1,352K (-23.1%).
- **Progressive Netlist/Macro Transfer Ablation**: Feeds agent-produced netlists and macro floorplans back into the reference flow to separate netlist restructuring from full physical co-design.

Full commercial-backend re-execution scripts for these supplementary experiments are omitted under our vendor-neutral policy (`SECURITY.md`); use `verification.backends.interface.SignoffBackend` if re-running with a licensed backend.
