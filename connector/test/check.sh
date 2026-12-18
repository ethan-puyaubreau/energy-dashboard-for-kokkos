#!/bin/bash
# Runs the smoke test against the stubs and checks the trace files it writes.
# Usage: check.sh <connector_smoke> <libenergy_dashboard_connector.so> [backend]
smoke=$1 lib=$2 backend=${3:-nvml}
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
unset CUDA_VISIBLE_DEVICES HIP_VISIBLE_DEVICES ZE_AFFINITY_MASK ZES_ENABLE_SYSMAN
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
# mean_power NAME DEVICE WATTS: all samples are on DEVICE, and their mean is within 2% of WATTS
mean_power() {
  tail -n +2 "$dir/$1/power_samples.csv" | awk -F, -v d="$2" -v w="$3" '
    $3 != d { other = 1 }
    { sum += $4 }
    END { exit !(NR > 10 && !other && sum / NR > 0.98 * w && sum / NR < 1.02 * w) }' ||
    { echo "FAIL: $1 does not sample $3 W on device $2"; failed=1; }
}

check_nvml() {
  trace default
  readings default 0,100
  expect '"power_sources": ["nvml_power_instant"]' default/metadata.json
  expect '"power_scopes": ["gpu"]' default/metadata.json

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
}

check_amdsmi() {
  trace default
  mean_power default 0 100
  expect '"power_sources": ["amdsmi_energy_counter"]' default/metadata.json
  expect '"power_scopes": ["gpu"]' default/metadata.json
  expect '"kokkos_backend": "HIP"' default/metadata.json

  trace gpu1 HIP_VISIBLE_DEVICES=1
  mean_power gpu1 1 200
  expect '"gpu_uuids": ["ababab01-0000-1000-80ab-abababababab"]' gpu1/metadata.json

  trace apu AMDSMI_STUB_APU=1
  expect '"power_scopes": ["apu"]' apu/metadata.json

  trace nohip HIP_STUB_NO_DEVICE=1
  readings nohip ''
  expect 'has no HIP device, no GPU is sampled' nohip.log

  trace nocounter AMDSMI_STUB_NO_COUNTER=1
  readings nocounter ''
  expect 'no energy counter for HIP device 0' nocounter.log
}

check_level_zero() {
  trace card0 ZE_AFFINITY_MASK=0
  mean_power card0 0 100
  expect '"power_sources": ["level_zero_energy_counter"]' card0/metadata.json
  expect '"power_scopes": ["gpu"]' card0/metadata.json
  expect '"kokkos_backend": "SYCL"' card0/metadata.json

  trace card1 ZE_AFFINITY_MASK=1
  mean_power card1 1 200
  expect '"gpu_uuids": ["0f0e0d0c-0b0a-0908-0706-0504030201a1"]' card1/metadata.json

  # Inside a SYCL process, the card is numbered among the visible ones.
  trace sycl ZE_AFFINITY_MASK=1 ZES_ENABLE_SYSMAN=1
  mean_power sycl 0 200
  expect '"gpu_uuids": ["0f0e0d0c-0b0a-0908-0706-0504030201a1"]' sycl/metadata.json

  trace twocards
  readings twocards ''
  expect 'can use 2 GPUs, no GPU is sampled. Set ZE_AFFINITY_MASK' twocards.log

  trace nogpu ZE_STUB_NO_DEVICE=1
  readings nogpu ''
  expect 'finds no GPU, no GPU is sampled' nogpu.log

  trace nopower ZE_AFFINITY_MASK=0 ZES_STUB_NO_POWER=1
  readings nopower ''
  expect 'no energy counter for this GPU' nopower.log
}

"check_$backend" || failed=1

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
