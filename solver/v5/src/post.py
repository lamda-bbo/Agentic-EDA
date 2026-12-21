"""Local hold padding after routing. Work in a separate candidate directory."""
import csv
import math
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from pathlib import Path
from recover import trims
from design import Design
from emit import emit, match_access, accesses
from liberty import read_models
from logic_check import check

TOOLS = Path(__file__).resolve().parents[1] / 'tools'


def path_reserve(env):
    # TRIM_HOLD also controls pre-route sizing in legacy profiles.
    # Only multi-stage removal needs the additional path budget.
    if not env or int(env.get('TRIM_DEPTH', 1)) <= 1:
        return 0.
    return float(env.get('TRIM_HOLD', 0))


def extract(root, layout, design, tag, run, memory=0., extra=0., env=None):
    # Match each terminal to its own delay, including propagated clocks.
    with open(tag+'.rc', 'w') as out:
        fast = Path('rcmodel').is_file() and Path('extractor').is_file()
        if fast:
            try:
                run(['./extractor', 'rcmodel', design], stdout=out)
            except subprocess.CalledProcessError:
                # Retry independently on an unexpected DEF record.
                fast = False
                out.seek(0)
                out.truncate()
        if not fast:
            run([sys.executable, TOOLS/'rc.py', root, design], stdout=out,
                env=dict(os.environ, RC_CEILING='.18'))
    options = dict(os.environ, PATHS='0', ENDPOINT_TSV=tag+'.tsv')
    if path_reserve(env) > 0:
        options['PAD_PATHS'] = 'pad_paths'
    if max(memory, extra) > 0:
        if env and 'POST_DEPTH' in env:
            options.update(BRANCH_DEPTH=env['POST_DEPTH'],
                           BRANCH_GUARD=env.get('POST_BRANCH', '.40'))
        options.update(BRANCH_TSV='branches.tsv', POST_MEMORY=str(memory), POST_EXTRA=str(extra))
    with open(tag+'.time', 'w') as out:
        run(['./screen', layout, tag+'.rc'], stdout=out,
            env=options)


def endpoints(path):
    with open(path) as stream:
        for r in csv.DictReader(stream, delimiter='\t'):
            yield (r['check'], r['capture'], r['pin']), (float(r['slack_ns']), r['group'])


def targets(path, limit, reserve=.20):
    table = dict(endpoints(path))
    result = []
    for (mode, i, pin), (slack, group) in table.items():
        if mode != 'hold' or group != 'sequential-sequential' or slack >= limit:
            continue
        setup = table.get(('setup', i, pin))
        if setup and setup[0] > reserve:
            result.append((slack, i, pin))
    return sorted(result)[:48]


def buffers(db, models):
    """Order non-inverting drivers with legal pin access by width."""
    choices = []
    for name, c in db.cells.items():
        pins = [p for p in c.pins if c.pins[p].use not in ("POWER", "GROUND")]
        if c.block or c.h != db.cfg.row_height_dbu or len(pins) != 2:
            continue
        model = models.get(name, {})
        a = model.get('func')
        if model.get('seq') or a not in pins or c.pins[a].direction != 'INPUT':
            continue
        z = next(p for p in pins if p != a)
        if c.pins[z].direction != 'OUTPUT':
            continue
        try:
            access = match_access(db, c)
        except AssertionError:
            continue
        choices.append((c.w, -model[z].get('limit', 0.), name, a, z, access))
    return sorted(choices)


