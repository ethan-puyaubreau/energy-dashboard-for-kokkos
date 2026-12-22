#!/bin/bash
# Measure what the connector adds to a fixed number of kernels, with fences around every kernel
# (kernels) and at region boundaries only (regions), against no connector (none).
# Usage: fences.sh
#
#   RUNS  number of rounds of the three modes (default: 4). Their order rotates every round.
# common.sh lists the other variables.
source "$(dirname "$0")/common.sh"

RUNS="${RUNS:-4}"
BIN="$REPO_ROOT/benchmark/build/fence_cost"
need "$BIN" "$CONNECTOR_LIB"
need_region_depth

modes=(none kernels regions)
for ((r = 1; r <= RUNS; r++)); do
    for i in 0 1 2; do
        mode="${modes[$(((i + r) % 3))]}"
        dir="$OUT/fences/${mode}_rep$r"
        [ ! -f "$dir/CLEAN" ] || continue
        tool=(KOKKOS_TOOLS_LIBS="$CONNECTOR_LIB" KOKKOS_TOOLS_OUTPUT_PATH="$dir/trace")
        case "$mode" in
            none) tool=() ;;
            regions) tool+=(KOKKOS_TOOLS_REGION_DEPTH=all) ;;
        esac
        clean_run "$dir" env "${tool[@]}" "$BIN" "$GPU" "$dir/blocks.csv"
        [ "$mode" = none ] || keep_events "$dir/trace" USER_REGION
    done
done
[ -n "$DRY_RUN" ] || python3 "$REPO_ROOT/benchmark/rerun/report.py" fences "$OUT/fences"
