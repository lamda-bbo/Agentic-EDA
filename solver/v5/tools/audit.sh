#!/usr/bin/env bash
# Local checks on a completed run. Preserve the published pair and job.
set -euo pipefail
if (( $# != 3 )); then
    echo "Usage: bash tools/audit.sh DATA OUT JOB" >&2
    exit 2
fi
tools=$(cd "$(dirname "$0")" && pwd)
data=$(cd "$1" && pwd)
out=$(cd "$2" && pwd)
job=$(cd "$3" && pwd)
test -s "$job/best.layout"
export PYTHONDONTWRITEBYTECODE=1
python3 "$tools/names.py" "$out/final.v"
python3 "$tools/placement.py" "$data" "$out/final.def"
python3 "$tools/logic_check.py" "$data" "$job/best.layout"
python3 "$tools/check.py" "$data" "$out/final.def"
sha256sum "$out/final.def" "$out/final.v"

# Keep each set of reports together, including the cap setting.
reports=$(mktemp -d "$job/audit.XXXXXXXX")
echo "Reports $reports"
echo "RC_CEILING=${RC_CEILING:-platform}" > "$reports/settings"
echo "IO_LATENCY=${IO_LATENCY:-0}" >> "$reports/settings"
g++ -std=c++17 -O3 "$tools/time.cpp" -o "$reports/timer"
python3 "$tools/rc.py" "$data" "$out/final.def" > "$reports/rc.tsv"
cd "$job"
for mode in nominal routed; do
    args=(best.layout)
    if [[ $mode == routed ]]; then args+=("$reports/rc.tsv"); fi
    echo "$mode"
    ENDPOINT_TSV="$reports/$mode.paths.tsv" \
        SWITCHING_TSV="$reports/$mode.switch.tsv" HOLD_TSV="$reports/$mode.hold.tsv" \
        "$reports/timer" "${args[@]}" > "$reports/$mode.timing.tsv" 2> "$reports/$mode.log" || {
            cat "$reports/$mode.log" >&2
            exit 1
        }
    grep -E '^(STA clock|Activity-weighted|Endpoint )' "$reports/$mode.log"
    if [[ -s limits ]]; then
        python3 "$tools/loads.py" . "$reports/$mode.timing.tsv" > "$reports/$mode.loads.tsv"
    fi
done
