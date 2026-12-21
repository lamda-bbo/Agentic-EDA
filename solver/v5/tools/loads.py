#!/usr/bin/env python3
"""Rank driver overloads by the worst ratio to the Liberty output pin limits.

Use with time.cpp's per-net timing TSV and the matching placement job.
The timer uses lumped capacitance and scalar driver slew. It cannot
model effective pin capacitance or transition at each coupled receiver.
"""
import argparse
import csv
from pathlib import Path
import sys


def scan(layout, limits, timing):
    pins = {}
    for line in limits:
        master, pin, cap, slew = line.split()
        pins[master, pin] = float(cap), float(slew)
    cells, drivers = {}, {}
    for line in layout:
        fields = line.split()
        if not fields:
            continue
        if fields[0] == 'C':
            cells[fields[1]] = fields[2]
        elif fields[0] == 'N' and len(fields) >= 7:
            driver = cells.get(fields[3]), fields[4]
            if driver in pins:
                drivers[fields[1]] = driver
    total = caps = slews = 0
    overloaded = []
    for row in csv.DictReader(timing, delimiter='\t'):
        name = row['net']
        if name not in drivers:
            continue
        total += 1
        master, pin = drivers[name]
        cap, slew = pins[master, pin]
        c = float(row['cap_ff']) / cap if cap > 0 else 0
        s = float(row['slew']) / slew if slew > 0 else 0
        caps += c > 1
        slews += s > 1
        if max(c, s) > 1:
            overloaded.append((max(c, s), name, master, pin, c, s, row['setup'], row['hold']))
    print(f'Local electrical check on {total} drivers, {caps} over cap, {slews} over slew, '
          f'{len(overloaded)} over either', file=sys.stderr)
    return sorted(overloaded, reverse=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('job', type=Path)
    parser.add_argument('timing', type=Path)
    args = parser.parse_args()
    with (args.job / 'best.layout').open() as layout, (args.job / 'limits').open() as limits, \
            args.timing.open() as timing:
        ranking = scan(layout, limits, timing)
    out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
    out.writerow(['max_ratio', 'net', 'master', 'pin', 'cap_ratio', 'slew_ratio', 'setup_ns', 'hold_ns'])
    for high, name, master, pin, c, s, setup, hold in ranking:
        out.writerow([round(high, 5), name, master, pin, round(c, 5), round(s, 5), setup, hold])


if __name__ == '__main__':
    main()
