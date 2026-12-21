#!/usr/bin/env bash
# Replay the last router trial of a KEEP_JOB=1 run on its original input.
# Use the selected profile, including any environment overrides in that trial.
set -euo pipefail
if (( $# != 2 )) || [[ $2 != dense && $2 != sparse && $2 != recorded ]]; then
    echo "Usage: bash tools/route_replay.sh JOB recorded|dense|sparse" >&2
    exit 2
fi
repo=$(cd "$(dirname "$0")/.." && pwd)
job=$(cd "$1" && pwd)
test -x "$job/router"
for item in route.db terms routes; do test -s "$job/$item"; done
scratch=$(mktemp -d "$job/route-check.XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"
if [[ $2 == recorded ]]; then
    test -s "$job/route_flags.json"
    replay=(python3 -B "$repo/src/route_flags.py" "$job")
else
    if [[ $2 == dense ]]; then
        source "$repo/src/dense.sh"
    fi
    source "$repo/src/defaults.sh"
    replay=("$job/router" "$job/terms")
fi
export ROUTE_JOBS=${ROUTE_JOBS:-1}
echo "Replaying $2 routing with up to $ROUTE_JOBS workers" >&2
time "${replay[@]}" < "$job/route.db" > routes
cmp "$job/routes" routes
sha256sum routes
echo "Identical router output"
