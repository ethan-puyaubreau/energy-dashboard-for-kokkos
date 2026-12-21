#!/bin/bash
# Runs the smoke test against the stubs and checks the trace files it writes.
# Usage: check.sh <connector_smoke> <libenergy_dashboard_connector.so>
smoke=$1 lib=$2
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
unset CUDA_VISIBLE_DEVICES KOKKOS_TOOLS_REGION_DEPTH
failed=0

# trace NAME [VAR=VALUE...]: one run, its files in $dir/NAME
trace() {
  local out=$dir/$1; shift
  env "$@" KOKKOS_TOOLS_OUTPUT_PATH="$out" "$smoke" "$lib" > "$out.log" 2>&1
}
# expect TEXT FILE: the file contains the text
expect() {
  grep -qF -- "$1" "$dir/$2" || { echo "FAIL: $2 does not contain: $1"; failed=1; }
}
# readings NAME: the distinct "device,watts" pairs of the trace
readings() {
  local got; got=$(tail -n +2 "$dir/$1/power_samples.csv" | cut -d, -f3,4 | sort -u | xargs)
  [ "$got" = "$2" ] || { echo "FAIL: $1 sampled '$got', expected '$2'"; failed=1; }
}
# regions NAME "EVENT<PARENT...": all the events of the trace, and self times (duration minus
# the children) that add up to the duration of the outermost regions
regions() {
  local got; got=$(awk -F, 'NR > 1 { name[$1] = $3; parent[$1] = $2 }
    END { for (i in name) print name[i] "<" name[parent[i]] }' "$dir/$1/events.csv" | sort | xargs)
  [ "$got" = "$2" ] || { echo "FAIL: $1 recorded '$got', expected '$2'"; failed=1; }
  awk -F, 'NR > 1 { d = $6 - $5; if ($2) child[$2] += d; else total += d
                    if ($4 == "USER_REGION") region[$1] = d }
    END { for (i in region) self += region[i] - child[i]
          exit !(total > 0 && (self - total) ^ 2 < 1e6) }' "$dir/$1/events.csv" ||
    { echo "FAIL: the self times of the regions of $1 do not add up to their total"; failed=1; }
}

trace default
readings default 0,100
expect '"power_sources": ["nvml_power_instant"]' default/metadata.json
expect '"fences": "kernels"' default/metadata.json
expect 'Kokkos fences: on, connector fences: 0' default.log
expect 'Kernel,PARALLEL_FOR' default/events.csv

# Region mode: one fence when a recorded region opens, one when it closes, and nothing else
# in the trace. The deep copy and the regions below the limit must not close a recorded one.
trace all KOKKOS_TOOLS_REGION_DEPTH=all
expect '"fences": "regions"' all/metadata.json
expect 'Kokkos fences: off, connector fences: 14' all.log
regions all 'Deep<Inner Inner<Solve Second<Solve Solve< Worker< WorkerDeep<WorkerInner WorkerInner<Worker'
trace depth KOKKOS_TOOLS_REGION_DEPTH=2
expect '"region_depth": 2' depth/metadata.json
expect 'Kokkos fences: off, connector fences: 10' depth.log
regions depth 'Inner<Solve Second<Solve Solve< Worker< WorkerInner<Worker'
trace invalid KOKKOS_TOOLS_REGION_DEPTH=-1
expect 'Warning: KOKKOS_TOOLS_REGION_DEPTH' invalid.log
expect '"fences": "kernels"' invalid/metadata.json

trace gpu2 CUDA_VISIBLE_DEVICES=2
readings gpu2 2,300
expect '"device_count": 1' gpu2/metadata.json
expect '"gpu_uuids": ["GPU-abababab-abab-abab-abab-ababababab02"]' gpu2/metadata.json

trace fallback CUDA_VISIBLE_DEVICES=1 NVML_STUB_NO_INSTANT=1
readings fallback 1,100
expect '"power_sources": ["nvml_power_usage"]' fallback/metadata.json

trace nocuda CUDA_STUB_NO_DEVICE=1
readings nocuda ''
expect 'no GPU is sampled' nocuda.log
expect '"device_count": 0' nocuda/metadata.json

# A quote and a backslash in a name must not break the JSON.
cp "$smoke" "$dir/a\"b\\c"
smoke=$dir/a\"b\\c trace names 'KOKKOS_BACKEND=x"y'
expect '"app_name": "a\"b\\c"' names/metadata.json
expect '"kokkos_backend": "x\"y"' names/metadata.json

# A job stopped by a signal keeps the events that ended more than about 1 s before.
trace killed SMOKE_SIGTERM=1
expect 'Solve,USER_REGION' killed/events.csv
expect 'Kernel,PARALLEL_FOR' killed/events.csv

[ $failed = 0 ] && echo "all checks passed"
exit $failed
