# Data Specification: energy-dashboard-for-kokkos Trace Format (v1)

This document formally specifies the input data format expected by `energy-dashboard-for-kokkos` (v0.1.0+).

## 1. Overview

An execution trace consists of a directory containing:
1. `events.csv`: Hierarchical Kokkos execution blocks (regions and kernels).
2. `power_samples.csv`: Periodic hardware telemetry samples (CPU/GPU power).
3. `metadata.json` (optional): Experiment and host environment metadata.

All timestamps are expressed as **64-bit unsigned integers in nanoseconds** (`uint64_t`), referencing UNIX epoch.

When the connector detects an MPI rank, the files are written to a `rank_<N>`
subdirectory of the output path. `energy-dashboard-for-kokkos` analyzes every rank subdirectory
it finds, one report per rank.

---

## 2. File Schemas

### 2.1 `events.csv`
Defines discrete application execution intervals.

| Column | Type | Description |
| :--- | :--- | :--- |
| `id` | `uint64` | Unique event identifier within the run |
| `parent_id` | `uint64` | Identifier of the enclosing region (0 if root event) |
| `name` | `string` | Label given to the region or kernel (e.g. `MatVec`, `cg_solver`) |
| `category` | `string` | Block category: `USER_REGION`, `PARALLEL_FOR`, `PARALLEL_REDUCE`, `PARALLEL_SCAN`, `DEEP_COPY` |
| `start_ns` | `uint64` | Start timestamp in nanoseconds since UNIX epoch |
| `end_ns` | `uint64` | End timestamp in nanoseconds since UNIX epoch |

Example:
```csv
id,parent_id,name,category,start_ns,end_ns
1,0,SolverStep,USER_REGION,1723500000000000000,1723500008000000000
2,1,MatVec,PARALLEL_FOR,1723500000100000000,1723500004100000000
3,1,Reduction,PARALLEL_REDUCE,1723500004200000000,1723500007900000000
```

Constraints:
- The file must contain at least one event.
- The rows can be in any order. The connector appends the events that have ended about once
  per second. If a signal stops the application, the blocks still open are missing, and a
  `parent_id` can then refer to a block that is not in the file.
- `end_ns` must be greater than or equal to `start_ns`.
- A child event is expected to lie within its parent. Events that overlap without
  being nested share the energy of the overlapping interval.

### 2.2 `power_samples.csv`
Defines the continuous physical telemetry collected by the asynchronous sampling daemon.

| Column | Type | Description |
| :--- | :--- | :--- |
| `timestamp_ns` | `uint64` | Measurement timestamp in nanoseconds since UNIX epoch |
| `domain` | `string` | Subsystem domain: `GPU`, `CPU_PKG`, `CPU_DRAM`, `NODE` |
| `device_id` | `uint32` | Device index (NVML index for a GPU, or CPU socket id) |
| `power_watts` | `float64` | Power in Watts, as the sensor reports it (see `power_sources` in 2.3 for the GPU readings) |
| `energy_joules`| `float64` | (Optional) Hardware cumulative energy counter in Joules. Accepted but ignored by the analysis, the reference connector leaves it empty |

Example:
```csv
timestamp_ns,domain,device_id,power_watts,energy_joules
1723500000000000000,GPU,0,250.0,
1723500001000000000,GPU,0,250.0,
1723500002000000000,GPU,0,300.0,
1723500003000000000,GPU,0,300.0,
1723500004000000000,GPU,0,200.0,
```

Constraints:
- The file must contain at least one sample.
- `power_watts` and `energy_joules` must be finite numbers.
- Samples are grouped into one series per `(domain, device_id)` pair and each series
  is integrated independently.

### 2.3 `metadata.json` (Optional)

| Field | Type | Description |
| :--- | :--- | :--- |
| `spec_version` | `string` | Version of this specification, `"1.0"` |
| `app_name` | `string` | (Optional) Executable name of the profiled application |
| `hostname` | `string` | (Optional) Host the application ran on |
| `kokkos_backend` | `string` | (Optional) Kokkos execution backend, for instance `CUDA` |
| `device_count` | `uint32` | (Optional) Number of GPUs the connector sampled |
| `power_sources` | `string[]` | (Optional) NVML reading used for each GPU sampled: `nvml_power_instant` or `nvml_power_usage` |
| `gpu_uuids` | `string[]` | (Optional) UUID of each GPU sampled, in the same order as `power_sources` |
| `fences` | `string` | (Optional) Where the run waited for the GPU: `kernels` (around every kernel and region) or `regions` (at the boundaries of the recorded regions only) |
| `region_depth` | `uint64` | (Optional) Deepest region recorded, 1 for the outermost ones. Present only when `fences` is `regions` and a limit was set |
| `start_epoch_ns` | `uint64` | (Optional) Connector start timestamp in nanoseconds since UNIX epoch |
| `mpi_rank` | `uint32` | (Optional) MPI rank of the process, present only when the connector detects one |

Unknown fields are ignored.

Example:
```json
{
  "spec_version": "1.0",
  "app_name": "energy_bench",
  "hostname": "compute-node-42",
  "kokkos_backend": "CUDA",
  "device_count": 1,
  "power_sources": ["nvml_power_instant"],
  "gpu_uuids": ["GPU-2605bacc-e43f-44f3-a537-1d2a5bb5ab58"],
  "fences": "kernels",
  "start_epoch_ns": 1723500000000000000,
  "mpi_rank": 0
}
```

`device_count` (number of GPUs sampled), `power_sources`, `gpu_uuids` and `mpi_rank`
(present only under MPI or Slurm) are written by the reference connector. The analysis tool
accepts them and does not use them. `kokkos_backend` is taken from the `KOKKOS_BACKEND`
environment variable when set; otherwise the connector reports `CUDA` if it samples a GPU.

The connector samples one GPU: the one behind the CUDA context that Kokkos has created when
it loads the tools. `device_id` is the index of that GPU in `nvidia-smi`. It can differ from
the CUDA device number, because `CUDA_VISIBLE_DEVICES` renumbers the devices.

- If the process has no CUDA context (a Kokkos build without CUDA, for example), or if NVML
  does not know the GPU, the connector prints a warning and samples nothing. `device_count`
  is 0, `power_samples.csv` holds only its header, and the analysis tool refuses the trace.
- If a process runs kernels on several GPUs, the connector samples only the first one. It
  prints a warning when a kernel starts on another GPU.

`fences` is `regions` when `KOKKOS_TOOLS_REGION_DEPTH` is set to `all` or to a number from 1,
and Kokkos (3.4 or newer) lets the connector place the fences. `events.csv` then holds only
`USER_REGION` events, down to `region_depth` when it is present. Kernels, deep copies and
deeper regions are not in the trace: their time and energy count in the region around them.
A trace without `fences` comes from a connector that always waits around every kernel.

The connector picks the reading of each GPU once, at startup:

- `nvml_power_instant`: the NVML field `NVML_FI_DEV_POWER_INSTANT` (186), the current power
  of the GPU alone. On a Grace Hopper module, the CPU is not included. The connector uses
  it when the driver provides it. The field is in the NVML header from CUDA 12.2 on.
- `nvml_power_usage`: `nvmlDeviceGetPowerUsage`, the fallback. NVIDIA documents it as a 1 s
  average on Ampere and newer GPUs, and as instant power on older GPUs and on GA100 (A100).

Versions 0.3.0 and 0.4.0 of the connector do not write `power_sources` or `gpu_uuids`. They
always use `nvmlDeviceGetPowerUsage`, and they sample every GPU of the node.
