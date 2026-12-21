"""Retain only numeric settings used by the compiled router."""
import json
import os
from pathlib import Path
import re


def names():
    root = Path(__file__).resolve().parent
    stack, seen, keys = ['router.cpp'], set(), set()
    while stack:
        file = stack.pop()
        if file in seen:
            continue
        seen.add(file)
        s = (root/file).read_text()
        stack.extend(re.findall(r'#include "([a-z_]+\.hpp)"', s))
        keys.update(re.findall(r'setting\("([A-Z][A-Z_0-9]*)"', s))
    return keys - {'SAVE_ROUTES', 'ROUTE_SECONDS'}


def record(env):
    settings = {k: env[k] for k in names() if k in env}
    Path('route_flags.json').write_text(json.dumps(settings, indent=2, sort_keys=True)+'\n')


def replay(job):
    # Use only the last trial's settings, apart from worker controls.
    flags = json.loads((job/'route_flags.json').read_text())
    keys = names()
    env = {k:v for k,v in os.environ.items() if k not in keys}
    for key in keys & flags.keys():
        value = flags[key]
        float(value)
        env[key] = value
    for key in ('ROUTE_JOBS', 'ROUTE_BATCH', 'SHARED_SEARCH', 'SCRATCH_MB'):
        if key in os.environ:
            env[key] = os.environ[key]
    os.execve(job/'router', [job/'router', job/'terms'], env)


if __name__ == '__main__':
    import sys
    replay(Path(sys.argv[1]))
