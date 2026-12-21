#!/bin/bash
set -euo pipefail
if [[ $# -ne 4 ]]; then
    echo "Usage: run.sh <input_dir> <platform_dir> <output_dir> <top_module>" >&2
    exit 1
fi
here="$(cd -- "$(dirname -- "$0")" && pwd -P)"
input="$(cd -- "$1" && pwd -P)"
platform="$(cd -- "$2" && pwd -P)"
mkdir -p -- "$3"
output="$(cd -- "$3" && pwd -P)"
design="$(basename -- "$(dirname -- "$input")")"
if [[ -z "$design" || "$design" == "." || "$design" == "/" ]]; then
    echo "ERROR: cannot infer design name from input_dir: $input" >&2
    exit 2
fi
export OMP_NUM_THREADS="${OMP_NUM_THREADS:-16}" OMP_DYNAMIC=false OMP_WAIT_POLICY=passive
exec "$here/opt" "$input" "$platform" "$output/$design" "$4" "$here/asap7_equivalent_cell_list.csv"
