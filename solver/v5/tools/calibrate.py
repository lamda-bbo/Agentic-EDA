#!/usr/bin/env python3
"""Compare reported signoff endpoints with the matching local ENDPOINT_TSV.

Slack is in ns. A positive delta means local timing was pessimistic.
A matched capture pin may have a different worst launch or transition.
Use the diagnostic and local files from exactly the same physical pair.
"""
import argparse
import csv
import json
from collections import defaultdict
from statistics import median


def name(s):
    return s.replace(r'\[', '[').replace(r'\]', ']')


def compare(diag, paths, detail):
    target = {}
    for mode in ('setup', 'hold'):
        for group in ('all', 'reg2reg'):
            for path in diag.get(f'top_{mode}_{group}_paths', []):
                key = mode, name(path['endpoint'])
                if key not in target or target[key]['slack_ns'] > path['slack_ns']:
                    target[key] = path
    if not target:
        raise ValueError('No diagnostic paths found')
    matched = set()
    groups = defaultdict(list)
    for local in csv.DictReader(paths, delimiter='\t'):
        pin = local['pin']
        mode = local['check']
        key = mode, name(local['capture'] + ('' if pin == '@' else '/' + pin))
        if key not in target:
            continue
        if key in matched:
            raise ValueError(f'Ambiguous endpoint {key}')
        matched.add(key)
        signoff = target[key]
        launch = name(local['launch'])
        begin = name(signoff['beginpoint'])
        same = begin == launch or begin.rpartition('/')[0] == launch
        a, b = float(local['slack_ns']), float(signoff['slack_ns'])
        groups[mode, local['group']].append((b-a, same))
        if detail:
            print(mode, local['group'], f'local={a:+.4f} signoff={b:+.4f}',
                  'shared launch' if same else 'different launch', key[1])
    print(f'Matched {len(matched)} of {len(target)} distinct signoff checks')
    print('check local_group matched shared_launch min_delta median_delta max_delta')
    for (mode, group), rows in sorted(groups.items()):
        delta, same = zip(*rows)
        print(mode, group, len(rows), sum(same),
              f'{min(delta):+.4f} {median(delta):+.4f} {max(delta):+.4f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('diagnostics')
    parser.add_argument('endpoints')
    parser.add_argument('--detail', action='store_true')
    args = parser.parse_args()
    with open(args.diagnostics) as f, open(args.endpoints) as paths:
        compare(json.load(f), paths, args.detail)
