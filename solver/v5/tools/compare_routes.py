#!/usr/bin/env python3
"""Compare complete signal NETS records from two emitted DEF files.

A changed terminal list or even a different segment order counts as a
change. The comparison does not depend on the order of the nets.
"""
import argparse
import hashlib
from pathlib import Path


def records(path):
    digests = {}
    with path.open('rb') as src:
        for line in src:
            if line.startswith(b'NETS '):
                expected = int(line.split()[1])
                break
        else:
            raise ValueError(f'No NETS section in {path}')
        digest = None
        for line in src:
            if line.startswith(b'END NETS'):
                if digest is None and len(digests) == expected:
                    return digests
                break
            if digest is None:
                if not line.startswith(b' - '):
                    raise ValueError(f'Unexpected net header in {path}')
                name = line.split(None, 2)[1]
                if name in digests:
                    raise ValueError(f'Duplicate net {name!r} in {path}')
                digest = hashlib.sha256()
            digest.update(line)
            if line.rstrip().endswith(b';'):
                digests[name] = digest.digest()
                digest = None
    raise ValueError(f'Incomplete NETS section in {path}')


def compare(before, after, examples):
    old, new = records(before), records(after)
    common = new.keys() & old.keys()
    changed = {n for n in common if old[n] != new[n]}
    print('Unchanged records', len(common)-len(changed))
    for label, names in [('Changed', changed), ('Removed', old.keys()-new.keys()),
                         ('Added', new.keys()-old.keys())]:
        print(label, len(names))
        for name in sorted(names)[:examples]:
            print(' ', name.decode())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before', type=Path)
    parser.add_argument('after', type=Path)
    parser.add_argument('--examples', type=int, default=0)
    args = parser.parse_args()
    compare(args.before, args.after, args.examples)
