# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- `power_sources` in `metadata.json` names the NVML reading used for each GPU.
- A note in the terminal and HTML reports when events overlap a gap in the power readings:
  more than five sampling periods without a reading, or a device with a single reading.
  Before, such energies were printed like measured ones.
- A comparison page, `docs/comparison.md`, that says what other GPU power and energy tools do
  and when one of them is the better choice.
- `gpu_uuids` in `metadata.json` gives the UUID of the GPU sampled.
- A benchmark, `benchmark/duration_sweep.cpp`, that alternates a hot and a cold block of the
  same length, from 1 ms to 10 s. `benchmark/sweep_report.py` compares each block with the
  same workload running alone.
- Results of that benchmark on an RTX 3080 Ti, in the README and `benchmark/results/`. Two
  blocks that alternate every 30 ms or less read the same power. At 1 s the report shows
  about 60% of the real difference, at 10 s about 90% (medians of 4 runs).
- Results of the same benchmark on an A100 at 1410 MHz. A block under load reads 7% low at 1 s,
  4% low at 3 s and 1% low at 10 s (medians of 4 runs). They replace the A100 errors measured
  on a GPU at a lower clock.
- A validation page, `docs/validation.md`, with the measured errors, what is not validated and
  how to run the tests again. On an A100, the total energy agrees with the NVML energy counter
  within -0.8% to +1.3% (10 blocks, 4 or 6 runs each).
- Scripts in `benchmark/rerun` that run the A100 duration sweep, the cost of the connector's
  fences and the MueLu comparison again. They wait for an idle GPU and stop if another process
  uses it. `benchmark/fence_cost.cpp` is the program behind the cost per kernel.

### Changed

- `run --keep-trace <DIR>` refuses a directory that already holds a trace. Before, files of
  an older run could be reported as part of the new one.
- A trace whose `spec_version` is not 1.x is refused with an error. Before, it was read
  as if it were version 1. A trace without `metadata.json` is still accepted.
- The example trace `examples/rtx3080ti_energy_bench` is recorded again with instant power.
  The old one held 1 s averages. The `MatVec` region goes from 839.08 J to 944.20 J, and
  `Reduction` from 1082.61 J to 1212.94 J. The kernels also ran more often in the same time,
  so the new reading does not explain the whole difference.
- The connector samples no GPU when the process has no CUDA context, and prints a warning.
  The analysis then stops on the empty `power_samples.csv`.

### Fixed

- The README, the tutorial and the example trace name the GPU of the SMC 2025 poster runs
  correctly: an H100 PCIe, not an H100 NVL.
- The connector no longer reads a 1 s power average on Ampere (except A100) and newer GPUs.
  It reads `NVML_FI_DEV_POWER_INSTANT`, and falls back to `nvmlDeviceGetPowerUsage` when the
  driver does not provide that field. On an RTX 3080 Ti that alternates 1 s of load and 1 s
  of sleep, the average gave 219 W to the load and 256 W to the sleep. The instant reading
  gives 319 W and 163 W (means of 3 runs). Traces recorded on an A100 do not change.
- `Energy Incl` and `Duration` no longer count a block twice when it is nested in a block
  with the same name and category, as in a recursive function. `Calls` still counts every
  call.
- An event with `id` 0 is no longer taken as the parent of every root event.
- Blocks with equal energy no longer change order from one analysis to the next.
- `analyze` no longer ignores `rank_<N>` directories in silence when the same directory
  also holds a trace of its own. It prints a warning.
- `run` no longer loses a finished run. It checks the `--report` and `--perfetto` paths
  before the launch, and it keeps the trace when the analysis fails.
- `run` no longer returns 1 when the application succeeds and the analysis fails. It prints
  the error and returns the exit code of the application.
- The Perfetto export no longer writes its file a few bytes at a time. A trace of 57,000
  events takes 0.4 s instead of 16 s on Windows.
- `benchmark/run.sh` no longer needs Variorum, Grafana or a `setup.sh` script. It runs
  `energy_bench` with the connector and prints the energy report of the trace.
