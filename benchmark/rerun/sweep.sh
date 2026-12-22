#!/bin/bash
# Run duration_sweep several times and print the table of the README, "How short can a block be?".
# Usage: sweep.sh [options of duration_sweep]
#
#   RUNS              number of runs (default: 4)
#   GPU_NAME          name in the table (default: the name nvidia-smi gives)
#   ENERGY_DASHBOARD  energy-dashboard-for-kokkos binary (default: target/release/, then PATH)
# common.sh lists the other variables.
source "$(dirname "$0")/common.sh"

RUNS="${RUNS:-4}"
BIN="$REPO_ROOT/benchmark/build/duration_sweep"
DASHBOARD="${ENERGY_DASHBOARD:-$REPO_ROOT/target/release/energy-dashboard-for-kokkos}"
[ -x "$DASHBOARD" ] || DASHBOARD="$(command -v energy-dashboard-for-kokkos)" ||
    [ -n "$DRY_RUN" ] || die "energy-dashboard-for-kokkos not found, run cargo build --release"
need "$BIN" "$CONNECTOR_LIB"

for ((i = 1; i <= RUNS; i++)); do
    dir="$OUT/sweep/run_$i"
    clean_run "$dir" env KOKKOS_TOOLS_LIBS="$CONNECTOR_LIB" KOKKOS_TOOLS_OUTPUT_PATH="$dir/trace" "$BIN" "$@"
done
[ -z "$DRY_RUN" ] || exit 0

name="${GPU_NAME:-$(nvidia-smi -i "$GPU" --query-gpu=name --format=csv,noheader)}"
csv="$OUT/sweep/sweep.csv"
rm -f "$csv"
for ((i = 1; i <= RUNS; i++)); do
    dir="$OUT/sweep/run_$i"
    "$DASHBOARD" analyze "$dir/trace" > "$dir/report.txt"
    echo "run $i"
    python3 "$REPO_ROOT/benchmark/sweep_report.py" "$dir/trace" "$dir/report.txt" --gpu "$name" --run "$i" --csv "$csv"
done
python3 "$REPO_ROOT/benchmark/sweep_report.py" --summarize "$csv"
