#!/usr/bin/env python3
"""Compare two ENDPOINT_TSV reports from tools/time.cpp on one design.

Match each setup or hold check by capture instance and pin. The controlling
launch, edge and endpoint group may change across placements. The input
reports contain only the worst path per check. All slack values are in ns.
"""
import argparse
import csv
from collections import defaultdict
from pathlib import Path


def load(path):
    table = {}
    with path.open() as f:
        for row in csv.DictReader(f, delimiter='\t'):
            key = row['check'], row['capture'], row['pin']
            if key in table:
                raise ValueError(f'Duplicate endpoint in {path} {key}')
            row['slack_ns'] = float(row['slack_ns'])
            table[key] = row
    if not table:
        raise ValueError(f'Empty report {path}')
    return table


def compare(before, after, count):
    shared = before.keys() & after.keys()
    print(f'Matched {len(shared)} checks, removed {len(before)-len(shared)}, '
          f'added {len(after)-len(shared)}')
    if not shared:
        raise ValueError('No common endpoints')
    groups = defaultdict(list)
    checks = defaultdict(list)
    for key in shared:
        a, b = before[key], after[key]
        diff = b['slack_ns'] - a['slack_ns']
        changed = (a['launch'], a['edge']) != (b['launch'], b['edge'])
        item = (diff, key, a['slack_ns'], b['slack_ns'], changed)
        groups[key[0], b['group']].append(item)
        checks[key[0]].append(item)
    print('check destination_group matched changed_slack launch_or_edge_swaps '
          'min_before min_after min_delta max_delta min_after_changed')
    for (mode, group), rows in sorted(groups.items()):
        moved = [t[3] for t in rows if t[0]]
        floor = f'{min(moved):.6f}' if moved else '-'
        print(mode, group, len(rows), len(moved), sum(t[4] for t in rows),
              f'{min(t[2] for t in rows):.6f} {min(t[3] for t in rows):.6f}',
              f'{min(rows)[0]:+.6f} {max(rows)[0]:+.6f}', floor)
    if count:
        print('Largest losses per check type, ns')
        for mode, rows in sorted(checks.items()):
            for delta, key, old, new, _ in sorted(rows)[:count]:
                if delta >= 0:
                    break
                _, inst, pin = key
                def source(r):
                    return r['launch'] + '/' + r['edge']
                print(mode, inst, pin, f'{old:.6f} -> {new:.6f} ({delta:+.6f})',
                      source(before[key]), '->', source(after[key]))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before', type=Path)
    parser.add_argument('after', type=Path)
    parser.add_argument('--worst', type=int, default=5, help='loss examples per check type')
    args = parser.parse_args()
    compare(load(args.before), load(args.after), max(0, args.worst))
