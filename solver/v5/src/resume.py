"""Optional post-route ECO restart from a trusted KEEP_JOB directory.

The normal flow has no checkpoint dependency. Recreate all logical inputs,
terminals and physical obstacles. Rebuild the unedited DEF from the router's
private geometry before re-extraction and late optimization.
"""
import filecmp
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from emit import emit
from logic_check import check
from post import improve
from route_flags import record


def require_same(job, name):
    if not filecmp.cmp(job/name, name, shallow=False):
        raise ValueError(f'Checkpoint differs in {name}. Run a full solve.')


def resume(db, job, profiles, variants, remaining):
    for name in ('logic', 'timing', 'truth', 'controls', 'limits', 'multi', 'profile'):
        require_same(job, name)
    # Find the selected physical variant by its original pre-edit placement.
    layout = job/'layout'
    tag = next((i for i in range(len(profiles)) if (job/f'layout.{i}').is_file()
                and filecmp.cmp(layout, job/f'layout.{i}', shallow=False)), None)
    if tag is None:
        raise ValueError('Missing selected placement in retained job')
    options = {**profiles[tag], **variants[tag]}
    env = {**os.environ, **{k: str(v) for k, v in options.items()}}
    if float(env.get('POST_HOLD', '0')) <= 0:
        raise ValueError('Restart requires post-route editing')
    record(env)

    def flags(folder):
        raw = json.loads((folder/'route_flags.json').read_text())
        return {k:float(v) for k,v in raw.items() if not k.startswith('POST_')}

    if flags(job) != flags(Path('.')):
        raise ValueError('Routing parameters changed. Run a full solve.')
    shutil.copyfile(layout, f'layout.{tag}')
    shutil.copyfile(layout, 'layout')
    if not check(db, 'layout', truth_path=Path('truth')):
        raise ValueError('Checkpoint logic check failed')
    emit(db, Path('.'), bool(int(env.get('FLEX_PIN', '0'))))
    for name in ('terms', 'route.db', 'prefix'):
        require_same(job, name)
    shutil.copyfile(job/'routing.bin', 'routing.bin')
    with open('route.db', 'rb') as src, open('routes', 'wb') as dst:
        subprocess.run(['./router', 'terms', '--restore'], stdin=src, stdout=dst,
                       env=env, check=True, timeout=max(1, remaining()-30))
    with open('candidate.def', 'wb') as dst:
        for name in ('prefix', 'routes'):
            with open(name, 'rb') as src:
                shutil.copyfileobj(src, dst)
    shutil.copyfile('netlist.v', 'candidate.v')
    shutil.copyfile('layout', 'best.layout')
    improve(db, env, remaining)
    print(f'Selected layout.{tag} from validated routing checkpoint', file=sys.stderr)
