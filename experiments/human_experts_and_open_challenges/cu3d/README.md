# Section 4.5: Legality-Aware Face-to-Face 3D-IC Protocol

This directory provides the 14-gate passive hybrid-bond specification (`verification/cu3d/gates.py`) and Pareto reward scorer (`verification/cu3d/scoring.py`; 4-dimensional relative non-inferiority vs. commercial 2D on setup WNS, setup TNS, power, and rWL plus hold WNS >= 0) used for our face-to-face 3D-IC experiments (Table 8).

- Per the initial release scope (`RELEASE_SCOPE.md`), 3D-IC final layout files and external 17-metal extraction scripts are not included in this repository and are not part of this initial repository release (see Section 5 of the paper for ongoing benchmark standardization).
- Run `python3 experiments/human_experts_and_open_challenges/cu3d/evaluate_3d_protocol.py` to recompute the 8/8 `qualified`, 5/8 `R_2D=1`, and 4/8 `strict_5dim_2d` outcomes from recorded 14-gate flags in `results/face_to_face_3d.json`.
