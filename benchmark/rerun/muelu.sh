#!/bin/bash
# Solve a 3D Laplace problem with the MueLu driver of Trilinos, 40 systems per run, with
# multigrid (amg) and with plain conjugate gradient (cg), with and without the connector.
# Usage: muelu.sh
#
#   TRILINOS_SRC  sources of Trilinos 17.2.1, for scaling-gpu.xml (required)
#   GRIDS         grid sizes N, for N x N x N unknowns (default: "160 180 200")
#   MODES         none: no connector, depth2: the two outer levels of regions,
#                 kernels: fences around every kernel (default: "none depth2")
#   RUNS          number of rounds (default: 5). The orders of modes and solvers flip.
#   LAUNCHER      starts one MPI rank (default: "mpirun -np 1 --bind-to none")
# common.sh lists the other variables.
source "$(dirname "$0")/common.sh"

RUNS="${RUNS:-5}"
read -ra grids <<< "${GRIDS:-160 180 200}"
read -ra modes <<< "${MODES:-none depth2}"
read -ra launcher <<< "${LAUNCHER:-mpirun -np 1 --bind-to none}"
BIN="$REPO_ROOT/benchmark/build/muelu/MueLu_Driver"
XML="${TRILINOS_SRC:?set it to the sources of Trilinos}/packages/muelu/test/scaling/scaling-gpu.xml"
need "$BIN" "$XML" "$CONNECTOR_LIB"
export OMP_NUM_THREADS=1

for mode in "${modes[@]}"; do
    case "$mode" in
        none | kernels) ;;
        depth2) need_region_depth ;;
        *) die "unknown mode $mode" ;;
    esac
done

for ((r = 1; r <= RUNS; r++)); do
    order=("${modes[@]}")
    if ((r % 2 == 0)); then
        order=()
        for mode in "${modes[@]}"; do order=("$mode" "${order[@]}"); done
    fi
    if ((r / 2 % 2 == 1)); then solvers=(amg cg); else solvers=(cg amg); fi
    for n in "${grids[@]}"; do for mode in "${order[@]}"; do for solver in "${solvers[@]}"; do
        dir="$OUT/muelu/n$n/$solver-$mode-r$r"
        [ ! -f "$dir/CLEAN" ] || continue
        args=(--matrixType=Laplace3D --nx="$n" --ny="$n" --nz="$n" --xml="$XML" --tol=1e-8 --stacked-timer)
        if [ "$solver" = amg ]; then
            args+=(--rebuild=0 --resolve=0 --loops=40 --no-sacrificial-setup --no-sacrificial-solve)
        else
            args+=(--no-solve-preconditioned --its=2000 --resolve=39)
        fi
        tool=(KOKKOS_TOOLS_LIBS="$CONNECTOR_LIB" KOKKOS_TOOLS_OUTPUT_PATH="$dir/trace")
        case "$mode" in
            none) tool=() ;;
            depth2) tool+=(KOKKOS_TOOLS_REGION_DEPTH=2) ;;
        esac
        clean_run "$dir" env "${tool[@]}" "${launcher[@]}" "$BIN" "${args[@]}"
        [ "$mode" = none ] || keep_events "$dir/trace" "Driver: "
    done; done; done
done
[ -n "$DRY_RUN" ] || python3 "$REPO_ROOT/benchmark/rerun/report.py" muelu "$OUT/muelu"
