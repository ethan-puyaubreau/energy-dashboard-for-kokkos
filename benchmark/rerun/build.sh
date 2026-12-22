#!/bin/bash
# Build what sweep.sh, fences.sh and muelu.sh run, with the versions of the published runs.
#
#   KOKKOS_ARCH   architecture flag of Kokkos for the GPU (default: AMPERE80, an A100)
#   KOKKOS_DIR    lib/cmake/Kokkos of an installed Kokkos, to skip its build
#   TRILINOS_DIR  install prefix of Trilinos 17.2.1 with CUDA. Without it, MueLu is not built.
#   TRILINOS_SRC  sources of the same Trilinos
#   MPICXX        MPI compiler around nvcc_wrapper, for MueLu (default: mpicxx)
#   JOBS          parallel compile jobs (default: all cores)
#   DRY_RUN=1     print the commands, run nothing
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
KOKKOS_VERSION=5.2.2
DEPS="$ROOT/benchmark/build/deps"
JOBS="${JOBS:-$(nproc)}"

run() { echo "+ $*"; [ -n "${DRY_RUN:-}" ] || "$@"; }

if [ -z "${KOKKOS_DIR:-}" ]; then
    src="$DEPS/kokkos-$KOKKOS_VERSION"
    export NVCC_WRAPPER_DEFAULT_COMPILER="${NVCC_WRAPPER_DEFAULT_COMPILER:-g++}"
    [ -d "$src" ] || run git clone --depth 1 -b "$KOKKOS_VERSION" https://github.com/kokkos/kokkos.git "$src"
    run cmake -S "$src" -B "$DEPS/kokkos-build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=20 \
        -DCMAKE_CXX_COMPILER="$src/bin/nvcc_wrapper" -DCMAKE_INSTALL_PREFIX="$DEPS/kokkos" \
        -DCMAKE_INSTALL_LIBDIR=lib -DKokkos_ENABLE_CUDA=ON -DKokkos_ENABLE_SERIAL=ON \
        -DKokkos_ARCH_"${KOKKOS_ARCH:-AMPERE80}"=ON
    run cmake --build "$DEPS/kokkos-build" -j "$JOBS" --target install
    KOKKOS_DIR="$DEPS/kokkos/lib/cmake/Kokkos"
fi
run env KOKKOS_DIR="$KOKKOS_DIR" "$ROOT/benchmark/build.sh"
run cmake -S "$ROOT/connector" -B "$ROOT/build-connector" -DCMAKE_BUILD_TYPE=Release
run cmake --build "$ROOT/build-connector" -j "$JOBS"

if [ -n "${TRILINOS_DIR:-}" ]; then
    run cmake -S "$ROOT/benchmark/rerun/muelu" -B "$ROOT/benchmark/build/muelu" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_COMPILER="${MPICXX:-mpicxx}" -DCMAKE_PREFIX_PATH="$TRILINOS_DIR" \
        -DTRILINOS_SRC="${TRILINOS_SRC:?set it to the sources of Trilinos}"
    run cmake --build "$ROOT/benchmark/build/muelu" -j "$JOBS"
fi
