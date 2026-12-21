#!/usr/bin/env python3
"""Compare nominal and extracted net loads and delays on one layout.

Use the outputs of tools/time.cpp with and without the routed RC table.
The RC table also supplies the number of sinks and range of Elmore delays.
Slack reported at a net includes downstream logic and clock effects.
"""
import argparse
import csv
import statistics
from collections import defaultdict
from pathlib import Path


def load(path):
    result = {}
    with path.open() as stream:
        for row in csv.DictReader(stream, delimiter='\t'):
            name = row.pop('net')
            if name in result:
                raise ValueError(f'Duplicate net {name} in {path}')
            result[name] = {k: float(v) for k, v in row.items()}
    return result


def report(nominal, routed, rc, count):
    if nominal.keys() != routed.keys():
        raise ValueError('Timing reports have different net sets')
    groups = defaultdict(list)
    losses = defaultdict(list)
    seen = set()
    with rc.open() as stream:
        next(stream)
        for line in stream:
            name, length, cap, delay, *pins = line.split()
            a, b = nominal[name], routed[name]
            if name in seen or not pins:
                raise ValueError(f'Duplicate or missing branch on {name}')
            seen.add(name)
            if abs(b['length_um']-float(length)) > max(.001, 1e-5*float(length)) or (
                    abs(b['cap_ff']-float(cap)) > max(.001, 1e-5*float(cap))):
                raise ValueError(f'Extracted RC and timing differ on {name}')
            if a['cap_ff'] <= 0 or min(b['setup'], b['hold']) > 1e4:
                continue
            group = ('single' if len(pins) == 1 else 'global' if a['length_um'] > 700
                     else 'loaded' if a['cap_ff'] > 90 else 'other')
            span = (float(delay)-min(map(float, pins)))*1000
            ratio = b['cap_ff']/a['cap_ff']
            groups[group].append((ratio, span))
            for mode in ('setup', 'hold'):
                if max(a[mode], b[mode]) > 1e4:
                    continue
                losses[mode].append((b[mode], name, a[mode], len(pins), span, ratio))
    if not groups:
        raise ValueError('No timed branches')
    print('class nets median_C_ratio p95_branch_spread_ps max_branch_spread_ps')
    for name, rows in sorted(groups.items()):
        spans = sorted(x[1] for x in rows)
        print(name, len(rows), f'{statistics.median(x[0] for x in rows):.3f}',
              f'{spans[int(.95*len(rows))]:.2f} {spans[-1]:.2f}')
    print('check routed_ns nominal_ns difference_ps fanout spread_ps C_ratio net')
    for mode, rows in sorted(losses.items()):
        # Within the worst slack decile, rank by deterioration.
        worst = sorted(rows)[:max(count, (len(rows)+9)//10)]
        for b, name, a, n, span, ratio in sorted(worst, key=lambda x: x[0]-x[2])[:count]:
            print(mode, f'{b:.4f} {a:.4f} {(b-a)*1000:.1f}', n, f'{span:.1f} {ratio:.3f}', name)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('nominal', 'routed', 'rc'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--worst', type=int, default=6)
    args = parser.parse_args()
    report(load(args.nominal), load(args.routed), args.rc, max(0, args.worst))
