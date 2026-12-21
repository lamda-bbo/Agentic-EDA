"""Placement candidates for large homogeneous arrays with shared input buses."""
import os


def applies(db):
    # Test whether a two-deep stack on each side can hold the largest
    # family and look for replicated write/address inputs.
    blocks = {i:m for i,m in db.inst.items() if db.cells[m].block}
    if len(blocks) < 8 or len(set(blocks.values())) != 1:
        return False
    height = db.cells[next(iter(blocks.values()))].h
    pitch = height + 2*db.cfg.macro_halo_dbu + 1.2*db.u
    lo, hi = db.cfg.core_dbu[1::2]
    if len(blocks) <= 4*int((hi-lo)/pitch):
        return False
    shared = 0
    for terms in db.nets.values():
        hits = {i for i,p in terms if i in blocks and
                db.cells[blocks[i]].pins[p].direction == 'INPUT'}
        if 2 <= len(hits) <= len(blocks)//2:
            shared += 1
            if shared >= len(blocks)//3:
                return True
    return False


def portfolio(db, profile):
    # Use the same bottom-up timing flow in every candidate. Evaluate
    # variants with different bank depths, load budgets and critical paths.
    common = dict(AHEAD=0, ATT=1.62, BALANCE=.0075, BALANCE_CAP=.91,
                  BALANCE_RADIUS=13, BALANCE_REACH=58, BALANCE_RECOVER=.68,
                  BALANCE_SPLIT=.985, BANDS=5, BANK_FLIP=0, CAPTURE_HOLD=.214,
                  CLK_FO=46, CLOCKC=.89, COMMON_FO=2,
                  COMMON_ROUNDS=8, CONE_AREA=.005,
                  CONE_CHECKS=1400, CONE_GAIN=.000007,
                  CONE_LATENCY=.063, CONE_MARGIN=.51,
                  CONE_ROUNDS=4, COUPLING=.083,
                  CROSS_HOLD=.101, CSE=6000, CUT_COST=.71,
                  DECODE=16, DILATIONS=4, DIRECT_HOLD=.062,
                  DIV=0, EARLY_CSE=3800, ECO=3,
                  ECO_CHECKS=78, ECO_HOLD=.117,
                  ECO_MARGIN=.342, END_GUARDS=1,
                  FINAL=.352, FINAL_TREE=3, FINAL_STEP=13, FINAL_LIMIT=.91,
                  FLEX=1.18, FLEX_PIN=1,
                  GATED_READ=.38, GUIDE=1.61, HEADROOM=.345, INITY=-.033,
                  INLET_HOLD=.082, KEEP=.29,
                  LATE_ATTRACT=1.33, LATE_HOLD=.065,
                  LIGHT=.28, LOAD_BUDGET=.012, LOAD_SPLIT=.004,
                  LOCAL_ASTAR=1.15, MARGIN=.165,
                  MEM_DELAY=.35, MEM_RESERVE=.10, MPULL=.7,
                  NARROW=4, PADHOLD=.059, PATH_CHECKS=245,
                  PATH_HOLD=.113, PATH_WINDOW=.24,
                  PINS_COST=.065, POST_CHAIN=.040, POST_DIV=0,
                  POST_EXTRA=.022, POST_HOLD=.070, POST_LOADS=72, POST_TRIM=.132, TRIM_STEP=.043, POST_MEMORY=.100,
                  PRESSURE=1.045, QUOTA=13700, READS=20,
                  RECHECK=.33, RELIEF_QUEUE=1520,
                  RESERVE=.3, REWRITE=95, ROOTS=1,
                  SELF=.047, SETTLE=89, SHARE_NET=2,
                  SHIFT=-.08, SIBLING_HOLD=.087,
                  SLEW_GUARD=.142, SLEW_MARGIN=.46,
                  SLEW_RESERVE=.302,
                  SPRING=12.5, STALL=44,
                  STRETCH=.074, SWITCH_COST=.44,
                  TIMING=3.0, TRUNK=.24, URGENT=.05,
                  VIA_LENGTH=.30, YSHIFT=0)
    alternatives = [
        dict(AISLE=.379, BANK_X=.035, CHAIN=20, CK_LOAD=16.6, CUSHION=1.22,
             DEFER=4, DEFER_LIMIT=320, DENSITY=.825,
             DILATE=2.05, FACE=1.15, FACE_FADE=1.18, FACE_MIN=2,
             GOAL=.31, HIGH=3.41, INFLATE=2.15, INITX=-.107,
             LEAF_CAP=103, MEM_GOAL=.27, PRETOLL=.81, RAGGED=1,
             RELAX=326, SECTION=7, SKEW=.198, SMOOTH_ROWS=.865,
             STEPS=874, TOLL=.834, VENT=7),
        dict(AISLE=.384, BANK_X=.016, BUS_ORDER=2, CHAIN=20, CK_LOAD=17.8,
             CUSHION=1.195, DEFER=7, DEFER_LIMIT=380,
             DENSITY=.843, DILATE=1.96, FACE=1.12,
             FACE_FADE=1.18, FACE_MIN=2, GOAL=.326, HIGH=3.54,
             INFLATE=1.97, INITX=-.095, LEAF_CAP=106,
             LOGFO=.023, MEM_GOAL=.35, PRETOLL=.819, RAGGED=1,
             RELAX=385, SECTION=6, SKEW=.201, SMOOTH_ROWS=.85,
             STEPS=910, TOLL=.85, VENT=0),
        dict(AISLE=.342, BANK_X=.08, CHAIN=19, CK_LOAD=16.6, CUSHION=1.27,
             DEFER=5, DEFER_LIMIT=320, DENSITY=.811,
             DILATE=2.05, GOAL=.325, HIGH=3.41, INFLATE=2.15,
             INITX=-.095, LEAF_CAP=103, MEM_GOAL=.27,
             PRETOLL=.792, RELAX=328, SECTION=6, SKEW=.195,
             STEPS=865, TOLL=.821, VENT=8),
    ]
    mid = (db.cfg.core_dbu[0] + db.cfg.core_dbu[2]) / 2
    mirror = sum(p.x-mid for p in db.ports.values()) > 0
    trials = []
    for variant in alternatives:
        selected = {**common, **variant}
        if mirror:
            selected['BANK_X'] = 1-selected.get('BANK_X', .5)
            for key in ('INITX', 'SHIFT'):
                selected[key] = -selected.get(key, 0)
        trials.append({**profile, **{k:v for k,v in selected.items() if k not in os.environ}})
    return trials
