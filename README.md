# energy-dashboard-for-kokkos

[![CI](https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/actions/workflows/ci.yml/badge.svg)](https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/actions/workflows/ci.yml)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.22943410.svg)](https://doi.org/10.5281/zenodo.22943410)

Attributes measured GPU energy to the regions and kernels of a Kokkos application.

`energy-dashboard-for-kokkos` provides attribution of electrical energy (Joules) and average power (Watts) to Kokkos execution blocks (`UserRegion`, `parallel_for`, `parallel_reduce`, `parallel_scan`, and memory movements).

> **Note on Kokkos Trademark & Affiliation:**
> `energy-dashboard-for-kokkos` is an independent analysis tool. It is not an official project of the Kokkos ecosystem nor endorsed by the Linux Foundation.

## Features

- **Single binary:** no daemon, no container, runs unprivileged on a compute node.
- **Hierarchical attribution:** energy of each region and kernel, inclusive and exclusive, by trapezoidal integration of the power trace (see Limits for what that can and cannot resolve).
- **Console report:** a summary table on stdout, readable in a Slurm job log.
- **Perfetto timeline:** an interactive `trace.json` for [ui.perfetto.dev](https://ui.perfetto.dev).
- **HTML report:** a self-contained `report.html` with embedded Plotly charts, readable without network access.
- **Run mode:** launch an application and profile it in one command.

---

## Requirements

Energy is measured on **NVIDIA GPUs only**. CPU packages, DRAM and other
accelerators are not sampled by the connector.

### Analysis tool (`energy-dashboard-for-kokkos`)

- Prebuilt release binary: Linux x86_64, statically linked, no runtime dependency.
- Build from source: Rust 1.88 or newer. The `analyze` command runs on any platform
  supported by Rust, the `run` command needs a platform where the connector runs.

### Profiling connector (`libenergy_dashboard_connector.so`)

- Linux x86_64, native or WSL2.
- NVIDIA driver providing NVML (`libnvidia-ml.so`, installed with the driver). Power
  readings do not require root privileges.
- CMake 3.18 or newer and the CUDA toolkit, which provides NVML (`find_package(CUDAToolkit)`).
- GCC 10 or newer, or any compiler supporting `-std=c++20`.
- Kokkos built with Kokkos Tools support, which is enabled by default.

### Benchmark application (optional)

- CMake 3.16 or newer.
- Kokkos installed with the CUDA backend (`Kokkos_ENABLE_CUDA=ON`) and the
  `Kokkos_ARCH_*` option matching the GPU.
- On WSL2, the WSL-Ubuntu CUDA toolkit, not the generic Linux one which ships its own
  driver.

### Tested configuration

| GPU | What was tested |
| :--- | :--- |
| NVIDIA GeForce RTX 3080 Ti (Ampere) | Connector and analysis, Ubuntu on WSL2, Kokkos 5.2.2 CUDA backend |
| NVIDIA A100 SXM4 (Ampere) | Connector, driver 610.43, Kokkos 5.2.2 CUDA backend |
| NVIDIA H100 PCIe (Hopper) | Analysis of the 128 ArborX DBSCAN runs traced in 2025 and [published with the SMC 2025 poster](https://github.com/ethan-puyaubreau/smc2025-gpu-energy-poster#data-and-reproduction), converted to this format; one run is a regression test |

---

## Quick start

No GPU at hand? The [tutorial](docs/tutorial.md) analyzes a real H100 trace shipped in
[`examples/`](examples), from the terminal table to the Perfetto timeline.

### 1. Install

Download the static Linux x86_64 binary from the
[releases page](https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/releases),
check its checksum and extract it:

```bash
sha256sum -c energy-dashboard-for-kokkos-v0.4.0-x86_64-unknown-linux-musl.tar.gz.sha256
tar xzf energy-dashboard-for-kokkos-v0.4.0-x86_64-unknown-linux-musl.tar.gz
```

Or build from source:

```bash
cargo build --release
```

The resulting standalone binary is located at `target/release/energy-dashboard-for-kokkos`.

### 2. Generate a trace with the profiling connector

The KokkosP connector is in [`connector/`](connector): a single C++ file whose only
dependency is NVML. It writes the trace format described in [DATA_SPEC.md](DATA_SPEC.md).
CI builds it against an NVML stub, traces a simulated Kokkos run with it and analyzes the
result. The upstream pull requests
([#299](https://github.com/kokkos/kokkos-tools/pull/299),
[#301](https://github.com/kokkos/kokkos-tools/pull/301)) carry the earlier 2025 connector.

Build it with CMake (needs the CUDA toolkit for NVML):
```bash
cmake -S connector -B build-connector -DCMAKE_BUILD_TYPE=Release
cmake --build build-connector
# -> build-connector/libenergy_dashboard_connector.so
```

Traces written by the 2025 version of the connector, such as the ones published with the
[SMC 2025 poster](https://github.com/ethan-puyaubreau/smc2025-gpu-energy-poster#data-and-reproduction),
use an older CSV layout. Convert them with `analysis/to_trace_v1.py` from that repository, then
analyze the output directory as below.

### 3. Usage modes

#### Mode A: Direct Runner (Recommended)

Run and analyze your Kokkos application in a single step:

```bash
energy-dashboard-for-kokkos run --lib /path/to/libenergy_dashboard_connector.so --report report.html --perfetto trace.json -- ./my_app [args...]
```

The raw trace is written to a temporary directory and removed on exit. Pass
`--keep-trace <DIR>` to keep the CSV files for a later `analyze`. `run` refuses a
directory that already holds a trace, so that old files do not mix with new ones. The
exit code of the application is forwarded, so batch jobs still see its failures.

`run` checks that it can write the `--report` and `--perfetto` files before it starts the
application. If the analysis fails after the run, `run` prints the error, keeps the trace,
prints its path, and still returns the exit code of the application.

#### Mode B: Post-Mortem Analysis

If the application was run independently:

```bash
# 1. Run with standard KokkosP environment variables
export KOKKOS_TOOLS_LIBS=/path/to/libenergy_dashboard_connector.so
export KOKKOS_TOOLS_OUTPUT_PATH=./my_trace
./my_app

# 2. Analyze the resulting directory
energy-dashboard-for-kokkos analyze ./my_trace --report report.html --perfetto trace.json
```

Output example (rows below 0.1% trimmed):

```text
  energy-dashboard-for-kokkos - App: energy_bench (Host: wsl-rtx3080ti, Backend: CUDA)
┌─────────────────────────────────────────────┬─────────────────┬───────┬──────────────┬─────────────────┬─────────────────┬───────────────┬────────┐
│ Block / Kernel                              ┆ Category        ┆ Calls ┆ Duration (s) ┆ Energy Incl (J) ┆ Energy Self (J) ┆ Avg Power (W) ┆ % Self │
╞═════════════════════════════════════════════╪═════════════════╪═══════╪══════════════╪═════════════════╪═════════════════╪═══════════════╪════════╡
│ Reduction                                   ┆ USER_REGION     ┆ 1     ┆ 4.000        ┆ 1212.94         ┆ 8.16            ┆ 303.2         ┆ 0.3%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ reduce                                      ┆ PARALLEL_REDUCE ┆ 10999 ┆ 3.973        ┆ 1204.77         ┆ 1204.77         ┆ 303.2         ┆ 50.4%  │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ MatVec                                      ┆ USER_REGION     ┆ 1     ┆ 4.000        ┆ 944.20          ┆ 7.00            ┆ 236.0         ┆ 0.3%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ matvec                                      ┆ PARALLEL_FOR    ┆ 9586  ┆ 3.971        ┆ 937.19          ┆ 937.19          ┆ 236.0         ┆ 39.2%  │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ daxpy                                       ┆ PARALLEL_FOR    ┆ 47891 ┆ 1.896        ┆ 218.26          ┆ 218.26          ┆ 115.1         ┆ 9.1%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ Idle (outside events)                       ┆ -               ┆ -     ┆ 0.118        ┆ 13.48           ┆ 13.48           ┆ 114.6         ┆ 0.6%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ Total Trace                                 ┆ -               ┆ -     ┆ 10.016       ┆ 2389.12         ┆ 2389.12         ┆ 238.5         ┆ 100.0% │
└─────────────────────────────────────────────┴─────────────────┴───────┴──────────────┴─────────────────┴─────────────────┴───────────────┴────────┘
  GPU 0: 2389.12 J, 238.5 W avg

  Note: 99.9% of events are shorter than 100 ms (sampling every 20.0 ms, NVML refresh about 100 ms), their power is interpolated between readings rather than measured.
```

---

## Reading the report

- **Energy Incl** is the energy spent while a block was active, children included.
  When a block is nested in a block with the same name and category (a recursive
  function), only the outer one counts in **Duration** and **Energy Incl**.
- **Energy Self** is the energy spent in the block itself, children excluded. The
  `% Self` column is based on it, so percentages sum to 100% with the idle row.
- **Idle (outside events)** is the energy measured while no instrumented block was
  running, including before the first and after the last event.
- **Avg Power** is the inclusive energy divided by the block duration.
- The lines under the table give the energy of each measured device. The table
  sums all of them.
- A final note appears when events are shorter than the power readings resolve (the
  sampling period or the NVML refresh, whichever is longer), with the share of such
  events. See Limits below.
- Another note appears when events overlap a gap in the power readings. A gap is more than
  five sampling periods in a row without a reading, on any device. With the 20 ms period
  of the connector, that is more than 100 ms. The time before the first reading and after
  the last one counts too. If a device has a single reading, the whole run is a gap. The
  energy of these events is estimated from the nearest readings.

### Attribution rules

- Each power series (one per domain and device) is integrated on its own with the
  trapezoidal rule, then the series are summed.
- Power is linearly interpolated at block boundaries.
- Sampled power is the only reference, so one method applies to every device; hardware
  cumulative energy counters are ignored.
- Blocks that overlap without being nested, such as concurrent kernels, share the
  energy of the overlapping interval equally.

### Multi-rank traces

Under MPI or Slurm the connector writes one `rank_<N>` subdirectory per rank.
`analyze` and `run` detect them and print one report per rank, in rank order.
Exports are written once per rank with the rank appended to the file name, for
instance `--report report.html` produces `report_rank_0.html`, `report_rank_1.html`.

Each rank samples only the GPU it uses. When every rank has its own GPU, you can add up the
energies of the ranks. When two ranks share a GPU, both report the energy of the whole GPU:
do not add them. `gpu_uuids` in `metadata.json` tells which GPU a rank used.

### Limits

- The connector reads instant power when the driver provides it. Otherwise it reads
  `nvmlDeviceGetPowerUsage`, which is a 1 s average on Ampere (except A100) and newer GPUs:
  energy then moves from a region to the next one, even when both last 1 s. Versions 0.3.0
  and 0.4.0 of the connector always use that call. `power_sources` in `metadata.json` names
  the reading used.
- The connector samples one GPU per process: the one Kokkos uses. Another program running on
  the same GPU is counted too. Versions 0.3.0 and 0.4.0 sample every GPU of the node, and the
  report adds them all.
- The connector samples power every 20 ms, but NVML itself refreshes the power
  reading only about every 100 ms, from the last 25 ms of each interval. Those figures
  were measured on A100 and H100 GPUs (Yang, Adamek and Armour, SC24). Other GPUs refresh
  differently (about every 20 ms on a Quadro GV100), but the 100 ms floor is applied to
  every GPU trace. Kernels shorter than that are not measured individually: their power is
  interpolated between samples, and summing many launches only helps when they do not recur
  at the same phase as the sensor window. The report prints the share of events shorter
  than about 100 ms so this is never silent.
- The reading also arrives about 100 ms late, so regions longer than 100 ms are affected
  too, and the report has no note for them. On an A100 that alternates load and near rest for
  the same length of time (medians of 4 runs), the power of the load regions reads 4% below its
  settled level for 3 s regions, 7% below for 1 s and 23% below for 300 ms. At 100 ms the load
  regions read less power than the others. [How short can a block be?](#how-short-can-a-block-be)
  gives the figures for an A100, an H100 PCIe and an RTX 3080 Ti, from 1 ms to 10 s.
- On an RTX 3080 Ti (driver 610.88), reading instant power every 20 ms makes the NVML
  energy counter lose energy. Do not read that counter with another tool during a run.
- Overlapping blocks share energy equally because a device reports a single power
  value. With the default Kokkos global fencing, kernels do not overlap and this
  rule never applies.

[How far can you trust the results?](docs/validation.md) gives the measured errors, what is not
validated, and how to run the tests again.

Other tools read GPU power or energy, and some fit your case better (AMD or Intel GPUs, large
MPI runs, code without Kokkos). See [how this tool compares to others](docs/comparison.md).

---

## How short can a block be?

`benchmark/duration_sweep.cpp` measures how well the report tells two blocks apart. It
alternates a hot and a cold block of the same length D:

- hot: `parallel_reduce` over 32M doubles, again and again;
- cold: a small `daxpy` (N = 4096), then 0.5 ms of sleep on the host, again and again.

Each workload also runs alone for 30 s before and after the sweep. The mean of the two is
the reference power of that workload. It comes from the same NVML sensor, once the power is
steady: no external power meter was used.

**Separation** is the hot power minus the cold power in the report, divided by the same
difference between the references. At 1, the report fully tells the blocks apart. At 0,
both blocks read the same power. Below 0, the cold block reads more power than the hot one.

### On an RTX 3080 Ti

| Phase length D | Separation | Hot error (%) | Cold error (%) |
| ---: | ---: | ---: | ---: |
| 1 ms | 0.00 (0.00 to 0.00) | -38.6 (-42.7 to -31.3) | 61.9 (53.6 to 83.0) |
| 3 ms | 0.00 (0.00 to 0.00) | -27.0 (-27.9 to -25.9) | 93.4 (91.8 to 97.3) |
| 10 ms | 0.00 (0.00 to 0.00) | -28.0 (-30.3 to -26.1) | 90.8 (85.4 to 96.8) |
| 30 ms | -0.01 (-0.01 to -0.01) | -28.3 (-32.1 to -26.3) | 91.4 (82.3 to 98.5) |
| 100 ms | -0.18 (-0.28 to -0.16) | -41.8 (-48.8 to -32.1) | 89.9 (59.7 to 119.2) |
| 300 ms | 0.26 (0.25 to 0.28) | -19.5 (-22.5 to -16.4) | 70.1 (64.0 to 75.3) |
| 1000 ms | 0.62 (0.56 to 0.68) | -8.1 (-12.8 to -3.9) | 40.8 (38.7 to 43.5) |
| 3000 ms | 0.75 (0.68 to 0.84) | -7.5 (-12.1 to -1.5) | 21.8 (20.6 to 22.7) |
| 10000 ms | 0.91 (0.71 to 0.94) | -3.0 (-15.8 to -1.4) | 6.7 (6.0 to 7.2) |

Each cell is the median of 4 runs, then the lowest and highest run. The error compares a
block with its reference. Setup: RTX 3080 Ti that also drives a Windows desktop, driver
610.88, WSL2, CUDA 13.2, Kokkos 5.2.2. The references are 302 to 311 W (hot) and
115 to 116 W (cold). A block runs over D by at most one launch, so the 1 ms blocks last about
1.1 to 1.2 ms (hot) and 1.3 to 1.4 ms (cold).

What this means on that GPU:

- Up to 30 ms, two blocks that alternate read the same power. The report cannot say which
  one spends more.
- At 100 ms, the order is wrong: the cold block reads more power than the hot one.
- At 1 s, the report shows about 60% of the real difference, and at 10 s about 90%.

Two things cause the error:

- The reading is late. It crosses the middle of a step (215 W) about 0.1 s after the step
  (medians of 101 to 137 ms over the 4 runs). This delay alone gives a separation of about
  0.9 at 3 s.
- The GPU itself is slow to settle. After a hot block, it draws about 147 W for 2 s before
  it drops to 116 W. A cold block of 1 s therefore never reaches its reference, and part of
  its error is power that the GPU really draws.

The hot reference changed by -1.5%, -6.6%, +2.6% and -1.0% between the start and the end of
the 4 runs, and the cold one by less than 1%. Treat a smaller error as unresolved. In the run
at -6.6%, the hot workload itself slowed down: as few as 1,544 launches per second in a 10 s
block, against 2,300 to 2,700 in the other runs. The likely cause is another program on the same
computer. That run gives the worst hot error at 10 s (-15.8%).

The 4 runs are runs 1, 2, 3 and 5. Run 4 is left out: another program took about 11 GB of GPU memory during it, and the hot
reference was only 10% above the cold one. A run needs at least 25%.

The 4 runs used a connector that sampled every GPU of the computer (there is only one). Run 6
used the current connector, which samples only the GPU of the process. It gives a
separation of 0.66 at 1 s, 0.81 at 3 s and 0.94 at 10 s. It is not in the table above.

The tables of the 6 runs and the CSV file of the 4 runs are in
[`benchmark/results/rtx3080ti`](benchmark/results/rtx3080ti).

### On an A100

| Phase length D | Separation | Hot error (%) | Cold error (%) |
| ---: | ---: | ---: | ---: |
| 1 ms | 0.00 (0.00 to 0.00) | -28.7 (-28.8 to -28.7) | 123.9 (123.6 to 124.0) |
| 3 ms | 0.00 (0.00 to 0.00) | -31.4 (-31.5 to -31.4) | 115.3 (115.2 to 115.3) |
| 10 ms | 0.00 (0.00 to 0.00) | -30.7 (-30.8 to -30.5) | 117.6 (117.4 to 118.2) |
| 30 ms | 0.00 (0.00 to 0.01) | -30.8 (-32.9 to -29.5) | 117.1 (110.8 to 119.8) |
| 100 ms | -0.31 (-0.60 to -0.05) | -40.6 (-52.1 to -32.0) | 152.1 (125.2 to 178.2) |
| 300 ms | 0.21 (0.20 to 0.25) | -23.3 (-23.4 to -22.0) | 96.2 (90.7 to 97.7) |
| 1000 ms | 0.68 (0.65 to 0.68) | -7.1 (-8.2 to -6.8) | 46.7 (46.4 to 49.1) |
| 3000 ms | 0.83 (0.82 to 0.84) | -3.7 (-4.4 to -3.6) | 24.4 (23.6 to 24.5) |
| 10000 ms | 0.95 (0.95 to 0.95) | -0.9 (-1.1 to -0.8) | 7.4 (7.2 to 7.7) |

Each cell is the median of 4 runs, then the lowest and highest run. Setup: one A100 SXM4 40 GB
of a shared node (GPU 2), driver 610.43, CUDA 12.9, Kokkos 5.2.2, current connector. A check every
second found no other compute process on the GPU. The references are 184 W (hot) and 59 W (cold).
Between the start and the end of a run, the hot reference changed by -0.7% to -0.8%, and the
cold one by 0.0% to -0.4%.

- The order of the two blocks is right from 300 ms, but at 300 ms the report shows only about
  20% of the real difference.
- A hot block needs 3 s to read within 5% of its reference, and 10 s to read within about 1%.
- The reading crosses the middle of a step (122 W) 94 to 175 ms after the step (medians of the
  4 runs). It changes every 100 ms.
- After a hot block, the GPU stays at 1410 MHz and draws about 74 W for almost 2 s. It then
  drops to 1095 MHz and 59 W. Part of the cold error is therefore power that the GPU really
  draws.

The tables of the 4 runs and their CSV file are in
[`benchmark/results/a100`](benchmark/results/a100).

### On an H100

| Phase length D | Separation | Hot error (%) | Cold error (%) |
| ---: | ---: | ---: | ---: |
| 1 ms | 0.00 (0.00 to 0.00) | -30.9 (-31.1 to -30.2) | 69.5 (69.3 to 70.9) |
| 3 ms | 0.00 (0.00 to 0.00) | -31.6 (-31.9 to -31.2) | 68.1 (67.4 to 68.4) |
| 10 ms | 0.00 (0.00 to 0.00) | -30.6 (-30.8 to -29.8) | 70.6 (70.3 to 71.8) |
| 30 ms | -0.04 (-0.05 to -0.01) | -30.9 (-31.6 to -30.6) | 74.5 (72.0 to 75.3) |
| 100 ms | -0.34 (-0.80 to 0.13) | -39.9 (-54.0 to -26.0) | 96.8 (62.9 to 129.9) |
| 300 ms | 0.51 (0.30 to 0.60) | -15.1 (-21.3 to -12.1) | 34.6 (28.4 to 49.3) |
| 1000 ms | 0.82 (0.78 to 0.86) | -6.1 (-7.1 to -4.9) | 11.3 (8.3 to 15.0) |
| 3000 ms | 0.93 (0.91 to 0.93) | -2.9 (-3.6 to -2.6) | 4.1 (3.4 to 4.3) |
| 10000 ms | 0.95 (0.95 to 0.95) | -2.8 (-2.9 to -2.2) | 1.1 (0.8 to 1.4) |

Each cell is the median of 3 runs, then the lowest and highest run. Setup: one H100 PCIe of a
shared node, driver 595.58, CUDA 12.9, Kokkos 5.2.2, current connector. A check every second
found no other compute process on the GPU, which stayed at 1755 MHz under load. The references
are 250 to 254 W (hot) and 102 to 103 W (cold). Between the start and the end of a run, the hot
reference fell by 2.2% to 3.2% and the cold one by 0.8% to 2.5%. Treat a smaller error as
unresolved.

- At 100 ms, the order of the two blocks is wrong in 2 of the 3 runs. From 300 ms, it is right
  in every run.
- The report shows about 50% of the real difference at 300 ms, 80% at 1 s, and 95% at 10 s.
- A hot block reads about 6% low at 1 s and 3% low from 3 s.
- The cold error is smaller than on the A100: 11% at 1 s and 4% at 3 s, against 47% and 24%.

A second H100 PCIe, in another node, gives a smaller separation from 1 s in its only run: 0.75 at 1 s,
0.81 at 3 s and 0.88 at 10 s. It is not in the table above. The cause is not known.

The tables of the 4 runs (run 4 is the second card) and their CSV file are in
[`benchmark/results/h100`](benchmark/results/h100).

### On your GPU

The sweep takes about 12 minutes, with nothing else on the GPU. Build the connector as shown
above, then:

```bash
KOKKOS_DIR=/path/to/lib/cmake/Kokkos benchmark/build.sh

export KOKKOS_TOOLS_LIBS=$PWD/build-connector/libenergy_dashboard_connector.so
export KOKKOS_TOOLS_OUTPUT_PATH=$PWD/sweep_1
benchmark/build/duration_sweep

energy-dashboard-for-kokkos analyze sweep_1 > sweep_1.txt
python3 benchmark/sweep_report.py sweep_1 sweep_1.txt --gpu "RTX 3080 Ti" --run 1 --csv sweep.csv
python3 benchmark/sweep_report.py --summarize sweep.csv
```

On WSL2, put `/usr/lib/wsl/lib` in `LD_LIBRARY_PATH` first: NVML is only found there. A trace
takes about 110 MB.

---

## Visualizing traces

### 1. Interactive Perfetto timeline
Pass `--perfetto trace.json` and open [ui.perfetto.dev](https://ui.perfetto.dev). Drag-and-drop the JSON file to navigate slices with `W`, `A`, `S`, `D`. Nested blocks are stacked on a single track. Blocks that overlap without being nested are moved to an extra track, and each device gets its own power counter.

### 2. Standalone HTML report
Pass `--report report.html` and open the generated file directly in any web browser.

The [tutorial](docs/tutorial.md#8-see-the-run-on-a-timeline) shows both on a real run.

---

## Data specification

See [DATA_SPEC.md](DATA_SPEC.md) for complete details on the underlying `events.csv`, `power_samples.csv`, and `metadata.json` schemas.

---

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for the development setup, conventions and
release process.

## Citing

If this tool supports published work, please cite it with its DOI,
[10.5281/zenodo.22943410](https://doi.org/10.5281/zenodo.22943410) (all versions, archived on Zenodo), or with
the metadata in [CITATION.cff](CITATION.cff) (GitHub shows it under "Cite this repository"). The
measurement limits and the DBSCAN case study are described in the
[SMC 2025 poster](https://ethan-puyaubreau.github.io/smc2025-gpu-energy-poster/).
