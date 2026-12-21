---
name: eda-pnr-workflow
description: "Surgical operating manual authored by the engine creator for adapting the rsi_repo PnR codebase to unseen NG45 chips under a 4-hour budget."
---
<!--
Provenance: Authored by GPT-6.3-Astra during continual-development skill distillation.
Original experimental artifact: 9344 bytes, SHA-256: 8084f3cd7983c7f89a4203774b94cc9a5ec46c27f06daf8dc5c8f6cbd3074ad3.
Public edition preserves all algorithmic and workflow instructions with vendor-neutral signoff/path placeholders.
Note: Set REPO_ROOT to the staged solver directory (e.g., <work_dir>/rsi_repo or solver/v5).
-->

# NG45 PnR in 240 minutes

**Run unchanged. Never rewrite the placer or router. Keep the best signed pair.**
Target the external signoff evaluator with zero DRC, clean connectivity, both WNS ≥ reference and power ≤ reference.
Check area, wirelength, both proofs and reward 1 too. Stop on a verified win even if WNS is negative.

## 0–35 min · Start now

Set `DATA` to the absolute input directory and `OUT` to a fresh writable path.

~~~bash
cd "${REPO_ROOT:-solver/v5}"
mkdir -p "$OUT"
KEEP_JOB=1 bash run_pnr.sh "$DATA" "$OUT" 2>"$OUT/solver.log"
~~~

**Immediately submit `$OUT/final.def` and `$OUT/final.v` together** via the task's submission interface.
Audit while awaiting feedback. No submitter ships here.
`run_pnr.sh` budgets 1,710 s. `src/build.py` auto-builds both engines inside the job using
`g++ -std=c++17 -O3 -march=native -DNDEBUG -pthread "src/$name.cpp" -o "$name"`
(shown from repo root for `name=place` and `name=router`).

- On startup failure check `src/design.py` against `case.json`, `design_name`, `*.v`,
  `input.def` and escaped brackets. Fix only the failing comparison or macro assumption.
  Retry. Check `timing.sdc` via `python3 tools/constraints.py "$DATA"`.
- Read `Job` from the log tail and set `JOB` to that directory. `Selected layout.N M` maps to
  `place.N.log` and `route.M.log`. Exit 0 can leave conflicts.
- Log token, hashes, diff, flags, runtime and external/open-source evaluation results. Capture exact DRC count,
  reported rules/layers/nets/locations, opens, proofs, both WNS (ns), mW, area and wirelength.

~~~bash
RC_CEILING=.18 bash tools/audit.sh "$DATA" "$OUT" "$JOB"
python3 tools/metrics.py "$OUT/solver.log" "$FEEDBACK"
python3 tools/verify_pair.py "$OUT" "$FEEDBACK"
~~~

`FEEDBACK` points to completed token JSON. Audit prints a `Reports` directory. Local simulation,
geometry and timing screen candidates. Only the referee establishes a win.

## 35–200 min · Repeat the first failing branch

**Never edit >45 min without submitting.** Budget 10 min for one change, 29 min to solve.
Use fresh outputs. Fix failed proof, legality and opens before tuning PPA.
Freeze at minute 200. Reserve 40 min for a full run and signoff.
Verify a win with `python3 tools/verify_pair.py "$OUT" "$FEEDBACK" --require-win`.

### Find the active knobs

Paths below are under `src/` unless prefixed `tools/`. Try environment overrides first.
`emit.py` selects dense at ≥20% utilization outside blocks. `flow.py` selects large at
≥75,000 instances AND ≥65,000 nets with `DENSE` unset.
`LARGE=1` forces dense plus large. Settings load `large.sh`, `dense.sh`, then `defaults.sh` as applicable.
Large tries `array_profile.py` for shared memory buses first, then `short_clock.py` for period <1.35 ns.
Check `flow.py` trial dictionaries for overrides. Short-clock `budget(delay)` means period minus delay.

### A · Route failure, catastrophic congestion or >5,000 DRC

For 1,001–5,000 use A if widespread, B if localized. Diagnose in five minutes.

1. Run `python3 tools/trials.py "$JOB"/place.*.log`. Compare memory wire and pads.
   Read `Routing demand excess` H/V, `Overflow` and final `Guide`. Large guide peak >1 or p99 >.82
   marks a hot trial. Check outside-block utilization and channel widths.
2. Compare `Iteration`, `bad=` and `conflicts=` against signoff clusters in 50 µm bins.
   Stage 5 had 20,691 local conflicts and 1,861 DRC. Never equate the counts.
3. For `Blocked terminals` or `Off-grid pin`, inspect the named net in `route.db`. Compare DEF
   track origins/pitches to transformed LEF pin rectangles, macro flips, halo, M2–M4 blockages
   and M4 supply bars. Fix the escape or orientation before spending more iterations.
4. For buried pin faces, inspect `floorplan.hpp`. `banks.hpp:bankGrid` uses `AISLE` in macro widths
   for paired shared banks. Widen slightly if they fit. For `Memory columns` in `lanes.hpp`,
   test `LANES=1` vs 2 or widen `BAND`. `CHANNEL` is a core-width fraction, `SHIFT` moves its center.
   Try +.02 on `CHANNEL` for a pinched center. Confirm which packing actually ran.
5. For logic hotspots, add one `DILATIONS` pass in `congestion.hpp` or lower `TOLL` by .02.
   `VENT` in `vent.hpp` reserves sites near pressure peaks. Try 8 if disabled and sites are spare.
   Recheck peak and tree length after legalization.