- The connector no longer samples every GPU of the node. It samples the one the process uses,
  so a kernel is no longer charged for the power of the other GPUs.
- A program name that contains `"` or `\` no longer makes `metadata.json` unreadable.
- A job stopped by a signal, such as a Slurm time limit, no longer loses all its events. The
  connector writes the finished ones about once per second. Blocks still open are lost.

## [0.4.0] - 2026-12-16

### Added

- Zenodo DOI (10.5281/zenodo.22943410, all versions) in the README and `CITATION.cff`.
- A tutorial, `docs/tutorial.md`, that reads a real ArborX DBSCAN trace from `examples/`
  step by step, with no GPU needed.
- `device_count` and `mpi_rank`, written by the connector in `metadata.json`, are read
  with the rest of the metadata instead of being skipped as unknown fields.

### Changed

- The HTML report has a plain, printable layout. The energy per block is drawn as horizontal
  bars, so that long block names stay readable, and rounded like the terminal table.
- Release archives also contain the example traces and the tutorial.

### Fixed

- In the HTML report, a region and a kernel that share a name get separate bars, labelled
  with their category.
- A block name containing `<!--<script>` no longer stops the charts of the HTML report from
  drawing.
- Piping the output to a reader that stops early, such as `| head`, no longer aborts the run
  before the Perfetto trace and the HTML report are written.

## [0.3.0] - 2026-09-24

### Added

- `CITATION.cff` with the software metadata.
- Zenodo metadata (`.zenodo.json`), so each release is archived with a DOI.
- The v1 KokkosP connector under `connector/` (`libenergy_dashboard_connector.so`), with a CMake build and a CI job that builds
  it against an NVML stub, traces a simulated Kokkos run and analyzes the trace.
- A regression test on one ArborX DBSCAN run traced on an H100 NVL for the SMC 2025 poster.

### Changed

- The package and the binary are renamed from `kokkos-energy` to
  `energy-dashboard-for-kokkos`, the name of the repository, so that the tool is not
  mistaken for an official Kokkos project. Release archives follow the new name.
  Scripts calling `kokkos-energy` need the new binary name; the analysis, the trace
  format and the command line options are unchanged.
- In GPU traces, events are flagged as not measured individually when shorter than the
  NVML refresh interval (about 100 ms), not only when shorter than the sampling period.
  CPU-only traces keep the sampling period. The README states that limit.
- The terminal and HTML report headers name the tool instead of "Kokkos Energy".

## [0.2.0] - 2026-09-24

### Added

- Inclusive and exclusive energy per block, `% Self` sums to 100% with the idle row.
- Idle energy measured outside instrumented events.
- Energy summary per measured device under the terminal table.
- Note when events are shorter than the power sampling period.
- One report per rank for multi-rank traces, exports suffixed with the rank.
- `run --keep-trace <DIR>` to keep the raw trace files.
- Prebuilt static Linux x86_64 binaries attached to GitHub releases.
- Requirements, attribution rules and limits in the README.

### Changed

- Each (domain, device) power series is integrated separately, then summed.
- Power is linearly interpolated at block boundaries.
- Overlapping blocks share the energy of the overlapping interval equally.
- The total trace window spans every event and every sample.
- The HTML report embeds Plotly and works without network access.
- The HTML report plots one power curve per device.
- Perfetto keeps nested blocks on one track and moves overlapping ones to extra tracks.
- `run` forwards the exit code of the application.
- Minimum supported Rust version is 1.88.

### Removed

- Use of hardware cumulative energy counters. The `energy_joules` column is still
  accepted but ignored, sampled power is the only reference.

### Fixed

- Energy of interleaved samples from different devices was integrated as a single
  series.
- Percentages of nested regions and kernels counted the same energy twice.
- Empty, non-finite or inconsistent trace files were silently accepted.
- Kernel and application names could break the HTML report.

## [0.1.0]

### Added

- `analyze` and `run` commands.
- Trapezoidal energy integration and attribution per region and kernel.
- Terminal report, Perfetto trace export and HTML report.

[Unreleased]: https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/releases/tag/v0.2.0
