#!/usr/bin/env python3
"""Tabulate local solver logs and optionally referee results for regression runs.

Pass one or more stderr logs or feedback JSON files. A local length is the
router's track sum before merging overlapping stubs. Zero residual conflicts
does not constitute a geometry check. Use check.py and the signoff service.
"""
import csv
import json
import re
import sys
from pathlib import Path


def read(path):
    text = path.read_text()
    if text.lstrip().startswith(('{', '[')):
        r = json.loads(text)
        if not isinstance(r, dict) or 'external_signoff' not in r:
            raise ValueError('Expected a feedback JSON object with external_signoff (use SignoffResult.to_solver_feedback())')
        m = r.get('external_signoff') or {}
        return [path, r.get('stage'), m.get('setup_ns'), m.get('hold_ns'),
                m.get('area_um2'), m.get('signoff_wirelength_um'), m.get('power_mw'),
                None, None, r.get('qualified'), m.get('drc')]

    # Multiple trials can be logged. Use the selected layout and route
    # even if later trials printed their own timing and demand estimates.
    chosen = re.findall(r'^Selected (layout\.\d+) (\d+)$', text, re.M)
    if chosen:
        layout, trial = chosen[-1]
        parts = re.split(r'^(Placing layout\.\d+|Routing trial \d+)$', text, flags=re.M)
        logs = dict(zip(parts[1::2], parts[2::2]))
        text = logs['Placing '+layout] + logs['Routing trial '+trial]

    def last(pattern):
        v = re.findall(pattern, text)
        return v[-1] if v else None

    return [path, 'local', last(r'STA clock .*? setup (\S+)'),
            last(r'STA clock .*? hold (\S+)'), last(r'refined .*? area=(\S+)'),
            last(r'(?:Iteration|Polish|Protect|Elevated|Tree RC|Retained iteration) .*? wl=(\d+)'), None, last(r'(?:Iteration|Retained iteration) .*? conflicts=(\d+)'),
            last(r'Routing demand .*?p99 (\S+)'), None, None]


if __name__ == '__main__':
    out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
    out.writerow('file stage setup_ns hold_ns area_um2 signal_um power_mw conflicts demand_p99 qualified drc'.split())
    for arg in sys.argv[1:]:
        out.writerow(read(Path(arg)))
