"""Placement selection and bounded retries inside a private job directory."""
import os
import re
import resource
from concurrent.futures import ThreadPoolExecutor
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

from design import Design
from emit import emit
from logic_check import check


class Candidate(NamedTuple):
    score: float
    layout: Path
    hot: bool
    severe: bool
    tag: int
    pad_heavy: bool


def settings(dense, large=False):
    """Read each profile with the same caller overrides, in a private shell."""
    src = Path(__file__).resolve().parent
    env = dict(os.environ, DENSE=str(int(dense)), LARGE=str(int(large)))
    command = """
        set -eu
        if [[ $LARGE == 1 ]]; then source "$1/large.sh"; fi
        if [[ $DENSE == 1 ]]; then source "$1/dense.sh"; fi
        source "$1/defaults.sh"
        env -0
    """
    result = subprocess.check_output(['bash', '-c', command, 'profile', src], env=env)
    values = (item.split(b'=', 1) for item in result.split(b'\0') if item)
    return {os.fsdecode(k): os.fsdecode(v) for k, v in values
            if k not in (b'SHLVL', b'_') and os.environb.get(k) != v}


def clock_variant(sparse, dense):
    """Retain the sparse floorplan while using topology-aware hold guards."""
    keys = (
        'DIRECT_HOLD', 'PADHOLD', 'LATE_HOLD', 'SELF', 'WIRE_HOLD', 'CROSS_HOLD',
        'SIBLING_HOLD', 'CLOCK_FINE', 'JOIN', 'REMOTE_HOLD', 'REMOTE_SPAN', 'RAM_HOLD',
    )
    return {**sparse, **{k: dense[k] for k in keys if k in dense}}


def placement(tag, options, area, timeout):
    """Place using the same input database. Score congestion before routing."""
    env = dict(os.environ, **{k: str(v) for k, v in options.items()})
    layout = Path(f'layout.{tag}')
    report = Path(f'place.{tag}.log')
    with open('logic', 'rb') as f, layout.open('wb') as out, report.open('wb') as stream:
        trial = subprocess.run(['./place'], stdin=f, stdout=out, stderr=stream,
                               env=env, timeout=timeout)
    log = report.read_text(errors='replace')
    trial.check_returncode()
    h, v, peak, p99 = map(float, re.search(
        r'Routing demand excess (\S+) H (\S+) V; worst (\S+) p99 (\S+)', log).groups())
    length = int(re.findall(r'refined .*? MST=(\d+)', log)[-1])
    # The demand map integrates squared overload in square microns.
    # Normalize by die area to compare placements across density regimes.
    overflow = (h + v) / area
    risk = 8*overflow + max(0, p99-.9) + .4*max(0, peak-1.15)
    hot = p99 > .97 or peak > 1.3 or overflow > .008
    if env.get('DENSE') == '1':
        # Coarse guides steer long routes away from modest overloads.
        hot = p99 > 1.025 or peak > 1.21 or overflow > .011
    if env.get('LARGE') == '1':
        hot = p99 > .90 or peak > 1.17 or overflow > .005
        risk = 6*overflow + .98*max(0,p99-.85) + .18*max(0,peak-1.11)
        sta = re.findall(r"endpoints [0-9]+ setup ([-.0-9]+) tns", log)
        guides = re.findall(r"Guide [0-9]+ edges demand ([.0-9]+) p99 ([.0-9]+)", log)
        if guides:
            top, high = map(float, guides[-1])
            hot = high > .82 or top > 1
            risk = (.15*max(0.,top-1.)+.88*max(0.,top-1.09)
                    +1.35*max(0.,high-.80))
            dynamic = re.search(r"Final activity load ([.0-9]+)",log)
            clock = re.search(r"Clock load ([.0-9]+)",log)
            if dynamic and clock:
                load = float(dynamic[1])+2*float(clock[1])
                length = .77*length+2*load
        if env.get('BANDS') and guides and sta:
            # Congestion peaks and delay on register feedback paths can
            # dominate the benefit of a shorter initial tree.
            slack = float(sta[-1])
            risk = (.32*max(0.,top-1.015)+.98*max(0.,top-1.07)
                    +1.52*max(0.,high-.86)+.38*max(0.,.395-slack))
            print(f"Candidate {tag} peak {top:.3f} p99 {high:.3f} "
                  f"setup {slack:.3f} score {length*(1+risk):.0f}", file=sys.stderr)
        elif env.get('PRE_SPLIT') and guides and sta:
            slack = float(sta[-1])
            holds = re.findall(r"^STA .* hold ([-.0-9]+)", log, re.M)
            hold = float(holds[-1]) if holds else 0.
            logic = re.search(r"Logic peak ([.0-9]+)", log)
            local = float(logic[1]) if logic else top
            risk = (.065*max(0., top-1.04)+.73*max(0., local-.965)
                    +1.8*max(0.,high-.81)+.46*max(0.,-slack-.50)
                    +1.45*max(0.,.065-hold))
            print(f"Candidate {tag} peak {top:.3f} p99 {high:.3f} "
                  f"setup {slack:.3f} hold {hold:.3f} score {length*(1+risk):.0f}", file=sys.stderr)
        elif sta:
            risk += .2 * max(0.,-.145-float(sta[-1]))
    severe = p99 > 1.25 or peak > 1.65 or overflow > .02
    initial = re.search(r'^Read (\d+) cells', log, re.M)
    pads = re.search(r'^Total min delay (\d+) area', log, re.M)
    pad_heavy = bool(initial and pads and int(pads[1]) > int(initial[1]))
    return Candidate(length * (1 + risk), layout, hot, severe, tag, pad_heavy)


