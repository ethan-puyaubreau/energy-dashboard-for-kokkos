# How this tool compares to others

Several tools read GPU power or energy. This page says what each one does, and when to pick
another tool over `energy-dashboard-for-kokkos`. It was checked in December 2026 against the
documentation and source code linked below. Nothing here was benchmarked: no tool on this
page was run for the comparison.

## What this tool does today

It loads a connector into a Kokkos application, reads the GPU it uses every 20 ms, and
records when each Kokkos region and kernel starts and ends. After the run, it works out the
energy of each one.

Its limits:

- It reads NVIDIA, AMD and Intel GPUs only. Intel support is experimental.
- It computes energy from power samples. On AMD and Intel GPUs the connector derives these
  samples from the energy counter. On NVIDIA GPUs it does not read the counter.
- NVML refreshes its power reading about every 100 ms on A100 and H100 GPUs, so the energy of
  a shorter kernel is interpolated. See [Limits](../README.md#limits).
- No full validation of its results is published yet. The power reading arrives about 100 ms
  late, so regions longer than 100 ms can be wrong too. On an A100, the power of a 300 ms
  region reads 16% low. See [Limits](../README.md#limits).

## Summary

"Kokkos names" means that the tool can read the names of Kokkos regions or kernels without
changes to your code. "Energy per region" means that the tool itself gives Joules for a named
part of your program.

| Tool | GPU vendors (power or energy) | Kokkos names | Energy per region | Output |
| :--- | :--- | :--- | :--- | :--- |
| This tool | NVIDIA, AMD, Intel | Regions and kernels | Yes, from power samples, or the energy counter on AMD and Intel | Table, HTML report, Perfetto trace |
| [PAPI with its Kokkos connector](#papi) | NVIDIA, AMD | Regions and kernels | Yes, from the energy counter | JSON |
| [Variorum connector in Kokkos Tools](#variorum-and-its-kokkos-connector) | Those Variorum supports | Kernels | Yes, from two power readings | Text file |
| [Score-P](#score-p) | NVIDIA, AMD, through plugins | Regions and kernels | With extra steps | Profile, OTF2 trace |
| [Caliper](#caliper) | Through Variorum | Regions and kernels | No, power only | Caliper reports and files |
| [APEX](#apex-and-tau) | NVIDIA, AMD | Regions and kernels | No, power for the whole run | Text, CSV, traces |
| [LIKWID](#likwid) | NVIDIA, AMD | No | Yes on NVIDIA, regions marked by hand | Table, CSV |
| [ROCm Systems Profiler](#amd-rocprof-tools) | AMD | Regions and kernels | No, power on a timeline | Trace, profile |
| [Nsight Systems](#nsight-systems) | NVIDIA | Through the NVTX connector | No, power on a timeline | Timeline |
| [GEOPM](#geopm) | NVIDIA, Intel | No | Yes, regions marked by hand | Report, trace |
| [Zeus](#zeus-and-codecarbon) | NVIDIA, AMD, Apple, Jetson | No | Yes, Python code | Python objects |
| [CodeCarbon](#zeus-and-codecarbon) | NVIDIA, AMD | No | Yes, Python tasks | CSV and others, with CO2 |

## Which one to use

- **AMD GPUs:** use Score-P with PAPI, or PAPI with its Kokkos connector. This tool cannot
  read them.
- **Intel GPUs:** look at GEOPM. This tool cannot read them.
- **NVIDIA, regions longer than about 100 ms, and you already use PAPI:** use PAPI. It reads
  the energy counter of the GPU directly.
- **Large MPI runs, or energy next to MPI and OpenMP activity:** use Score-P. This tool writes
  one report per rank and does not merge them.
- **Code that does not use Kokkos:** use LIKWID, GEOPM or Score-P for C, C++ and Fortran, Zeus
  or CodeCarbon for Python.
- **A carbon estimate:** use CodeCarbon.
- **Where the time goes:** use Nsight Systems, ROCm Systems Profiler or Caliper.
- **A Kokkos code on NVIDIA GPUs, and you want a table of Joules per region and kernel from
  one command:** use this tool.

## Why not a Caliper plugin?

Nothing technical rules it out. Caliper already reads Kokkos names, and it is
[made of services](https://software.llnl.gov/Caliper/services.html) that each record one kind of
data. A service that samples power and writes timestamps could feed the same analysis. It would also bring
Caliper's own annotations and its MPI support, which this tool lacks.

This project made another choice for two reasons:

- **Timing.** Caliper's existing
  [Variorum service](https://github.com/LLNL/Caliper/blob/master/src/services/variorum/Variorum.cpp)
  reads power when Caliper takes a snapshot. It then stores the mean of the last two readings,
  in whole Watts, and no energy. This tool needs every power sample taken during the run,
  with its time, and computes the energy afterwards. The service would have to be rewritten.
- **Installation.** The connector here is a few C++ files that depend only on NVML,
  amd-smi or Level Zero, and the analysis is one binary. You do not have to build Caliper and Variorum.

The cost is a separate tool to maintain, with fewer features around it. If you already use
Caliper, a Caliper service would suit you better, but this project does not provide one.

## Tool by tool

### PAPI

This is the closest alternative. PAPI's
[NVML component](https://github.com/icl-utk-edu/papi/tree/master/src/components/nvml) reads
the power of NVIDIA GPUs. Since January 2026 it also reads their energy counter
([PAPI #525](https://github.com/icl-utk-edu/papi/pull/525), merged after release 7.2.0). Its
[ROCm SMI component](https://github.com/icl-utk-edu/papi/blob/master/src/components/rocm_smi/rocs.c)
reads power and energy on AMD GPUs.

The [PAPI connector](https://github.com/kokkos/kokkos-tools/tree/develop/profiling/papi-connector)
of Kokkos Tools records PAPI events for each kernel and region and writes them as JSON.
Together they give the energy of a Kokkos region, with no sampling thread and no integration.

[Patrou et al. (October 2026)](https://arxiv.org/abs/2610.31917) did this on two H100 NVL GPUs,
with ArborX among the applications and a modified version of the connector. They measured a
counter update about every 100 ms and 6.31 ms of overhead per region. They only keep regions
of at least 101 ms, and run shorter kernels in a loop. So the energy counter has the same
100 ms problem as the power reading. This tool adds an estimate for short kernels (with a note
that gives the share of events too short to measure), the idle energy and a timeline.

### Variorum and its Kokkos connector

[Variorum](https://variorum.readthedocs.io/en/latest/HWArchitectures.html) is a library that
reads and caps power on hardware from several vendors, with pages for AMD, Arm, IBM, Intel and
NVIDIA. On NVIDIA GPUs it reads
[average power through NVML](https://variorum.readthedocs.io/en/latest/Nvidia.html).

The [Variorum connector](https://github.com/kokkos/kokkos-tools/blob/develop/profiling/variorum-connector/variorum-connector.cpp)
in Kokkos Tools reads GPU power once when a kernel starts and once when it ends. The energy it
writes is the mean of the two readings times the duration. It handles `parallel_for`,
`parallel_reduce` and `parallel_scan`, but not user regions. It assumes that all GPUs are on
socket 0. Its [README](https://github.com/kokkos/kokkos-tools/blob/develop/profiling/variorum-connector/README.md)
says that it officially supports CPU applications.

Two readings miss what happens in between during a long kernel. For a kernel shorter than the
NVML refresh, both readings can be the same value. Pick Variorum if you also want to set power
limits.

### Caliper

[Caliper](https://github.com/LLNL/Caliper) is a profiling library with its own annotations. It
supports MPI, OpenMP, CUDA, ROCm and Kokkos
([Kokkos setup](https://github.com/kokkos/kokkos-tools/tree/develop/profiling/caliper-connector)).
It gets power only through its
[Variorum service](https://github.com/LLNL/Caliper/tree/master/src/services/variorum), which is
off by default and whose example reads the power of the whole node.

That service calls `variorum_get_node_power_json`. This function is in
[Variorum 0.7.0](https://github.com/LLNL/variorum/blob/v0.7.0/src/variorum/variorum.h) and no
longer in [0.8.0](https://github.com/LLNL/variorum/blob/v0.8.0/src/variorum/variorum.h), where it
is called `variorum_get_power_json`.

### Score-P

[Score-P](https://perftools.pages.jsc.fz-juelich.de/cicd/scorep/tags/latest/html/measurement.html)
records profiles and traces of parallel programs. It reads Kokkos kernels and user regions, and
takes extra metrics from plugins. The
[NVML plugin](https://github.com/score-p/scorep_plugin_nvml) reads GPU power on NVIDIA.

On AMD, two papers from 2025 and 2026 combine Score-P with PAPI on Frontier:
[a toolkit presented at CUG 2025](https://cug.org/proceedings/cug2025_proceedings/includes/files/pap151s2-file1.pdf),
which lists Kokkos among its Score-P inputs, and
[a study of MI250X and MI300A sensors](https://arxiv.org/abs/2604.06056). The second one derives
power from the energy counter, compares it with the node-level sensors of the machine, and gives the energy of each
program phase on up to 512 GPUs. This tool has nothing comparable for validation or scale.

The price is setup: Score-P, a plugin, and a trace to analyze afterwards.

### APEX and TAU

[APEX](https://uo-oaciss.github.io/apex/usage/) times Kokkos kernels and samples GPU power on
NVIDIA and AMD. The power appears as a counter per device for the whole run (minimum, mean,
maximum), and is not split between kernels. APEX can also write traces.
[TAU](https://github.com/UO-OACISS/tau2) supports the Kokkos profiling interface, and has plugins
that sample GPU power on
[NVIDIA](https://github.com/UO-OACISS/tau2/blob/master/plugins/examples/tau_nvml.cpp) and
[AMD](https://github.com/UO-OACISS/tau2/blob/master/plugins/examples/tau_rocm_smi.cpp).

### LIKWID

[LIKWID](https://github.com/RRZE-HPC/likwid) reads hardware counters. Its
[NVML events](https://github.com/RRZE-HPC/likwid/blob/master/src/nvmon_nvml.c) include
`POWER_USAGE` and `ENERGY_CONSUMPTION`, and its
[AMD events](https://github.com/RRZE-HPC/likwid/blob/master/src/rocmon.c) include average power.
You mark regions by hand with its
[marker API for GPUs](https://github.com/RRZE-HPC/likwid/blob/master/examples/C-nvMarkerAPI.c). A
search of its source code for "Kokkos" finds nothing. Pick it if you want CPU counters and CPU
energy as well.

### AMD rocprof tools

The documentation of [`rocprofv3`](https://rocm.docs.amd.com/projects/rocprofiler-sdk/en/latest/how-to/using-rocprofv3.html),
the command line tool of ROCprofiler-SDK, has a `--kokkos-trace` option and lists no power or
energy metric.
[ROCm Systems Profiler](https://rocm.docs.amd.com/projects/rocprofiler-systems/en/latest/how-to/configuring-runtime-options.html)
(`rocprof-sys`) samples GPU power through AMD SMI and supports Kokkos Tools. It shows both on one
timeline. Its documentation does not describe energy per region.

### Nsight Systems

[Nsight Systems](https://docs.nvidia.com/nsight-systems/UserGuide/index.html) has an
`nvml_metrics` plugin that samples GPU power, every 100 ms by default, and draws it on the
timeline. The [NVTX connector](https://github.com/kokkos/kokkos-tools/tree/develop/profiling/nvtx-connector)
of Kokkos Tools adds the Kokkos names. The section on this plugin does not describe energy per
range.

### GEOPM

[GEOPM](https://geopm.github.io/overview.html) reads and sets power and frequency limits, and
runs in production on Aurora. It has
[plugins for NVML and Level Zero](https://geopm.github.io/geopm_pio.7.html), with a signal for GPU
energy. Its [report](https://geopm.github.io/geopm_report.7.html) gives energy per region for the
processor and the memory by default, and you can add other signals. You mark regions with
its own API.

### Zeus and CodeCarbon

[Zeus](https://ml.energy/zeus/measure/) measures the time and energy of a block of Python code on
NVIDIA and AMD GPUs, Apple Silicon and Jetson. It works with PyTorch and JAX.

[CodeCarbon](https://docs.codecarbon.io/latest/explanation/methodology/) estimates the CO2
emissions of a program. It reads NVIDIA and AMD GPUs, every 15 s by default, and can
[split a run into named tasks](https://docs.codecarbon.io/latest/explanation/alternatives/).

### Other work

- [PMT](https://arxiv.org/abs/2210.03724) is a library that measures the energy of a section of
  code, on CPUs and GPUs. You call it from your code.
- [Wattchmen](https://arxiv.org/abs/2603.26435) models the energy of each GPU instruction, then
  predicts the energy of an application. Its mean error is 11% on A100 and 12% on H100. It is a
  model and does not depend on the refresh of the sensor, so it suits questions inside a kernel.
- [Yang, Adamek and Armour](https://arxiv.org/abs/2312.02741) tested the NVIDIA power reading on
  over 70 GPUs. On A100 and H100, it covers only 25% of the run time. Read this before you trust
  any tool on this page that uses that reading, this one included.
