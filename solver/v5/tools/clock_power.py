#!/usr/bin/env python3
"""Compare clock networks using the timer reports and Liberty energy tables.

Run on unconditionally toggling clock trees. The estimate uses the worst
reported input slew for both transitions. Only unconditioned single-arc
drivers have a modeled internal energy. Clock-gate activity, memories,
register internals and leakage need separate treatment.
"""
import argparse
import bisect
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from design import timing_constraints
from liberty import attr, groups, read_lut


def interval(axis, point):
    if len(axis) == 1:
        return 0, 0, 0.
    lo = min(len(axis) - 2, max(0, bisect.bisect_right(axis, point) - 1))
    frac = (point - axis[lo]) / (axis[lo + 1] - axis[lo])
    return lo, lo + 1, min(1., max(0., frac))


def energy(table, slew, load):
    rows, cols, *values = table
    i, j, a = interval(values[:rows], slew)
    m, n, b = interval(values[rows:rows+cols], load)
    lut = values[rows+cols:]
    low = (1-b)*lut[i*cols+m] + b*lut[i*cols+n]
    high = (1-b)*lut[j*cols+m] + b*lut[j*cols+n]
    return (1-a)*low + a*high


def tables(root, drivers):
    for path in (root/'lib').glob('*.lib'):
        for name, cell in groups(path.read_text(), 'cell'):
            if name not in drivers:
                continue
            power = list(groups(cell, 'internal_power'))
            if len(power) != 1 or attr(power[0][1], 'when'):
                continue
            pair = []
            for edge in ('rise_power', 'fall_power'):
                r, c, *v = read_lut(power[0][1], edge)
                if r and c:
                    pair.append((r, c, *map(float, v)))
            if len(pair) == 2:
                yield name, pair


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('layout', type=Path)
    parser.add_argument('timing', type=Path)
    parser.add_argument('switch', type=Path)
    parser.add_argument('--volts', type=float, default=1.,
                        help='effective voltage for the switching comparison (default 1 V)')
    args = parser.parse_args()
    period, _, _ = timing_constraints((args.data/'timing.sdc').read_text())
    source, feed = {}, {}
    with args.layout.open() as stream:
        for line in stream:
            if not line.startswith('N '):
                continue
            _, net, clock, *pins = line.split()
            if clock == '1':
                source[net] = pins[0]
                for name in pins[2::2]:
                    feed[name] = net
    with args.timing.open() as stream:
        next(stream)
        slew = {v[0]: float(v[4]) for v in map(str.split, stream) if v[0] in source}
    with args.switch.open() as stream:
        next(stream)
        loads = {v[0]: (v[1], float(v[4])) for v in map(str.split, stream) if v[0] in source}
    cells = dict(tables(args.data, {m for m, _ in loads.values()}))
    internal = capacitance = 0.
    counted = 0
    for net, (master, load) in loads.items():
        capacitance += load
        previous = feed.get(source[net])
        if previous in slew and master in cells:
            internal += sum(energy(t, slew[previous], load) for t in cells[master])
            counted += 1
    print(f'Clock nets with loads {len(loads)}/{len(source)}, internal tables used on {counted}')
    print(f'Clock capacitance {capacitance:.1f} fF, period {period:g} ns')
    print(f'Switching at {args.volts:g} V {capacitance*args.volts**2/period/1000:.3f} mW')
    print(f'Buffer and inverter internal power {internal/period/1000:.3f} mW')


if __name__ == '__main__':
    main()
