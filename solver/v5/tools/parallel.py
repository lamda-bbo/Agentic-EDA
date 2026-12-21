#!/usr/bin/env python3
"""Rank signal nets by close same-layer parallel runs in the emitted DEF.

Usage: python3 tools/parallel.py DATA OUT/final.def > overlaps.tsv
One track pitch of separation counts as close. The sum can exceed net length
when both sides have neighbors. Resistance and capacitance are nominal sums
from setRC.tcl, excluding vias, coupling uplift, pin loads and power wires.
"""
import csv
import json
import re
import sys
from collections import defaultdict
from pathlib import Path


def scan(root, path):
    dbu = json.loads((root / 'case.json').read_text())['dbu_per_micron']
    source = path.read_text()
    pitch = {(int(z), axis): int(p) for axis, p, z in re.findall(
        r'TRACKS ([XY]) .*?STEP (\d+) LAYER metal(\d+)', source)}
    rc = {int(z): (float(r), float(c)) for z, r, c in re.findall(
        r'set_layer_rc -layer metal(\d+) -resistance (\S+) -capacitance (\S+)',
        (root / 'setRC.tcl').read_text())}
    wire = re.compile(r'(?:ROUTED|NEW) metal(\d+) \( (\d+) (\d+) \) \( (\d+) (\d+) \)')
    tracks = defaultdict(lambda: defaultdict(list))
    length = defaultdict(int)
    resistance, capacitance = defaultdict(float), defaultdict(float)
    close, longest = defaultdict(int), defaultdict(int)
    neighbor = {}
    nets = source.split('\nNETS ', 1)[1].split('END NETS', 1)[0]
    for item in nets.split(';')[1:]:
        if not item.strip():
            continue
        name = item.split(None, 2)[1]
        for match in wire.finditer(item):
            z, x, y, a, b = map(int, match.groups())
            if x == a:
                axis, coord, lo, hi = 'X', x, min(y, b), max(y, b)
            else:
                axis, coord, lo, hi = 'Y', y, min(x, a), max(x, a)
            if hi == lo:
                continue
            tracks[z, axis][coord].append((lo, hi, name))
            length[name] += hi - lo
            r, c = rc[z]
            resistance[name] += (hi - lo) * r / dbu
            capacitance[name] += (hi - lo) * c / dbu

    for key, rows in tracks.items():
        offsets = sorted(rows)
        for row in rows.values():
            row.sort()
        for k, coord in enumerate(offsets):
            j = k + 1
            while j < len(offsets) and offsets[j] - coord <= pitch[key]:
                left, right = rows[coord], rows[offsets[j]]
                i = h = 0
                while i < len(left) and h < len(right):
                    a, b, name = left[i]
                    x, y, other = right[h]
                    run = min(b, y) - max(a, x)
                    if run > 0 and name != other:
                        for p, q in ((name, other), (other, name)):
                            close[p] += run
                            if run > longest[p]:
                                longest[p] = run
                                neighbor[p] = q
                    if b <= y:
                        i += 1
                    if b >= y:
                        h += 1
                j += 1
    yield ('net', 'length_um', 'close_um', 'max_parallel_um', 'r_kohm', 'c_ff', 'longest_neighbor')
    for name in sorted(length, key=lambda n: -close[n]):
        yield (name, length[name] / dbu, close[name] / dbu, longest[name] / dbu,
               round(resistance[name], 5), round(capacitance[name], 4), neighbor.get(name, '-'))


if __name__ == '__main__':
    csv.writer(sys.stdout, delimiter='\t', lineterminator='\n').writerows(scan(*map(Path, sys.argv[1:])))
