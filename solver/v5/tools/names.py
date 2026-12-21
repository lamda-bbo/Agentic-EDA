#!/usr/bin/env python3
"""Check escaped scalar connections in a generated structural Verilog file.

The exporter writes all wire declarations before the first named-pin
instance. An internal bracket escape from DEF changes a Verilog identifier
even when both names look alike. Catch implicit new nets in this subset.
"""
from pathlib import Path
import re
import sys


def check(path):
    text = path.read_text()
    instances = re.compile(r'^\s*\w+\s+(\S+)\s*\(\s*\.',re.M)
    first = instances.search(text)
    if not first:
        raise ValueError('No named-port instances')
    header, body = text[:first.start()], text[first.start():]
    declared = set(re.findall(r'\\\S+',header))
    used = set(re.findall(r'\\\S+',body))
    used.difference_update(instances.findall(body))
    missing = sorted(used - declared)
    print(f'Escaped connections {len(used)} undeclared {len(missing)}')
    if missing:
        raise ValueError(f'Undeclared escaped identifiers include {missing[:3]}')


if __name__ == '__main__':
    check(Path(sys.argv[1]))
