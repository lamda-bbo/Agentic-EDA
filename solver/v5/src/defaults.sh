# NG45 tuning defaults. All are optional environment overrides.

# Floorplan and global placement
export CHANNEL=${CHANNEL:-.245}
export SHIFT=${SHIFT:-.035}
export DENSITY=${DENSITY:-.48}
export CLEAR=${CLEAR:-5}
export PADDING=${PADDING:-0}
export RELAX=${RELAX:-205}
export RUDY=${RUDY:-4}
export TIMING=${TIMING:-16}
export EXPONENT=${EXPONENT:-.23}
export IN_WEIGHT=${IN_WEIGHT:-.67}

# Logic cuts and topology
export GROUP=${GROUP:-9}
export DEEP=${DEEP:-1}
export REWRITE=${REWRITE:-43}
export CSE=${CSE:-5}
export SHUFFLE=${SHUFFLE:-0}
export DEC_MUX=${DEC_MUX:-0}
export REMAP=${REMAP:-8}
export MIN_SAVE=${MIN_SAVE:-.006}

# Clock and timing margins (ns)
export CLK_FO=${CLK_FO:-45}
export LEAF_CAP=${LEAF_CAP:-120}
export BRANCH=${BRANCH:-5}
export CK_LOAD=${CK_LOAD:-19}
export QUANT=${QUANT:-1}
export SKEW=${SKEW:-.24}
export GOAL=${GOAL:-.125}
export SELF=${SELF:-.106}
export PADHOLD=${PADHOLD:-.15}
export LATE_HOLD=${LATE_HOLD:-.17}
export RESERVE=${RESERVE:-.115}

# Data fanout and sizing
export SIGNAL_FO=${SIGNAL_FO:-42}
export GUARD=${GUARD:-.35}
export LIMIT=${LIMIT:-.15}
export FINAL=${FINAL:-.05}
export SLEW=${SLEW:-.14}
export SLEW2=${SLEW2:-.055}
export MARGIN=${MARGIN:--.18}
export SPLIT=${SPLIT:--.5}
export OFFLOAD=${OFFLOAD:-.08}
export SKIP1=${SKIP1:-0}
export MAX_TAPS=${MAX_TAPS:-1}
export BYPASS=${BYPASS:-.03}
export TUNE=${TUNE:-7}
export TARGET_LATE=${TARGET_LATE:-.065}
export HEADROOM=${HEADROOM:-.18}
export LONG=${LONG:-270}
export FAR_SLEW=${FAR_SLEW:-.40}
export NEAR_SLEW=${NEAR_SLEW:-.255}
export PORT_SLEW=${PORT_SLEW:-.169}
export ALLOW=${ALLOW:-.38}
export SPAN=${SPAN:-230}
export BUS_SLEW=${BUS_SLEW:-.10}
export BUS_MARGIN=${BUS_MARGIN:-.39}

# Negotiated routing (cost units are DBU)
export ASTAR=${ASTAR:-1.68}
export VIA=${VIA:-5700}
export PEN=${PEN:-7200}
export HIST=${HIST:-1500}
export PARALLEL=${PARALLEL:-.3}
export ITERS=${ITERS:-300}
export POLISH=${POLISH:-4}
export QUOTA=${QUOTA:-14500}
export WEIGHT=${WEIGHT:-1.28}
export COUPLING=${COUPLING:-.17}
export AVOID=${AVOID:-.76}

# Post-clock area recovery
export KEEP=${KEEP:-.09}
export REC_SLEW=${REC_SLEW:-.22}

# Guard direct paths and isolate high transition drivers
export DIRECT_HOLD=${DIRECT_HOLD:-.18}
export SHARE_NET=${SHARE_NET:-3}
export WIDE=${WIDE:-6}
export CUT_MARGIN=${CUT_MARGIN:-.145}
export GAIN=${GAIN:-.010}
export STRESS_SLEW=${STRESS_SLEW:-.19}
export STRESS_SPAN=${STRESS_SPAN:-160}
export NET_MARGIN=${NET_MARGIN:-.46}
export IO_SLEW=${IO_SLEW:-.162}
export IO_MARGIN=${IO_MARGIN:-.51}
export RISK_DEPTH=${RISK_DEPTH:-4}
export DECOUPLE=${DECOUPLE:-0}

# Local exchanges on noncritical nets
export SWAPS=${SWAPS:-5}
export FREEZE=${FREEZE:-.14}
export FREEZE_MIN=${FREEZE_MIN:-.11}
export ANCHOR=${ANCHOR:-.68}
export RADIUS=${RADIUS:-8}

# Local drive-strength repair after legalization
export ECO=${ECO:-1}
export ECO_MARGIN=${ECO_MARGIN:-.19}
export ECO_SLEW=${ECO_SLEW:-.07}
export ECO_RADIUS=${ECO_RADIUS:-10}

# Propagated-clock pin ordering and redundant hold-pad removal
export PIN_ROUNDS=${PIN_ROUNDS:-4}
export TRIM=${TRIM:-2}
export TRIM_HOLD=${TRIM_HOLD:-.155}
export TRIM_SETUP=${TRIM_SETUP:-.22}

# Parallel placement variants and setup-sensitive routing
export PLACE_JOBS=${PLACE_JOBS:-2}
export PROTECT=${PROTECT:-2}
export PROTECT_SLACK=${PROTECT_SLACK:-.31}
export SAFE_HOLD=${SAFE_HOLD:-.14}

# Post-legalization power and area recovery
export LIGHT=${LIGHT:-.31}
export LIGHT_SLEW=${LIGHT_SLEW:-.175}
export LIGHT_SPAN=${LIGHT_SPAN:-320}

# Additional transforms for dense logic and multi-bank permutation networks.
export BANKS=${BANKS:-0}
export PRODUCTS=${PRODUCTS:-0}
export SPEC=${SPEC:-0}
export AFFINITY=${AFFINITY:-0}
