# Run the published measurements again

These scripts redo three measurements: the duration sweep, the cost of the connector's fences,
and the MueLu comparison. The published numbers come from one NVIDIA A100 SXM4 40 GB of a
shared node.

**These scripts have not run on that A100.** They are a cleaned-up version of the scripts that
gave the numbers. On an RTX 3080 Ti under WSL2, `sweep.sh` ran a shortened sweep twice and
`fences.sh` ran one round. `muelu.sh` has not run with a real Trilinos build.

| Script | What it measures | Time on the GPU |
| :--- | :--- | :--- |
| `sweep.sh` | How well the report tells apart two blocks of 1 ms to 10 s | About 12 minutes per run, 4 runs |
| `fences.sh` | Time and energy that the connector adds, by kernel length | About 1 minute per run, 12 runs |
| `muelu.sh` | Multigrid (AMG) against conjugate gradient (CG) in Trilinos | About 15 s per run at N = 160, 60 runs in all, longer on larger grids |

## Versions

| | Sweep and fences | MueLu |
| :--- | :--- | :--- |
| Kokkos | 5.2.2 | 5.2.1 |
| Trilinos | none | 17.2.1 (tag `trilinos-release-17-2-1`) |
| CUDA, GCC | 12.9, 13.2 | not recorded here |
| Driver | 610.43 | 610.43 |

`fences.sh` and the `depth2` mode of `muelu.sh` need a connector that knows
`KOKKOS_TOOLS_REGION_DEPTH`. The scripts stop if yours does not.

## Build

You need `nvcc`, `g++`, CMake, Python 3, Cargo and `nvidia-smi`. Load them first if your
machine uses modules. From the root of the repository:

```bash
benchmark/rerun/build.sh      # downloads and builds Kokkos 5.2.2 for an A100
cargo build --release
```

For another GPU, set `KOKKOS_ARCH`, for example `KOKKOS_ARCH=AMPERE86` for an RTX 30xx. To use
a Kokkos that you already have, set `KOKKOS_DIR` to its `lib/cmake/Kokkos`.

`muelu.sh` also needs Trilinos 17.2.1 with CUDA and the packages MueLu, Belos, Galeri, Xpetra,
Ifpack2 and Tpetra. No script here builds it. Give its install prefix and its sources:

```bash
export TRILINOS_DIR=/path/to/trilinos/install TRILINOS_SRC=/path/to/Trilinos
MPICXX=/path/to/mpicxx benchmark/rerun/build.sh
```

`mpicxx` has to call the `nvcc_wrapper` of Kokkos. With Open MPI, set `OMPI_CXX` to its path.

## Run

```bash
DRY_RUN=1 GPU=2 benchmark/rerun/sweep.sh     # print the commands only
GPU=2 benchmark/rerun/sweep.sh
GPU=2 benchmark/rerun/fences.sh
GPU=2 benchmark/rerun/muelu.sh               # needs TRILINOS_SRC
```

`GPU` is the index that `nvidia-smi` shows. The scripts replace `CUDA_VISIBLE_DEVICES` with it.
The top of `common.sh` and of each script lists the other variables. On a cluster with Slurm,
give your own account and partition to `sbatch`:

```bash
sbatch -A ACCOUNT -p PARTITION -c 16 -t 60 --wrap "GPU=2 CPUS=0-15 benchmark/rerun/sweep.sh"
```

`CPUS` pins the program to cores. Take cores close to the GPU: `nvidia-smi topo -m` shows them.

Before each run, the script waits until the GPU has no compute process and no load for about
10 s. It stops if the GPU stays busy for `IDLE_WAIT_S` seconds. During a run, it checks once per
second, and stops if a second process uses the GPU. A run without a problem leaves a file named
`CLEAN`. Start the same command again to do only the runs that miss it. WSL2 does not list the
processes of the GPU, so there the script sees only the load before a run.

Results go to `rerun-results/`, or to `OUT`. Each run keeps the clock and the temperature of
the GPU in `monitor.csv`. Check the clock before you compare with the numbers below: the A100
ran at 1410 MHz under load.

## Numbers to expect on an A100

Each value is a median, then the lowest and highest run. All energies come from the sensor or
the counter of the GPU: no external power meter was used.

### `sweep.sh`

[The README](../../README.md#on-an-a100) has the full table (4 runs, 2026-12-22), and
[`benchmark/results/a100`](../results/a100) has the data. Three of its rows:

| Phase length D | Separation | Hot error (%) | Cold error (%) |
| ---: | ---: | ---: | ---: |
| 100 ms | -0.31 (-0.60 to -0.05) | -40.6 (-52.1 to -32.0) | 152.1 (125.2 to 178.2) |
| 1000 ms | 0.68 (0.65 to 0.68) | -7.1 (-8.2 to -6.8) | 46.7 (46.4 to 49.1) |
| 10000 ms | 0.95 (0.95 to 0.95) | -0.9 (-1.1 to -0.8) | 7.4 (7.2 to 7.7) |

### `fences.sh`

Source: 4 rounds in December 2026. The raw data are not in this repository.

| Block | Kernels | Fences | Added time (%) | Added energy (%) |
| :--- | ---: | :--- | ---: | ---: |
| tiny | 1200000 | kernels | 267.9 (259.3 to 271.8) | 165.9 (155.6 to 175.2) |
| tiny | 1200000 | regions | 4.1 (2.1 to 4.5) | 2.7 (-1.4 to 3.6) |
| short | 240000 | kernels | 61.0 (60.3 to 62.0) | 29.6 (27.1 to 29.8) |
| short | 240000 | regions | -0.2 (-0.7 to 0.5) | 0.1 (-0.3 to 0.8) |
| long | 5000 | kernels | 1.5 (0.7 to 1.9) | 2.2 (1.2 to 3.2) |
| long | 5000 | regions | 0.1 (0.0 to 0.6) | -0.3 (-0.8 to 0.9) |

The energy of the trace was within -0.8% to +1.3% of the NVML counter with fences around
kernels, and within -1.3% to +1.4% with fences at regions.

The `regions` rows come from a development version of the connector. It placed the same fences
and also recorded the kernels. The final version, which this script needs, records less.

On an RTX 3080 Ti, use only the time columns: reading instant power makes its energy counter
lose energy.

### `muelu.sh`

Source: 5 rounds on 2026-12-21, with `KOKKOS_TOOLS_REGION_DEPTH=2`. The raw data are not in this
repository. Values are per system. Each run solves 40 systems, and the first 5 are left out.

| N | AMG (ms) | CG (ms) | Time, AMG / CG | AMG (J) | CG (J) | Energy, AMG / CG |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 160 | 374.9 | 291.2 | 1.287 (1.284 to 1.289) | 68.44 | 75.75 | 0.903 (0.877 to 0.918) |
| 180 | 546.6 | 467.1 | 1.172 (1.156 to 1.183) | 99.73 | 125.52 | 0.793 (0.780 to 0.802) |
| 200 | 755.6 | 653.2 | 1.157 (1.155 to 1.193) | 140.53 | 180.38 | 0.779 (0.770 to 0.789) |

These are the `Trace` rows of the output. The connector changed the time by -0.4% to +0.5%
(medians), from the timers of the driver.

`GRIDS=130 MODES="none depth2 kernels"` redoes the table of
[the validation page](../../docs/validation.md#what-the-tool-itself-adds). Its row for the two
outer levels of regions comes from a prototype, so the final connector can give another value.

## Check the scripts without a GPU

`python3 benchmark/rerun/report.py self-check` tests the integration of the power and the
parser of the MueLu output.
