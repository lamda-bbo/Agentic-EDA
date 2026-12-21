#!/usr/bin/env python3
"""Compare physical candidates from placement logs or the entrypoint's stderr.

Tree lengths are rectilinear spanning trees in microns. Peak and p99
are from the coarse guide estimator. All timing is pre-route.
"""
import csv
import re
import sys
from pathlib import Path


def reports(path):
    text = path.read_text(errors='replace')
    chunks = re.split(r'^Placing layout\.(\d+)$', text, flags=re.M)
    if len(chunks) == 1:
        yield path.name, text
        return
    for tag, log in zip(chunks[1::2], chunks[2::2]):
        yield path.name+'.'+tag, log.split('Screening layout.')[0]


def summary(name, text):
    def last(pattern, count=1):
        m = re.findall(pattern, text, re.M)
        if not m:
            return [''] * count
        return [m[-1]] if count == 1 else list(m[-1])

    times = last(r'^STA clock .*? setup (\S+) tns \S+ failing \d+ hold (\S+)', 2)
    gp = last(r'^GP \d+ .*? MST=(\d+)')
    final = last(r'^refined .*? MST=(\d+) .*?mem (\d+)\) area=(\S+)', 3)
    guide = last(r'^Guide \d+ edges demand (\S+) p99 (\S+)', 2)
    pads = last(r'^Total min delay (\d+)')
    loads = last(r'^Final activity load (\S+)') + last(r'^Clock load (\S+)')
    return [name] + gp + final + pads + guide + times + loads


if __name__ == '__main__':
    writer = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
    writer.writerow('file gp_um tree_um mem_um area_um2 pads peak p99 setup_ns hold_ns signal_ff clock_ff'.split())
    for arg in sys.argv[1:]:
        for trial in reports(Path(arg)):
            writer.writerow(summary(*trial))
