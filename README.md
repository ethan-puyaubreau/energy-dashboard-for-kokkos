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
│ Reduction                                   ┆ USER_REGION     ┆ 1     ┆ 4.000        ┆ 1082.61         ┆ 18.99           ┆ 270.6         ┆ 0.9%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ reduce                                      ┆ PARALLEL_REDUCE ┆ 8660  ┆ 3.930        ┆ 1063.62         ┆ 1063.62         ┆ 270.6         ┆ 49.3%  │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ MatVec                                      ┆ USER_REGION     ┆ 1     ┆ 4.000        ┆ 839.08          ┆ 12.37           ┆ 209.8         ┆ 0.6%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ matvec                                      ┆ PARALLEL_FOR    ┆ 8217  ┆ 3.941        ┆ 826.72          ┆ 826.72          ┆ 209.8         ┆ 38.3%  │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ daxpy                                       ┆ PARALLEL_FOR    ┆ 39882 ┆ 1.835        ┆ 215.53          ┆ 215.53          ┆ 117.5         ┆ 10.0%  │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ Idle (outside events)                       ┆ -               ┆ -     ┆ 0.177        ┆ 20.83           ┆ 20.83           ┆ 117.9         ┆ 1.0%   │
├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┼╌╌╌╌╌╌╌╌┤
│ Total Trace                                 ┆ -               ┆ -     ┆ 10.014       ┆ 2158.32         ┆ 2158.32         ┆ 215.5         ┆ 100.0% │
└─────────────────────────────────────────────┴─────────────────┴───────┴──────────────┴─────────────────┴─────────────────┴───────────────┴────────┘
  GPU 0: 2158.32 J, 215.5 W avg

  Note: 99.9% of events are shorter than 100 ms (sampling every 20.4 ms, NVML refresh about 100 ms), their power is interpolated between readings rather than measured.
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

### Recording regions only

A GPU runs kernels in the background. To time one kernel, Kokkos has to wait for the GPU
before and after it: this wait is a fence. By default, Kokkos fences around every kernel
when the connector is loaded. This slows down programs that launch many short kernels.

Set `KOKKOS_TOOLS_REGION_DEPTH` to fence and record only regions:

```bash
KOKKOS_TOOLS_REGION_DEPTH=2 energy-dashboard-for-kokkos run --lib /path/to/libenergy_dashboard_connector.so -- ./my_app
```

A number keeps that many levels of nested regions: 1 keeps the outermost regions, 2 adds the
regions directly inside them. `all` keeps every region. Each thread counts its own levels.
This mode needs Kokkos 3.4 or newer and a program that opens regions
(`Kokkos::Profiling::pushRegion`).

The report then has no rows and no call counts for kernels, deep copies and deeper regions.
Their time and energy count in the "Energy Self" of the region around them, or in the "Idle"
row when no region is open. Every row left is measured between two fences. The limits below
still apply.

Time and energy added by the connector to a fixed number of kernels, on an A100 SXM4 with
Kokkos 5.2.2 (medians of 4 runs, energy from the NVML counter):

| Kernels | Time per kernel without the connector | Fences around kernels | Fences at regions |
| :--- | :--- | :--- | :--- |
| 1,200,000 | 4.2 us | +268% time, +166% energy | +4% time, +3% energy |
| 240,000 | 19 us | +61% time, +30% energy | 0% time, 0% energy |
| 5,000 | 0.9 ms | +1.5% time, +2% energy | 0% time, 0% energy |

Libraries open regions too, and each recorded one adds two fences. The MueLu solver of
Trilinos opens thousands of them. Plain conjugate gradient on 160^3 unknowns takes 14% longer
than without the connector with fences around kernels, 10% longer with fences at every
region, and 0.4% longer with a depth of 2 (A100, medians of 5 runs).

The figures for fences at regions come from a development version of this mode that placed the
same fences and also recorded the kernels and the deeper regions.

### Limits

- The connector reads instant power when the driver provides it. Otherwise it reads
  `nvmlDeviceGetPowerUsage`, which is a 1 s average on Ampere (except A100) and newer GPUs:
  energy then moves from a region to the next one, even when both last 1 s. Versions 0.3.0
  and 0.4.0 of the connector always use that call, and the RTX 3080 Ti trace in
  [`examples/`](examples) was recorded that way. `power_sources` in `metadata.json` names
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
  too, and the report has no note for them. On an A100 that alternates load and sleep of
  equal length (6 runs), the power of the load regions reads 2% below its settled level for
  3 s regions, 6% below for 1 s and 16% below for 300 ms. At 100 ms the load regions read
  less power than the sleep regions.
- On an RTX 3080 Ti (driver 610.88), reading instant power every 20 ms makes the NVML
  energy counter lose energy. Do not read that counter with another tool during a run.
- Overlapping blocks share energy equally because a device reports a single power
  value. With the default Kokkos global fencing, kernels do not overlap and this
  rule never applies.

Other tools read GPU power or energy, and some fit your case better (AMD or Intel GPUs, large
MPI runs, code without Kokkos). See [how this tool compares to others](docs/comparison.md).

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