def proposals(db, requested, path, choice, chains, overloads, split, shared, reach):
    """Build the site map from legal subrows, subtracting taps and occupied cells.

    Visit private delay branches in slack order, then overloaded fanouts.
    Each proposed split requires free sites and a legal reconnection.
    """
    if not choice or not (requested or overloads):
        Path("sites").write_text("0\n")
        return {}
    step, height = db.cfg.site_width_dbu, db.cfg.row_height_dbu
    x0, y0, x1, _ = db.cfg.core_dbu
    width = (x1-x0)//step
    free = [bytearray(width) for _ in db.rows]
    names = set(db.ports)
    wanted = {(i, p) for _, i, p in requested}
    locations, sinks, branches = {}, {}, {}
    index = 0
    with open(path) as stream:
        for line in stream:
            if line.startswith('R '):
                l, h, b = map(int, line.split()[1:])
                free[b][l:h] = b'\1'*(h-l)
            elif line.startswith('T '):
                j, b = map(int, line.split()[1:])
                n = db.cells[db.tech.tap].w//step
                free[b][j:j+n] = bytes(n)
            elif line.startswith('C '):
                _, name, m, x, y, o = line.split()
                names.add(name)
                c = db.cells[m]
                if not c.block:
                    j, b = (int(x)-x0)//step, (int(y)-y0)//height
                    size = c.w//step
                    free[b][j:j+size] = bytes(size)
                    locations[name] = (j+size//2, b)
            elif line.startswith('N '):
                row = line.split()
                names.add(row[1])
                if len(row) == 7 and row[2] == '0' and row[3] != 'PIN' and tuple(row[5:]) in wanted:
                    sinks[tuple(row[5:])] = index, row[1], row[3], row[4]
                fanout_ok = 9 <= len(row) <= 29 if row[1] in shared else 7 <= len(row) <= 165
                if (row[1] in overloads and row[2]=='0' and row[3] in locations
                        and 'PIN' not in row[5::2] and fanout_ok):
                    branches[row[1]] = index, row[3], row[4], tuple(row[5:])
                index += 1

    def nearby(i, driver, limit, radius=8):
        w, _, _, a, z, access = driver
        j, b = locations[i]
        options = []
        rows = 5 if radius == 8 else math.ceil(radius*db.u/height)
        cols = 36 if radius == 8 else math.ceil(radius*db.u/step)
        for r in range(max(0, b-rows), min(len(free), b+rows+1)):
            for col in range(max(0, j-cols), min(width-w//step+1, j+cols+1)):
                dist = abs((col-j)*step+w//2) + abs((r-b)*height)
                if dist > radius*db.u or not all(free[r][col:col+w//step]):
                    continue
                x, y = x0+col*step, y0+r*height
                for flip in (0, 1):
                    points = []
                    for p in (a, z):
                        dx, dy = access[p]
                        points.extend([x+(w-dx if flip else dx),
                                       y+(height-dy if db.rows[r][3]=='FS' else dy)])
                    options.append((dist, x, y, flip, points))
        return sorted(options)[:limit]

    def alternatives(sites, driver):
        # Try the default contacts first. If they cannot be reached on
        # the occupied grid, offer more legal contacts on the same pins.
        w, _, cell, a, z, access = driver
        possible = accesses(db, db.cells[cell])
        choices = []
        for first in possible[a]:
            for second in possible[z]:
                if first == access[a] and second == access[z]:
                    continue
                if first[0] == second[0] and abs(first[1]-second[1]) < 2*db.grid[3,'Y'][1]:
                    continue
                choices.append((first,second))
        if not choices:
            return sites
        extra = []
        for dist,x,y,flip,_ in sites:
            mirror = db.rows[(y-y0)//height][3]=='FS'
            for pair in choices:
                points = []
                for dx,dy in pair:
                    points.extend([x+(w-dx if flip else dx), y+(height-dy if mirror else dy)])
                extra.append((dist,x,y,flip,points))
                if len(extra) >= 3000:
                    return sites+extra
        return sites+extra

    _, _, master, a, z, _ = choice
    result = {}
    for slack, i, pin in requested:
        if (i, pin) not in sinks or i not in locations:
            continue
        k, name, src, port = sinks[i, pin]
        options = nearby(i, choice, 96)
        if not options:
            continue
        # Split the source side repeatedly for large hold deficits.
        # Each additional site feeds the preceding buffer. If routing
        # stops early any accepted prefix is a valid electrical chain.
        chain = []
        sites = options
        for stage in range((chains or {}).get((i, pin), 1)):
            suffix = str(k) if not stage else f'{k}_{stage}'
            pad, wire = 'eco_pad_'+suffix, 'eco_net_'+suffix
            if pad in names or wire in names:
                break
            chain.append((name, wire, pad, master, sites, (src, port, pad, a), (pad, z, i, pin)))
            i, pin = pad, a
        if chain:
            result[k] = chain
            print(f'Hold candidate {name} {slack:.5f} ns, {len(sites)} sites, depth {len(chain)}', file=sys.stderr)
    common_count = 0
    for name, (driver, compact) in overloads.items():
        if name not in branches or (name in shared and common_count >= 24):
            continue
        k, src, port, leaves = branches[name]
        pad, wire = f'eco_driver_{k}', f'eco_branch_{k}'
        if k in result or pad in names or wire in names:
            continue
        sites = alternatives(nearby(src, driver, 512, 18), driver)
        if not sites and shared:
            # Dense rows can force a long input wire. Prefer the
            # most compact adequate repeater there to lower pin load.
            driver = compact
            sites = alternatives(nearby(src, driver, 256, max(34, min(65,reach))), driver)
        if not sites:
            continue
        _, _, cell, a, z, _ = driver
        common_count += name in shared
        split.add(k)
        result[k] = [(name, wire, pad, cell, sites, (src, port, pad, a), (pad, z)+leaves)]
        # Once the first buffer owns all the sinks, any extra stages
        # split only the short, private connection at the driver.
        for stage in range(1, shared.get(name, 1)):
            tail = pad
            pad, wire = f'eco_driver_{k}_{stage}', f'eco_branch_{k}_{stage}'
            if pad in names or wire in names:
                break
            result[k].append((name, wire, pad, cell, sites,
                              (src, port, pad, a), (pad, z, tail, a)))
    with open('sites', 'w') as file:
        print(sum(map(len, result.values())), file=file)
        for k, chain in result.items():
            for name, wire, _, cell, sites, first, second in chain:
                print(k, len(sites), name, wire, int(k in split), file=file)
                for net, terms in ((name, first), (wire, second)):
                    pairs = ' '.join(f'( {u} {p} )' for u,p in zip(terms[::2], terms[1::2]))
                    print(f' - {net} {pairs} + USE SIGNAL', file=file)
                for _, x, y, _, points in sites:
                    print(x, y, db.cells[cell].w, *points, file=file)
    return result


def apply(db, updates, original, work, bypass):
    changes, cells, nets = {}, [], []
    offsets = {}
    with open('accepted') as f:
        for row in f:
            k, pos = map(int, row.split())
            name, wire, pad, master, sites, first, second = updates[k][offsets.get(k, 0)]
            offsets[k] = offsets.get(k, 0)+1
            _, x, y, flip, _ = sites[pos]
            row = (y-db.cfg.core_dbu[1])//db.cfg.row_height_dbu
            if db.rows[row][3] == 'FS':
                flip += 2
            cells.append(f'C {pad} {master} {x} {y} {flip}\n')
            changes[k] = 'N '+name+' 0 '+' '.join(first)+'\n'
            nets.append('N '+wire+' 0 '+' '.join(second)+'\n')
    print(f'Routed additions {len(cells)}/{sum(map(len, updates.values()))}', file=sys.stderr)
    # Discard stale per-sink load metadata on changed fanout trees.
    removed = set()
    deleted = {updates[k][0][0] for k in changes if len(updates[k][0][-1]) > 4}
    if bypass:
        with open('bypassed') as f:
            for line in f:
                k = int(line)
                stages, changes[k] = bypass[k]
                for other, pad, net in stages:
                    changes[other] = ''
                    removed.add(pad)
                    deleted.add(net)
        proposed = sum(len(row[0]) for row in bypass.values())
        print(f'Removed pads {len(removed)}/{proposed}', file=sys.stderr)
    if not changes:
        return False
    layout = work/'layout'
    with open(original) as f, layout.open('w') as out:
        k = 0
        for line in f:
            if line.startswith('N '):
                if not k:
                    out.writelines(cells)
                line = changes.get(k, line)
                k += 1
            elif line.startswith('C ') and line.split()[1] in removed:
                continue
            elif line[:2] in ('A ', 'Q ', 'L ') and line.split()[1] in deleted:
                continue
            out.write(line)
        out.writelines(nets)
    if not check(db, layout, truth_path=Path('truth')):
        return False
    emit(db, work)
    with (work/'candidate.def').open('wb') as dst:
        for p in ('prefix', 'routes'):
            with (work/p).open('rb') as src:
                shutil.copyfileobj(src, dst)
    return True


def guarded(before, after, pins, resized=False, reserve=None, upstream=()):
    # The rewired endpoint has a new net name. Check the instance and
    # input pin so a new worst path at the same sink cannot evade the test.
    old = dict(endpoints(before))
    new = dict(endpoints(after))
    if old.keys() != new.keys():
        return False
    setup_floor = .40 if resized else .14
    if reserve is not None:
        setup_floor = reserve
    for key, (v, _) in old.items():
        floor = setup_floor if key[0] == 'setup' else .075
        if new[key][0] < min(v-.002, floor):
            print('Rejected update at', key, v, new[key][0], file=sys.stderr)
            return False
    for i, pin in pins:
        key = 'hold', i, pin
        # Other launch paths may share the downstream memory pin.
        # Repairing an upstream path can reveal another early launch
        # at the same sink. Still require a measurable improvement.
        gain = .001 if (i, pin) in upstream or old[key][1].endswith('-memory') else .005
        if new[key][0] < old[key][0]+gain:
            print('Insufficient gain at', key, old[key][0], new[key][0], file=sys.stderr)
            return False
    return True


@lru_cache(maxsize=2)
def build_tool(name):
    # The entrypoint creates one private scratch directory per process.
    # Remember only completed builds from this invocation. A failed
    # speculative build can still retry when the tool is required.
    source, opt = {'screen': ('time.cpp', '-O2'),
                   'extractor': ('extract.cpp', '-O3')}[name]
    subprocess.run(['g++', '-std=c++17', opt, TOOLS/source, '-o', name],
                   check=True, timeout=120)


def improve(db, env, remaining):
    def run(args, **options):
        subprocess.run(args, check=True, timeout=max(1, remaining()-30), **options)

    work = Path('padding')
    work.mkdir()
    with ThreadPoolExecutor(max_workers=1) as pool:
        screen = pool.submit(build_tool, 'screen')
        if int(env.get('FAST_RC', '1')):
            from interconnect import write_model
            try:
                build_tool('extractor')
                write_model(db, 'rcmodel')
            except (subprocess.CalledProcessError, ValueError, KeyError) as error:
                Path('rcmodel').unlink(missing_ok=True)
                print('Using Python extraction', error, file=sys.stderr)
        screen.result()
    memory = float(env.get('POST_MEMORY', 0))
    extra = float(env.get('POST_EXTRA', 0))
    extract(db.root, 'best.layout', 'candidate.def', 'before', run, memory, extra, env)
    # On a fast clock use a delay budget relative to the actual worst
    # path. Even if the period is infeasible, protect the slowest cones.
    guard = None
    if 'POST_MARGIN' in env:
        worst = min(slack for (mode, _, _), (slack, _) in endpoints('before.tsv')
                    if mode == 'setup')
        guard = min(.14, max(float(env['POST_MARGIN']), worst + .32))
    reserve = .20 if guard is None else guard + .09
    requested = targets('before.tsv', float(env['POST_HOLD']), reserve)
    captures = {}
    if max(memory, extra) > 0:
        with open('branches.tsv') as f:
            for row in csv.DictReader(f, delimiter='\t'):
                i, pin = row['delay_cell'], row['delay_pin']
                captures[i, pin] = row['capture'], row['pin']
                requested.append((float(row['hold_ns']), i, pin))
                if len(captures) == 48:
                    break
        requested.sort()
    if remaining() < 100:
        return
    models = read_models(db)
    candidates = buffers(db, models)
    choice = candidates[0] if candidates else None
    chains = {}
    target = float(env.get('POST_CHAIN', 0))
    if target and captures:
        baseline = dict(endpoints('before.tsv'))
        for site, (i, p) in captures.items():
            slack, group = baseline['hold', i, p]
            if group.endswith('-memory') and slack < target:
                chains[site] = min(4, math.ceil((target-slack)/.028))
            elif group == 'sequential-sequential' and slack < -.025:
                # A second pad on the final net cannot penalize other
                # fanouts of the private upstream branch.
                chains[i,p] = 2
    overloads = {}
    quota = min(128, int(env.get('POST_LOADS', 0)))
    if quota > 0 and remaining() > 185:
        from load_patch import drive_choices
        overloads = drive_choices('best.layout', models, candidates, quota,
                                  float(env.get('POST_RESERVE', .51)),
                                  float(env.get('POST_EARLY', .21)),
                                  float(env.get('POST_DRIVE', 1.22)))
    shared = {}
    if choice and float(env.get('POST_SHARED', 0)) > 0:
        # Use the propagated setup slack at the common driver, which
        # includes its slowest fanout. Reserve delay for the full chain.
        limit = float(env['POST_SHARED'])
        floor = float(env.get('POST_FLOOR', .22))
        # A long branch to a memory can have much less hold margin
        # than local extraction predicts. Apply the existing memory
        # target to a small fanout net at its launch register as well.
        sources = set()
        if memory > limit:
            with open('before.tsv') as stream:
                for r in csv.DictReader(stream, delimiter='\t'):
                    if (r['check'] == 'hold' and r['group'] == 'sequential-memory'
                            and float(r['slack_ns']) < memory):
                        sources.add(r['launch'])
        critical = set()
        if sources:
            with open('best.layout') as layout:
                for line in layout:
                    if line.startswith('N '):
                        net = line.split(None, 4)
                        if len(net) >= 5 and net[2] == '0' and net[3] in sources:
                            critical.add(net[1])
        ratio = min(.82, float(env.get('POST_PIN_LOAD', .4)))
        span = float(env.get('POST_SPAN', 65))
        ranked = []
        with open('before.time') as stream:
            for row in csv.DictReader(stream, delimiter='\t'):
                early = float(row['hold'])
                name = row['net']
                goal = memory if name in critical else limit
                if (early >= goal or float(row['setup']) < floor or
                        float(row['cap_ff']) > -ratio*choice[1] or
                        float(row['length_um']) > span):
                    continue
                ranked.append((early - goal, name))
        for deficit, name in sorted(ranked):
            shared[name] = min(5, math.ceil((.012-deficit)/.026))
            overloads[name] = (choice, choice)

    # Reserve enough time for the original repairs even if a new
    # neighboring route changes the worst path after extraction.
    if int(env.get('POST_CLEAN', 0)) > 0 and remaining() < 330:
        env = dict(env, POST_CLEAN='0')

    def attempt(drivers, options=None):
        if options is None:
            options = env
        floor = guard
        # A loaded driver's split may shift many arrival times. Keep
        # a separate setup floor for these edits and retain at least
        # 115 ps between that floor and the worst local setup.
        if guard is not None and quota and drivers and 'POST_GUARD' in env:
            floor = min(guard, max(float(env['POST_GUARD']), worst + .115))
        return try_patch(db, options, work, run, requested, choice, chains, drivers,
                         captures, floor, shared if drivers else {})

    if attempt(overloads):
        return
    if int(env.get('POST_CLEAN', 0)) > 0:
        env = dict(env, POST_CLEAN='0')
        if remaining() > 135 and attempt(overloads):
            return
    if int(env.get('TRIM_DEPTH', 1)) > 1 and remaining() > 190:
        # Edits on separate branches can expose a different early
        # path. Retry from the same route with data padding intact.
        print('Retrying routed repair without removing delay cells', file=sys.stderr)
        if attempt(overloads, dict(env, POST_TRIM='0')):
            return
    if overloads and remaining() > 115:
        # Preserve the chance to fix short paths when one of the new
        # fanout trees fails the final extraction or timing check.
        # Keep common hold buffers if only the electrical edits fail.
        if (shared and overloads.keys() - shared.keys() and remaining() > 175
                and attempt({name: (choice, choice) for name in shared})):
            return
        if remaining() <= 100:
            return
        print('Retrying hold repairs without fanout edits', file=sys.stderr)
        attempt({})


def try_patch(db, env, work, run, requested, choice, chains, overloads, captures, guard, shared):
    split = set()
    updates = proposals(db, requested, 'best.layout', choice, chains, overloads,
                        split, shared, float(env.get('POST_REACH', 26)))
    bypass = trims('best.layout', choice and choice[2], updates,
                   float(env.get('POST_TRIM', 0)), float(env.get('TRIM_STEP', .05)),
                   float(env.get('TRIM_RESERVE', .22)), int(env.get('TRIM_DEPTH', 1)),
                   float(env.get('TRIM_SPAN', 24)), path_reserve(env),
                   float(env.get('TRIM_MEMORY', 0)))
    if not updates and not bypass:
        return
    with open('route.db', 'rb') as src, (work/'routes').open('wb') as dst:
        run(['./router', 'terms', '--patch'], stdin=src, stdout=dst, env=env)
    if not apply(db, updates, 'best.layout', work, bypass):
        return
    extract(db.root, work/'layout', work/'candidate.def', 'after', run)
    with open('accepted') as f:
        used = [int(line.split()[0]) for line in f]
        pins = [updates[k][0][-1][-2:] for k in used if k not in split]
        fixed = split.intersection(used)
    pins = [captures.get(t, t) for t in pins]
    upstream = set(captures.values()) if guard is not None else ()
    if not guarded('before.tsv', 'after.tsv', pins, bool(fixed), guard, upstream):
        print('Rejected routed edits after timing check', file=sys.stderr)
        return
    if fixed:
        from load_patch import measure
        warnings = measure(work/'layout', 'after.time')
        repaired = {name for k in fixed for stage in updates[k] for name in stage[:2]}
        if any(name in repaired for _, name, *_ in warnings):
            print('Discarding repair with residual overload at a new split', file=sys.stderr)
            return
    if split:
        print('Accepted rerouted drivers', len(fixed), 'of', len(split), file=sys.stderr)
    print('Accepted routed hold repairs', len(pins), file=sys.stderr)
    for src, dst in [('layout', 'best.layout'), ('netlist.v', 'candidate.v'),
                     ('candidate.def', 'candidate.def')]:
        os.replace(work/src, dst)
    return True
