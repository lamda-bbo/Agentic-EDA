#!/usr/bin/env python3
"""Audit NG45 DEF row cuts, legal orientations, macro clearances and taps.

Usage: python3 tools/placement.py DATA OUT/final.def
Checks the geometry used by this solver. Assumes rectangular single-height
rows. Pin shapes, routing and logical equivalence are checked separately.
"""
from collections import defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'src'))
from design import Design


def validate(db, rows, inst):
    cfg = db.cfg
    x0, y0, x1, y1 = cfg.core_dbu
    sx, sy, halo = cfg.site_width_dbu, cfg.row_height_dbu, cfg.macro_halo_dbu
    tap = db.tech.tap
    setting = (db.root/'tapcell.tcl').read_text()
    distance = re.search(r'-distance\s+\{?([0-9.]+)', setting)
    maximum = round(float(distance[1])*db.u) if distance else None
    by_row, cells = defaultdict(list), defaultdict(list)
    area = 0
    blocks = {}
    for name, (m, x, y, orient) in inst.items():
        c = db.cells[m]
        assert orient in ('N','FS','FN','S'), (name, orient)
        assert x0 <= x and y0 <= y and x+c.w <= x1 and y+c.h <= y1, ('bounds', name)
        if m != tap:
            area += c.w*c.h
        if c.block:
            assert db.inst.get(name) == m, ('macro changed', name)
            blocks[name] = (x, y, x+c.w, y+c.h)
            continue
        b, rem = divmod(y-y0, sy)
        assert rem == 0 and (x-x0)%sx == 0 and c.w%sx == 0 and c.h == sy, ('site', name)
        assert (db.rows[b][3] == 'FS') == (orient in ('FS','S')), ('row polarity', name)
        cells[b].append((x, x+c.w, name, m == tap))
    assert set(blocks) == {i for i,m in db.inst.items() if db.cells[m].block}, 'macro set changed'
    for i, (l, b, r, t) in blocks.items():
        for j, (a, u, c, v) in blocks.items():
            if i < j:
                assert max(a-r, l-c, u-t, b-v) >= halo, ('macro gap', i, j)
    for lo, hi, b in rows:
        l, r, y = x0+lo*sx, x0+hi*sx, y0+b*sy
        assert x0 <= l < r <= x1 and y0 <= y <= y1-sy, ('row extent', b, l, r)
        by_row[b].append((l, r))
        for i, (a, u, c, v) in blocks.items():
            assert max(a-r, l-c, u-y-sy, y-v) >= halo, ('halo', b, l, r, i)
    peak = ntap = 0
    for b in sorted(set(by_row) | set(cells)):
        items = sorted(cells[b])
        k, prev = 0, x0
        for l, r in sorted(by_row[b]):
            assert prev <= l, ('overlapping rows', b, l)
            taps = []
            end = l
            while k < len(items) and items[k][0] < r:
                a, h, name, physical = items[k]
                assert end <= a and h <= r, ('overlap or outside row', b, name)
                end = h
                if physical:
                    taps.append(a)
                k += 1
            assert taps and taps[0] == l and taps[-1]+sx == r, ('endcaps', b, l, r)
            ntap += len(taps)
            peak = max(peak, max((q-p for p,q in zip(taps, taps[1:])), default=0))
            prev = r
        assert k == len(items), ('missing row', b, items[k][2])
    assert maximum is None or peak <= maximum, ('tap spacing', peak, maximum)
    return (f'{len(blocks)} macros, {len(rows)} subrows, {ntap} taps, '
            f'max tap pitch {peak/db.u:.3f} um, area {area/db.u**2:.3f} um^2')


def audit(db, path):
    text = path.read_text()
    cfg = db.cfg
    x0, y0, _, _ = cfg.core_dbu
    rows, inst = [], {}
    for m in re.finditer(r'^ROW \S+ (\S+) (\d+) (\d+) (\w+) DO (\d+) BY 1 STEP (\d+) 0', text, re.M):
        site, x, y, o, n, step = m.groups()
        b, dy = divmod(int(y)-y0, cfg.row_height_dbu)
        a, dx = divmod(int(x)-x0, cfg.site_width_dbu)
        assert dx == dy == 0 and int(step) == cfg.site_width_dbu, m[0]
        assert (site, o) == (db.rows[b][0], db.rows[b][3]), m[0]
        rows.append((a, a+int(n), b))
    part = text.split('COMPONENTS ', 1)[1].split('END COMPONENTS')[0]
    count = int(part.split(';', 1)[0])
    for i,m,x,y,o in re.findall(r'- (\S+) (\S+) \+ (?:PLACED|FIXED) \( (\d+) (\d+) \) (\w+)', part):
        assert i not in inst, ('duplicate instance', i)
        inst[i] = (m, int(x), int(y), o)
    assert len(inst) == count, ('missing placement', count, len(inst))
    return validate(db, rows, inst)


if __name__ == '__main__':
    print(audit(Design(sys.argv[1]), Path(sys.argv[2])))