def route(tag, options, timeout):
    env = dict(os.environ, **{k: str(v) for k, v in options.items()})
    # Leave time to finish the conflict scan, merge and write the DEF.
    env['ROUTE_SECONDS'] = str(max(1, timeout - min(45, .15*timeout)))
    from route_flags import record
    record(env)
    report = Path(f'route.{tag}.log')
    with open('route.db', 'rb') as f, open('routes', 'wb') as out, report.open('wb') as stream:
        print('Routing trial', tag, file=sys.stderr)
        trial = subprocess.run(['./router', 'terms'], stdin=f, stdout=out,
                               stderr=stream, env=env, timeout=timeout)
    log = report.read_text(errors='replace')
    print(log, end='', file=sys.stderr)
    trial.check_returncode()
    return int(re.findall(r' conflicts=(\d+)', log)[-1])


def large_design(db):
    # Scale depends on both instance count and independent pin connections.
    default = len(db.inst) >= 75000 and len(db.nets) >= 65000 and not os.getenv("DENSE")
    return bool(int(os.getenv("LARGE", str(int(default)))))


def solve(data, seconds, db=None):
    deadline = time.monotonic() + seconds
    if db is None:
        db = Design(data)
    x0, y0, x1, y1 = db.cfg.die_um
    area = (x1-x0)*(y1-y0)
    # Leave a small snapping allowance below the platform tap limit.
    tap = re.search(r'-distance\s+\{?([0-9.]+)', (Path(data) / 'tapcell.tcl').read_text())
    if tap:
        gap = float(tap[1])
        os.environ.setdefault('TAP_DISTANCE', str(max(gap * .95, gap - .5)))
    variants = [
        {},
        dict(CHANNEL=.18, SHIFT=0, DENSITY=.36, RUDY=5, CLEAR=4),
        dict(CHANNEL=.30, SHIFT=-.025, DENSITY=.33, RUDY=6, CLEAR=3),
        dict(CHANNEL=.12, SHIFT=0, RUDY=4, LINEAR=0, SHUFFLE=0, FOLD=0,
             CSE=0, REWRITE=0, REMAP=0, SKIP1=0, SKIP2=0),
    ]
    requested = os.getenv('DENSE')
    dense = int(requested or Path('profile').read_text()) == 1
    large = large_design(db)
    if large:
        dense = True
    profiles = [settings(dense, large)] * len(variants)
    if dense:
        variants[1] = dict(PINS_COST=.66, HOT_BUDGET=.73, HOT_PUSH=4,
                           TARGET=.68, RUDY=2.5, ATT=1.82, HIGH=3.25)
        variants[2] = dict(PINS_COST=.55, HOT_BUDGET=.70, DENSITY=.44,
                           ATT=1.6, HIGH=2.85, ALIGN=0, ISOLATE_DATA=0,
                           CHANNEL=.32, EXPONENT=.1, CONTROL=0)
        variants[-1].update(SPEC=0, ISOLATE_DATA=0, BANKS=0, PRODUCTS=0,
                            OBSERVE=0, CONTROL=0, ALIGN=0)

    if large:
        variants[1] = dict(FAB_ORDER=4, M_ANCHOR=.9, DENSITY=.765, BR_CAP=92,
                           FAST_FO=18, STRETCH=.078, SKEW=.109, MEM_DELAY=.39, STEPS=815,
                           CLK_FO=56, CK_LOAD=22.8, GOAL=-.078, INITX=-.086, TIMING=3.6,
                           RANGE=7, PRETOLL=.772, TOLL=.816, EXPONENT=.108, DILATE=2.35,
                           S_CLOCK=.18, SETTLE=102, LATE_ATTRACT=1.26, EARLY_ATTRACT=2.08)
        variants[2] = dict(YSHIFT=-.074, SHIFT=-.063, CHANNEL=.385, INITX=-.078,
                           EARLY_ATTRACT=2.4, LATE_ATTRACT=1.15, HIGH=3.29, ATT=1.59,
                           DENSITY=.729, INFLATE=2.9, RANGE=8, PRETOLL=.766, TOLL=.79,
                           DILATIONS=4, RUDY=1.37, FAB_ORDER=0, SKEW=.13, MEM_DELAY=.387,
                           STRETCH=.073, EARLY_QUANTILE=5, BRANCH=5, CLK_FO=48, DILATE=2.18,
                           AHEAD=12, LENGTH_FRAC=.66, EXPONENT=.10, S_CLOCK=.34)
        variants[-1].update(COL=0, MASK=0, PI_DEC=0, DIV=0, LOOK_BATCH=1,
                            FAB=0, LANES=0, HIER=0, MEM_DELAY=0, EARLY_ATTRACT=0,
                            AHEAD=0, SPINE=0, DILATIONS=0, INSERT=0, FINAL_INSERT=0, COMPACT=0,
                            SETTLE=0, RESETTLE=0, PRESPREAD=0)
        print("Large design placement", file=sys.stderr)
        import array_profile, short_clock
        if array_profile.applies(db):
            print("Shared buses on a large memory array", file=sys.stderr)
            plans = array_profile.portfolio(db, profiles[0])
            profiles[:3] = plans
            variants[:3] = [{} for _ in plans]
            variants[-1].update(ARRAY=0, MULTI=0, PHASE=0)
        elif short_clock.applies(db):
            print("Short clock, absolute delay budgets", file=sys.stderr)
            plans = short_clock.portfolio(db, profiles[0])
            profiles[:3] = plans
            variants[:3] = [{} for _ in plans]

    def remaining():
        return deadline - time.monotonic()

    if os.getenv('RESUME_ROUTE'):
        from resume import resume
        resume(db, Path(os.environ['RESUME_ROUTE']), profiles, variants, remaining)
        return

    candidates = []
    next_trial = 0

    def place_variant(tag):
        try:
            options = {**profiles[tag], **variants[tag]}
            return placement(tag, options, area, max(1, remaining()))
        except (ValueError, subprocess.SubprocessError) as err:
            print(f'Placement {tag} failed ({err})', file=sys.stderr)
            return None

    def record(tag, result):
        log = Path(f'place.{tag}.log')
        if log.exists():
            print(f'Placing layout.{tag}', file=sys.stderr)
            print(log.read_text(), end='', file=sys.stderr)
        if result is None:
            return True
        candidates.append(result)
        return result.hot or (result.pad_heavy and not requested and not dense)

    def generate():
        nonlocal next_trial
        tag = next_trial
        next_trial += 1
        return record(tag, place_variant(tag))

    if large and len(db.inst) < 270000 and int(os.getenv('PLACE_JOBS','3')) >= 3:
        next_trial = 3
        with ThreadPoolExecutor(max_workers=3) as pool:
            for tag, result in enumerate(pool.map(place_variant, range(next_trial))):
                record(tag, result)
    elif generate() and remaining() > seconds * .75:
        # Massive clock and minimum-delay trees can turn an initially
        # sparse design into a dense one. Include both regimes in the
        # existing trials, then use the selected regime through routing.
        if (not requested and not dense and candidates and
                (candidates[0].severe or candidates[0].pad_heavy)):
            print("Adding dense placement trial", file=sys.stderr)
            profiles[2] = settings(True)
            variants[2] = {}
            if candidates[0].pad_heavy:
                # An initially sparse pipeline can spend more cells on
                # delay than on the input netlist. Keep both floorplan
                # strategies in the trial set while easing that burden.
                profiles[1] = clock_variant(profiles[1], profiles[2])
                print("Excess hold buffering, testing alternative clock guards", file=sys.stderr)
        # Both trials read immutable input tables. Only layout and log
        # files are produced, each private to one trial. Report in tag
        # order. Use the first placement's peak RSS to bound concurrency.
        peak_kib = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        if candidates and peak_kib < 4 * 1024**2 and int(os.getenv('PLACE_JOBS', '2')) >= 2:
            tags = range(next_trial, next_trial + 2)
            next_trial += 2
            with ThreadPoolExecutor(max_workers=2) as pool:
                for tag, result in zip(tags, pool.map(place_variant, tags)):
                    record(tag, result)
        else:
            for _ in range(2):
                if remaining() > seconds * .75:
                    generate()

    best = float('inf')
    winner = None
    attempt = 0
    while remaining() > 5:
        if not candidates:
            if next_trial >= len(variants):
                break
            generate()
            continue
        best_placement = min(candidates)
        source = best_placement.layout
        candidates.remove(best_placement)
        shutil.copyfile(source, 'layout')
        print(f'Screening {source}', file=sys.stderr)
        try:
            if not check(db, 'layout', truth_path=Path('truth')):
                next_trial = max(next_trial, len(variants)-1)
                candidates.clear()
                continue
            emit(db, Path('.'), bool(int(profiles[best_placement.tag].get('FLEX_PIN', os.getenv('FLEX_PIN', '0')))))
        except (AssertionError, ValueError, KeyError, RecursionError) as err:
            print(f'Physical preparation failed ({err})', file=sys.stderr)
            continue
        retries = [{}]
        if not large or not candidates:
            retries.append(dict(PARALLEL=0, VIA=2600, ASTAR=1.9))
        for options in retries:
            attempt += 1
            try:
                route_options = {**profiles[best_placement.tag], **options}
                post = float(route_options.get('POST_HOLD', os.getenv('POST_HOLD', '0'))) > 0 and remaining() > 235
                if post:
                    route_options['SAVE_ROUTES'] = 1
                conflicts = route(attempt, route_options, max(1, remaining()))
            except subprocess.SubprocessError as err:
                print(f'Routing trial {attempt} failed ({err})', file=sys.stderr)
                continue
            if conflicts < best:
                best = conflicts
                winner = source, attempt
                with open('candidate.def', 'wb') as out:
                    for part in ['prefix', 'routes']:
                        with open(part, 'rb') as inp:
                            shutil.copyfileobj(inp, out)
                shutil.copyfile('netlist.v', 'candidate.v')
                shutil.copyfile('layout', 'best.layout')
            if best == 0:
                if post and remaining() > 175:
                    from post import improve
                    env = dict(os.environ, **{k: str(v) for k, v in route_options.items()})
                    try:
                        improve(db, env, remaining)
                    except (subprocess.SubprocessError, AssertionError, ValueError, KeyError) as error:
                        print('Skipping routed timing repair', error, file=sys.stderr)
                print('Selected', *winner, file=sys.stderr)
                return
            if remaining() <= 10:
                break
    if best == float('inf'):
        raise RuntimeError('No complete route')
    print('Selected', *winner, file=sys.stderr)
    print(f'Retained complete route with {best} residual conflicts', file=sys.stderr)


if __name__ == '__main__':
    solve(sys.argv[1], int(sys.argv[2]))
