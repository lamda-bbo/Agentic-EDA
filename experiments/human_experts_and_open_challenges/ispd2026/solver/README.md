# Post-placement optimizer for ASAP7

> **Public Source Release Note**: The prebuilt `opt` ELF binary is omitted from Git. Build from source before running `run.sh`:
> ```sh
> make -B
> bash run.sh <input_dir> <platform_dir> <output_dir> <top_module>
> ```

Build the optimizer from source (`make -B`) and run it through the shell entrypoint.

```sh
bash run.sh <input_dir> <platform_dir> <output_dir> <top_module>
```

The input directory contains `contest.def`, `contest.v` and `contest.sdc`.
The platform directory supplies ASAP7 LEF, Liberty and `util/setRC.tcl`.
Output names use the parent directory of the input directory, as specified
by the contest. The optimizer preserves the module already in the Verilog.
The top module argument is accepted for compatibility with the runner.

The complete C++20 source code (main.cpp + 24 headers) and the equivalent-cell CSV are included (the prebuilt ELF binary `opt` is omitted from Git; build via `make -B`). Runtime writes go to
the output directory. To rebuild in a writable copy, run `make -B` with
GCC 14 and OpenMP. The build targets x86-64-v3 and the script requests 16
threads. All C++ sources form one translation unit.

## Algorithm

1. Read the platform into canonical pin order and verify equivalent groups.
   Build a flat pin array, the connectivity graph and a site map that
   distinguishes fixed obstacles, ordinary sites and soft blockages.
2. Estimate initial timing and power scales. Cut combinational feedback
   edges for timing propagation only. Remove long placement detours and
   cluster loads to insert initial buffer trees.
3. Alternate legal placement with size and threshold changes. A reverse
   timing pass distributes endpoint penalties across near-critical arcs
   and estimates the effects of load and input slew. Liberty functions
   and conditional leakage tables drive the power estimates.
4. Prune branches. For gates shared by many critical paths, minimize
   weighted distances between the original terminals with a primal-dual
   placement pass. When timing permits, run a second placement pass
   to reduce switching energy on long wires, accepting the changes
   if the estimated savings justify the extra displacement.
   Compare direct connections, slack-based splits,
   shallow spanning trees and rectilinear Steiner trees. Use dynamic
   programming to place repeaters. Reconsider the root drive strength,
   reassign leaves and refine branch locations and sizes. Recompute
   timing and resize after each round of topology changes. Balance
   wire loads on each side of inserted repeaters at legal sites.
5. Evaluate discrete sizing trials in parallel and recheck them serially
   against previously accepted changes. Recompute timing and power after
   legalization and roll back batches that regress the estimated objective.
   When a large timing deficit remains, use the latest estimate of
   switched charge to bound energy cost and give critical gates more
   freedom to move. A final local search tests combinations of legal site, orientation
   and master, with new wire capacitances on the affected nets.
   On paths with positive slack, test lower-drive hold buffers in
   the permitted equivalence group. They can only replace cells on
   ordinary sites and must fit in the old footprint.
6. Repair remaining excessive loads where possible, check placement and
   buffer-tree connectivity, and emit DEF and Verilog from the same graph.

## Scope of the estimates

The parsers target flat gate-level contest netlists and the supplied
ASAP7 platform. The SDC reader supports the declarative commands used by
the contest, including clocks, I/O constraints, fanout, uncertainty,
clock groups and common path exceptions. It evaluates simple scalar
expressions. It does not execute arbitrary Tcl. Clock-domain timing uses
a conservative combined requirement at reconvergence.

The timing model uses interpolated Liberty data, estimated rectilinear
wirelength, lumped loads and approximate Elmore delays. The final
passes charge for excessive transition times at both drivers and receivers.
Activity is vectorless. Power reports are
optimization estimates for standard cells and exclude fixed memory power.
Physical routing, congestion and final contest metrics require the
official evaluation flow.

