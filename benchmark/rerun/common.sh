# Shared by the scripts of this directory, which source it.
#   GPU            index of the GPU in nvidia-smi (default: 0)
#   CPUS           cores to run on, as taskset wants them, such as 0-15 (default: no pinning)
#   OUT            directory of the results (default: rerun-results/ in the current directory)
#   CONNECTOR_LIB  libenergy_dashboard_connector.so (default: build-connector/ in the repository)
#   IDLE_WAIT_S    how long to wait for an idle GPU before giving up (default: 60)
#   IDLE_UTIL      GPU utilization in % still counted as idle (default: 5)
#   DRY_RUN=1      print the commands, run nothing
# shellcheck shell=bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
GPU="${GPU:-0}"
CPUS="${CPUS:-}"
OUT="${OUT:-$PWD/rerun-results}"
CONNECTOR_LIB="${CONNECTOR_LIB:-$REPO_ROOT/build-connector/libenergy_dashboard_connector.so}"
IDLE_WAIT_S="${IDLE_WAIT_S:-60}"
IDLE_UTIL="${IDLE_UTIL:-5}"
DRY_RUN="${DRY_RUN:-}"

export CUDA_DEVICE_ORDER=PCI_BUS_ID CUDA_VISIBLE_DEVICES="$GPU"
# The connector writes to rank_N/ when it sees one of these. Slurm sets them without MPI too.
unset SLURM_PROCID PMI_RANK OMPI_COMM_WORLD_RANK MV2_COMM_WORLD_RANK
unset KOKKOS_TOOLS_LIBS KOKKOS_TOOLS_OUTPUT_PATH KOKKOS_TOOLS_REGION_DEPTH
# On WSL2, NVML is only found there.
[ ! -d /usr/lib/wsl/lib ] || export LD_LIBRARY_PATH="/usr/lib/wsl/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

die() { echo "ERROR: $*" >&2; exit 1; }

# need FILE...: stop when a file is missing. A dry run only says so.
need() {
    local f
    for f in "$@"; do
        [ -e "$f" ] || { [ -n "$DRY_RUN" ] && echo "missing: $f"; } || die "$f not found, see README.md"
    done
}

# Number of compute processes on the GPU. WSL2 does not list them: the answer there is always 0.
gpu_processes() {
    local pids
    pids="$(nvidia-smi -i "$GPU" --query-compute-apps=pid --format=csv,noheader)" || return 1
    grep -c . <<< "$pids" || true
}

# Wait until the GPU has no compute process and no load for 5 checks in a row, 2 s apart.
wait_idle() {
    local free=0 end=$((SECONDS + IDLE_WAIT_S)) n util
    while [ "$free" -lt 5 ]; do
        n="$(gpu_processes)" || die "nvidia-smi cannot read GPU $GPU"
        util="$(nvidia-smi -i "$GPU" --query-gpu=utilization.gpu --format=csv,noheader,nounits)"
        [[ "$util" =~ ^[0-9]+$ ]] || die "no utilization reading for GPU $GPU: $util"
        if [ "$n" -eq 0 ] && [ "$util" -le "$IDLE_UTIL" ]; then free=$((free + 1)); else free=0; fi
        [ "$free" -eq 5 ] || [ "$SECONDS" -lt "$end" ] ||
            die "GPU $GPU is busy: $n compute processes, $util% utilization"
        sleep 2
    done
}

children=()
stop_children() {
    local child
    for child in "${children[@]}"; do kill -- "-$child" 2> /dev/null || true; done
}
trap stop_children EXIT
trap 'exit 130' INT TERM

# clean_run DIR COMMAND...: run COMMAND alone on the GPU, with its output in DIR/out.txt.
# DIR/CLEAN is created only if COMMAND succeeds and no second process was seen on the GPU, with
# one check per second. A DIR that already has it is skipped, so that the same command fills
# the gaps after a failure.
clean_run() {
    local dir="$1" pid monitor n rc=0
    shift
    [ ! -f "$dir/CLEAN" ] || { echo "$dir: already done"; return 0; }
    [ -z "$CPUS" ] || set -- taskset -c "$CPUS" "$@"
    if [ -n "$DRY_RUN" ]; then echo "[GPU $GPU] $* > $dir/out.txt"; return 0; fi
    wait_idle
    rm -rf "$dir"
    mkdir -p "$dir"
    setsid nvidia-smi -i "$GPU" -lms 1000 --format=csv,nounits \
        --query-gpu=timestamp,power.draw.instant,clocks.sm,temperature.gpu,utilization.gpu \
        > "$dir/monitor.csv" 2>&1 &
    monitor=$!
    setsid "$@" > "$dir/out.txt" 2>&1 &
    pid=$!
    children=("$monitor" "$pid")
    while kill -0 "$pid" 2> /dev/null; do
        n="$(gpu_processes)" || die "nvidia-smi stopped working during $dir"
        [ "$n" -le 1 ] || die "$dir: $n processes on GPU $GPU, run stopped. Start again to fill the gap."
        sleep 1
    done
    wait "$pid" || rc=$?
    kill "$monitor" 2> /dev/null || true
    children=()
    [ "$rc" -eq 0 ] || die "$dir: exit code $rc, see out.txt"
    touch "$dir/CLEAN"
    echo "$dir: done"
}

# Keep only the rows of events.csv that match a pattern: the file with every kernel is large.
keep_events() {
    local events
    [ -z "$DRY_RUN" ] || return 0
    events="$(find "$1" -name events.csv)"
    [ -n "$events" ] || die "no trace in $1"
    { head -n 1 "$events"; grep -e "$2" "$events"; } > "$events.tmp"
    mv "$events.tmp" "$events"
}

# The connector ignores a variable it does not know, so look for its name in the file.
need_region_depth() {
    [ -n "$DRY_RUN" ] || grep -q KOKKOS_TOOLS_REGION_DEPTH "$CONNECTOR_LIB" ||
        die "$CONNECTOR_LIB does not support KOKKOS_TOOLS_REGION_DEPTH"
}
