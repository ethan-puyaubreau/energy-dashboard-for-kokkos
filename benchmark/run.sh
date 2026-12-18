#!/bin/bash
# Trace energy_bench with the connector, then print the energy report.
#
# Build these first, from the root of the repository:
#   benchmark/build.sh
#   cmake -S connector -B build-connector -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-connector
#   cargo build --release
#
# Usage:
#   ./run.sh [TRACE_DIR]
#
# TRACE_DIR must be empty or not exist yet. The default is a new directory named
# after the current time, under benchmark/build/.
#
# Optional env vars:
#   CONNECTOR_LIB     path to libenergy_dashboard_connector.so
#                     (default: build-connector/ in the repository)
#   ENERGY_DASHBOARD  path to the energy-dashboard-for-kokkos binary
#                     (default: target/release/ in the repository, then PATH)

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BINARY="$SCRIPT_DIR/build/energy_bench"
CONNECTOR_LIB="${CONNECTOR_LIB:-$REPO_ROOT/build-connector/libenergy_dashboard_connector.so}"
TRACE_DIR="${1:-$SCRIPT_DIR/build/trace-$(date +%Y%m%d-%H%M%S)}"

if [ -z "$ENERGY_DASHBOARD" ]; then
    ENERGY_DASHBOARD="$REPO_ROOT/target/release/energy-dashboard-for-kokkos"
    [ -x "$ENERGY_DASHBOARD" ] || ENERGY_DASHBOARD="energy-dashboard-for-kokkos"
fi

if [ ! -x "$BINARY" ]; then
    echo "ERROR: $BINARY not found, run benchmark/build.sh first." >&2
    exit 1
fi
if [ ! -f "$CONNECTOR_LIB" ]; then
    echo "ERROR: connector not found at $CONNECTOR_LIB." >&2
    echo "  Build it, or set CONNECTOR_LIB to its path." >&2
    exit 1
fi
if ! command -v "$ENERGY_DASHBOARD" > /dev/null; then
    echo "ERROR: $ENERGY_DASHBOARD not found." >&2
    echo "  Run cargo build --release, or set ENERGY_DASHBOARD to the path of the binary." >&2
    exit 1
fi
# Files left by an earlier run would be analyzed if this one wrote no trace.
if [ -n "$(ls -A "$TRACE_DIR" 2> /dev/null)" ]; then
    echo "ERROR: $TRACE_DIR is not empty." >&2
    exit 1
fi

# On WSL2, libnvidia-ml.so.1 is outside the standard linker paths.
if grep -qi microsoft /proc/version 2> /dev/null; then
    WSL_LIB="/usr/lib/wsl/lib"
    if [ -d "$WSL_LIB" ]; then
        echo "[wsl2] adding $WSL_LIB to LD_LIBRARY_PATH for NVML"
        export LD_LIBRARY_PATH="$WSL_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    else
        echo "WARNING: WSL2 detected but $WSL_LIB not found, NVML may be missing." >&2
        echo "  Install the NVIDIA driver on Windows, it provides this directory." >&2
    fi
fi

KOKKOS_TOOLS_LIBS="$(realpath "$CONNECTOR_LIB")" KOKKOS_TOOLS_OUTPUT_PATH="$TRACE_DIR" "$BINARY"

"$ENERGY_DASHBOARD" analyze "$TRACE_DIR"
echo "Trace kept in $TRACE_DIR"
