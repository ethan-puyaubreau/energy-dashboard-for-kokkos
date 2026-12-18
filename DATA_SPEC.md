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
| `device_id` | `uint32` | Device index (index of the GPU in `nvidia-smi`, `amd-smi` or `xpu-smi`, or CPU socket id) |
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
| `power_sources` | `string[]` | (Optional) Reading used for each GPU sampled: `nvml_power_instant`, `nvml_power_usage`, `amdsmi_energy_counter` or `level_zero_energy_counter` |
| `power_scopes` | `string[]` | (Optional) What each reading covers, in the same order: `gpu` for the GPU alone, `apu` when the CPU cores of the same socket are included |
| `gpu_uuids` | `string[]` | (Optional) UUID of each GPU sampled, in the same order as `power_sources` |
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
  "power_scopes": ["gpu"],
  "gpu_uuids": ["GPU-2605bacc-e43f-44f3-a537-1d2a5bb5ab58"],
  "start_epoch_ns": 1723500000000000000,
  "mpi_rank": 0
}
```

`device_count` (number of GPUs sampled), `power_sources`, `power_scopes`, `gpu_uuids` and
`mpi_rank` (present only under MPI or Slurm) are written by the reference connector. The
analysis tool accepts them and does not use them. `kokkos_backend` is taken from the
`KOKKOS_BACKEND` environment variable when set; otherwise the connector reports `CUDA`,
`HIP` or `SYCL` if it samples a GPU.

The connector samples one GPU: the one behind the CUDA context that Kokkos has created when
it loads the tools, or the current HIP device. `device_id` is the index of that GPU in
`nvidia-smi`, `amd-smi` or `xpu-smi`. It can differ from the CUDA or HIP device number,
because variables such as `CUDA_VISIBLE_DEVICES` and `HIP_VISIBLE_DEVICES` renumber the devices.

SYCL has no C function that names the device in use. On Intel, the connector samples the card
that Level Zero shows to the process. If it shows several, the connector samples nothing: set
`ZE_AFFINITY_MASK` to one card per process. It does not check that the process uses the card.
Inside a SYCL process, Level Zero numbers only the visible cards, so `device_id` is 0. Use
`gpu_uuids` to identify the card.

- If the process has no CUDA context or HIP device (a Kokkos build without a GPU backend, for
  example), or if the vendor library cannot read the GPU, the connector prints a warning and
  samples nothing. `device_count` is 0, `power_samples.csv` holds only its header, and the analysis tool refuses the trace.
- If a process runs kernels on several GPUs, the connector samples only the first one. It
  prints a warning when a kernel starts on another GPU.

The connector picks the reading of each GPU once, at startup:

- `nvml_power_instant`: the NVML field `NVML_FI_DEV_POWER_INSTANT` (186), the current power
  of the GPU alone. On a Grace Hopper module, the CPU is not included. The connector uses
  it when the driver provides it. The field is in the NVML header from CUDA 12.2 on.
- `nvml_power_usage`: `nvmlDeviceGetPowerUsage`, the fallback. NVIDIA documents it as a 1 s
  average on Ampere and newer GPUs, and as instant power on older GPUs and on GA100 (A100).
- `amdsmi_energy_counter`: the energy counter of `amdsmi_get_energy_count`. Each sample is the
  energy between two readings divided by the time between them, and its timestamp is the middle
  of that interval. The connector converts the counter with the unit of the amdgpu driver,
  2^-16 J (15.259 uJ). `amdsmi_get_energy_count` returns that unit rounded to 15.3 uJ, which
  gives energies 0.27% higher. On an MI300A the counter covers the whole socket, CPU cores and
  memory included, and the scope is `apu`.
- `level_zero_energy_counter`: the energy counter of `zesPowerGetEnergyCounter` for the whole
  card, in microjoules, turned into samples the same way. On a card with two tiles it covers
  both.

Versions 0.3.0 and 0.4.0 of the connector do not write `power_sources` or `gpu_uuids`. They
always use `nvmlDeviceGetPowerUsage`, and they sample every GPU of the node.
