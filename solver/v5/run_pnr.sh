#!/usr/bin/env bash
# Compile and run in scratch next to the deliverables for atomic publication.
set -euo pipefail
if (( $# != 2 )); then
    echo "Usage: bash run_pnr.sh DATA OUT" >&2
    exit 2
fi
base=$(cd "$(dirname "$0")" && pwd)
data=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
if [[ -n "${RESUME_ROUTE:-}" ]]; then
    RESUME_ROUTE=$(cd "$RESUME_ROUTE" && pwd)
    export RESUME_ROUTE
fi
job=$(mktemp -d "$out/.pnr.XXXXXXXX")
trap 'if [[ -z "${KEEP_JOB:-}" ]]; then rm -rf "$job"; else echo "Job $job" >&2; fi' EXIT
cd "$job"
export PYTHONDONTWRITEBYTECODE=1
unset PYTHONOPTIMIZE
# Overlap the native builds with one parse of the design.
python3 "$base/src/build.py" "$data" "$((1710 - SECONDS))"
# Reject truncated output before touching either published file.
[[ $(tail -n 1 candidate.v) == endmodule ]]
[[ $(tail -n 1 candidate.def) == 'END DESIGN' ]]
# An optional reproducibility check protects a previously signed pair.
# Verify both candidates before either published file is replaced.
if [[ "${VERIFY_REPLAY:-0}" == 1 ]]; then
    for ext in def v; do
        cmp "candidate.$ext" "$out/final.$ext" || {
            echo "Replay mismatch for $ext. Keeping both published files." >&2
            exit 1
        }
    done
    echo "Replay verified against existing published pair" >&2
    exit 0
fi
python3 "$base/tools/names.py" candidate.v
mv candidate.v "$out/final.v"
mv candidate.def "$out/final.def"