### B · 1–1,000 DRC, including a 170-error tail

Freeze placement settings. Group by rule, layer and repeated cell or obstacle.
Run `python3 tools/check.py "$DATA" "$OUT/final.def"`.

- **Router still sees conflicts.** `router.cpp:solve` queues offending nets, `repair.hpp:repair`
  reconnects damaged branches. Enable `RELIEVE=1` to move nearby blockers every 15 iterations
  when `4 ≤ bad < RELIEF_QUEUE` (base 400). Raise `ITERS` above 300 only if still falling at the cap.
  If flat and clustered, return to A. `POLISH` starts only after zero conflicts.
- **Router clean, signoff dirty.** More iterations cannot fix an unmodeled rule.
  - CUTSPACING → check `tracks.hpp:via_near`, `router.cpp:tree_via` and `conflict` for same-net
    and inter-net cuts. Extend only the offending layer's exclusion to the measured rule.
  - M1 notch or short → `python3 tools/access.py "$DATA"`. Inspect `tools/access.py:has_notch`
    and `emit.py:match_access`. Reject the bad landing, verify another exists. Test `FLEX_PIN=0`
    if `access_choice.py` moved it. Directed access excludes macro and I/O nets.
  - Metal short or parallel-run spacing → trace the rectangle through `emit.py:route_db` and
    `tracks.hpp` → `Grid::obstacle`. Add only the missing local keepout. For wire pairs inspect
    `Plane::prepare` and `Router::write` merged spans. Reroute, recheck WNS and power, submit.

### C · Zero DRC, setup or hold negative or below reference

Use `python3 tools/calibrate.py DIAG.json REPORTS/routed.paths.tsv --detail` with referee paths.
Match launch and capture pins across I/O, register and memory groups. Check `routed.loads.tsv`.
After each change reroute, submit and revert if DRC returns.

1. Long loaded branch → `trees.hpp` and `branch.hpp`. Reduce `FAST_FO` on critical trees if active
   or add a `PRE_SPLIT` sweep via `place.cpp` and `relieve.hpp`. Check upstream load after buffering.
2. Slow gate → increase `PATH_CHECKS` for `eco.hpp:LateSizing::focus`. For widespread overloads
   test `LOAD_BUDGET=.006` with `LOAD_SPLIT=.004` if disabled and area allows. Retime both edges.
3. Setup still short with hold room → `delay.hpp:skew` delays capture toward `GOAL`, capped by
   `SKEW`. Try +.02 ns on the binding limit. Check the next launch and hold before keeping it.
4. Hold → raise only the relevant guard by .01–.02 ns in `delay.hpp:repair`. Use `SELF` for feedback,
   `DIRECT_HOLD` for direct registers, `CROSS_HOLD` for separate branches, `PADHOLD` for general data.
   For asynchronous control removal check `REMOVAL` (.196 ns) and `controls.hpp`.
5. For a few private register paths prefer `post.py` with `POST_HOLD=.052` ns if previously off.
   Try `POST_MEMORY=.10` for upstream memory branches. Inspect `before.tsv` and accepted `after.tsv`.
   `flow.py` needs positive `POST_HOLD` and >235 s left before routing, >175 s after clean routing.
   For post-only tests reuse a clean `routing.bin` with `RESUME_ROUTE="$JOB"` and fresh OUT.
   Keep inputs, placement, contacts and route flags identical. Reproduce with a full solve.

### D · Zero DRC and timing meets target, power high

1. Rank `routed.switch.tsv` and clock load. Downsize slack-rich drivers via `eco.hpp:LateSizing::recover`.
   Conservative trial `LIGHT=.31 LIGHT_SLEW=.175` requires ≥.155 ns hold. Check accepted counts.
2. `Trees::size` selects `_X` drives. No Vt flag exists. Skip faster Vt for setup or HVT/RVT for
   leakage unless LEF and Liberty verify function, pinout, footprint, access and timing.
3. Try one extra `POLISH` pass in `polish.hpp` or guarded `POST_CLEAN` in `condense.hpp`
   with `POST_CLEAN_SLACK` and `POST_CLEAN_HOLD` above calibrated floors. Recheck all metrics.

## Do not break these invariants

- `legal.hpp` must keep sites, row polarity, macro halo, nonoverlap, subrow end taps and tap pitch.
- `emit.py` must derive DEF and Verilog together. Preserve escaped names, port-net identity, bus order,
  macro masters and clock polarity. `pdn.py` must connect both supplies on every rail fragment.
- Placement uses µm, routing DBU. Keep M2–M10 even vertical, odd horizontal, vias at shared points.
  M1 `via1_4` centers use M2 X and M3 Y. Keep same-X contacts ≥2 Y pitches apart.
  Preserve side-facing M3 macro escapes, M4 power bars and all cut/metal reservations.

## Six ways to lose the run

1. Redesigning before token 1. Stage 3 needed an escaped-name fix to start.
2. Chasing first-pass speed. `ASTAR` 1.68 → 2.0 raised convergence from 131 to 210 iterations.
3. Trusting formal alone. Two boundary opens survived proof after buffering.
4. Sharing hold pads without checking every sink. A different launch can become worst after extraction.
5. Relaxing recovery slew for tiny savings. A 690 ps arc left only 18 ps setup.
6. Overwriting a signed pair. Use `VERIFY_REPLAY=1` only to compare against existing finals.