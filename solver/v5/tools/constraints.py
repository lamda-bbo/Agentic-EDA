#!/usr/bin/env python3
"""Inspect the SDC values passed to this solver on a DEF interface.

This checks the single-clock subset understood by design.py. It does
not evaluate Tcl or verify equivalence of general SDC programs.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from design import Design, timing_constraints


def inspect(ports, text):
    early = {}
    period, sources, delays = timing_constraints(text, ports, early)
    bounds = {k: (early.get(k, v), v) for k, v in delays.items()}
    clocks = set(sources)
    unknown = (clocks | set(delays)) - ports.keys()
    uncovered = ports.keys() - clocks - delays.keys()
    print(f'Period {period:g} ns, clock ports {sorted(clocks)}')
    for direction in ('INPUT', 'OUTPUT'):
        names = {name for name, pin in ports.items() if pin.direction == direction} - clocks
        seen = names & delays.keys()
        span = ''
        if seen:
            for i, label in enumerate(('min', 'max')):
                values = [bounds[name][i] for name in seen]
                span += f', {label} {min(values):g} to {max(values):g} ns'
        print(f'{direction} explicit delays {len(seen)}/{len(names)}{span}')
    for tag, names in [('Unspecified delay', uncovered), ('Unknown port', unknown)]:
        if names:
            print(tag, len(names), 'examples', *sorted(names)[:5])
    complete = len(clocks) == 1 and not (uncovered or unknown)
    return (period, clocks, bounds), complete


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('--compare', type=Path, help='read a second SDC on the same interface')
    parser.add_argument('--strict', action='store_true',
                        help='require one clock port and explicit delay coverage of every other port')
    args = parser.parse_args()
    db = Design(args.data)
    base, complete = inspect(db.ports, db.sdc)
    if args.compare:
        print('Comparing', args.compare)
        other, covered = inspect(db.ports, args.compare.read_text())
        complete = complete and covered
        keys = base[2].keys() | other[2].keys()
        changed = sorted(k for k in keys if base[2].get(k) != other[2].get(k))
        print('Delay differences', len(changed))
        for k in changed[:5]:
            print(k, base[2].get(k), '->', other[2].get(k))
        if base[:2] != other[:2]:
            print('Clock or period changed')
        if base != other:
            return 1
    return int(args.strict and not complete)


if __name__ == '__main__':
    sys.exit(main())
