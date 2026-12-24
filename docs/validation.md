# How far can you trust the results?

This page gives the errors measured so far, the size of each test, and how to run it again.
In short:

- The total energy of a run of several seconds agrees with the energy counter of an A100
  within about 1%.
- The split between regions is wrong for regions of 100 ms or less. A region under load reads
  about 7% low at 1 s and 1% low at 10 s on an A100, 6% and 3% on an H100.
- The connector slows down a program that launches many small kernels. This can change which
  of two solvers looks cheaper.

No external power meter was used. Every reference on this page comes from the GPU itself.

## What was tested

| GPU | Driver | Kokkos | Tests |
| :--- | :--- | :--- | :--- |
| RTX 3080 Ti, Windows desktop, WSL2 | 610.88 | 5.2.2 | Duration sweep (4 runs), 3 s steps (3 runs), effect of reading the sensor on the energy counter (3 runs) |
| A100 SXM4, GPU 0 of a shared node | 610.43 | 5.2.2 | 3 s steps (3 runs), total energy against the counter (6 runs) |
| A100 SXM4, GPU 2 of the same node | 610.43 | 5.2.2 | Duration sweep (4 runs), cost of the connector (4 runs) |
| A100 SXM4, GPU 2 of the same node | 610.43 | 5.2.1 | MueLu, Trilinos 17.2.1 (5 runs per case) |
| H100 PCIe, node 1 | 595.58 | 5.2.2 | Duration sweep (3 runs) |
| H100 PCIe, node 2 | 595.58 | 5.2.2 | Duration sweep (1 run), total energy against the counter (1 run), old against new reading with regions of 1 s (3 runs each) |
| H100 PCIe | 595.58 | none | Replay of 2 recordings |
| GH200, two nodes | 610.43 | none | Replay of 2 recordings per node |

The connector tests ran in December 2026, on development versions between 0.4.0 and 0.5.0 that
read instant power every 20 ms. Half of the 6 runs on GPU 0 of the A100 node use the older NVML
call: on an A100, both calls give the same power.

A replay is not a run of the connector. Another program recorded the power of a square wave of
load, in October 2026. The samples were thinned to one every 20 ms, then analyzed with the same
integration rule. The start of each pulse was not recorded, so the pulses are placed at equal
distances.

GPU 0 of the A100 node ran near 1095 MHz, while GPU 2 reached 1410 MHz. The power of GPU 0 in
Watts is therefore not typical of an A100: 104.7 W under its load, 58.3 W at rest.

## How fast the reading follows the load

The load starts or stops, then stays the same for 2 or 3 s. The table gives the time until the
reading covers 50% and 90% of the change: the median of 6 steps, then the lowest and highest.
With one sample every 20 ms, a time is known to about 20 ms.

| GPU | Load starts, 50% | Load starts, 90% | Load stops, 50% | Load stops, 90% |
| :--- | ---: | ---: | ---: | ---: |
| RTX 3080 Ti | 186 ms (103 to 188) | 403 ms (288 to 486) | 87 ms (86 to 103) | 1986 ms (1887 to 2003) |
| A100, GPU 0 | 93 ms (67 to 218) | 168 ms (67 to 218) | 117 ms (67 to 169) | 142 ms (67 to 217) |
| H100 PCIe (replay) | 77 ms (21 to 115) | 117 ms (74 to 635) | 53 ms (0 to 111) | 134 ms (78 to 145) |
| GH200, node 1 (replay) | 87 ms (42 to 130) | 96 ms (84 to 130) | 66 ms (29 to 105) | 73 ms (45 to 129) |
| GH200, node 2 (replay) | 93 ms (47 to 137) | 103 ms (61 to 162) | 63 ms (33 to 128) | 105 ms (60 to 228) |

The reading covers half of a change after 0.05 to 0.2 s (medians), depending on the card. In the later duration
sweeps, it crosses the middle of a step after 101 to 137 ms on the RTX 3080 Ti, and after 94 to
175 ms on GPU 2 of the A100 node (medians of 4 runs each).

The 2 s on the RTX 3080 Ti is mostly not a delay of the reading: after a load, the card itself
draws about 147 W for 2 s before it settles. GPU 2 of the A100 node does the same: it stays at
1410 MHz and draws about 74 W for almost 2 s, then drops to 1095 MHz and 59 W.

## How long a region must be

A program alternates a hot region (load) and a cold region (almost no load) of the same length.
The error compares the power in the report with the settled power of the same load.
Separation is the difference between hot and cold in the report, divided by the real
difference: 1 is right, 0 means that both regions read the same power, and below 0 the order
is wrong. Each cell is a median, then the lowest and highest run.

| Length | RTX 3080 Ti, hot error (%) | RTX 3080 Ti, cold error (%) | RTX 3080 Ti, separation | A100, hot error (%) | A100, cold error (%) | A100, separation | H100 PCIe, hot error (%) | H100 PCIe, cold error (%) | H100 PCIe, separation |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 100 ms | -41.8 (-48.8 to -32.1) | 89.9 (59.7 to 119.2) | -0.18 (-0.28 to -0.16) | -40.6 (-52.1 to -32.0) | 152.1 (125.2 to 178.2) | -0.31 (-0.60 to -0.05) | -39.9 (-54.0 to -26.0) | 96.8 (62.9 to 129.9) | -0.34 (-0.80 to 0.13) |
| 300 ms | -19.5 (-22.5 to -16.4) | 70.1 (64.0 to 75.3) | 0.26 (0.25 to 0.28) | -23.3 (-23.4 to -22.0) | 96.2 (90.7 to 97.7) | 0.21 (0.20 to 0.25) | -15.1 (-21.3 to -12.1) | 34.6 (28.4 to 49.3) | 0.51 (0.30 to 0.60) |
| 1 s | -8.1 (-12.8 to -3.9) | 40.8 (38.7 to 43.5) | 0.62 (0.56 to 0.68) | -7.1 (-8.2 to -6.8) | 46.7 (46.4 to 49.1) | 0.68 (0.65 to 0.68) | -6.1 (-7.1 to -4.9) | 11.3 (8.3 to 15.0) | 0.82 (0.78 to 0.86) |
| 3 s | -7.5 (-12.1 to -1.5) | 21.8 (20.6 to 22.7) | 0.75 (0.68 to 0.84) | -3.7 (-4.4 to -3.6) | 24.4 (23.6 to 24.5) | 0.83 (0.82 to 0.84) | -2.9 (-3.6 to -2.6) | 4.1 (3.4 to 4.3) | 0.93 (0.91 to 0.93) |
| 10 s | -3.0 (-15.8 to -1.4) | 6.7 (6.0 to 7.2) | 0.91 (0.71 to 0.94) | -0.9 (-1.1 to -0.8) | 7.4 (7.2 to 7.7) | 0.95 (0.95 to 0.95) | -2.8 (-2.9 to -2.2) | 1.1 (0.8 to 1.4) | 0.95 (0.95 to 0.95) |

The RTX 3080 Ti and the A100 ran `duration_sweep` 4 times, and the H100 of node 1 ran it 3 times,
with the same load. The A100 is GPU 2 of its node, at 1410 MHz under load. The H100 ran at
1755 MHz. The settled power is that of the load running alone for 30 s: 184 W (hot) and 59 W (cold)
on the A100, 250 to 254 W and 102 to 103 W on the H100, 302 to 311 W and 115 to 116 W on the
RTX 3080 Ti.

The H100 of node 2 ran it once. Its separation is lower from 1 s: 0.75 at 1 s, 0.81 at 3 s and
0.88 at 10 s. The cause is not known.

What this means for you:

- **100 ms or less:** do not compare regions. The order itself is usually wrong at 100 ms.
- **300 ms:** the order is right, but the report shows only 20 to 60% of the real difference.
- **1 s:** the order is right in every run, and the report shows 56 to 86% of the difference.
- **3 s:** a hot region reads about 4% low on the A100 and 3% low on the H100. A cold region that
  follows a hot one still reads 22 to 24% high on the A100 and the RTX 3080 Ti, in part because the
  card really draws that power. On the H100 it reads 4% high.
- **10 s:** a hot region reads about 1% low on the A100 and 3% low on the H100. A cold one reads 7%
  and 1% high.

The README gives [the full sweep](../README.md#how-short-can-a-block-be),
from 1 ms to 10 s.

## Total energy against the NVML counter

NVIDIA GPUs also have an energy counter, read with `nvmlDeviceGetTotalEnergyConsumption`. The
tool ignores it, so it serves as a check. The counter and the power reading come from the same
card: when they agree, both can still be wrong by the same amount.

| GPU | Test | Report against counter |
| :--- | :--- | ---: |
| A100, GPU 0 | 4 blocks of 8 to 12 s, 6 runs | -0.6% to +0.9% |
| A100, GPU 2 | 6 blocks of 5 to 19 s, 4 runs | -0.8% to +1.3% |
| H100 PCIe, node 2 | 4 blocks of 28 to 29 s and the whole run of 677 s, 1 run | +0.05% to +0.11% |
| H100 PCIe (recordings, not the connector) | First 2.5 s of load, 3 steps | -2.1% to +0.3% |

The ranges hold every block of every run.

On the RTX 3080 Ti, this check does not work. Reading instant power every 20 ms makes the counter
lose energy. On an idle card at about 110 W, over windows of 8 s:

| Read every 20 ms | RTX 3080 Ti counter (3 runs) | A100 counter (1 run) |
| :--- | ---: | ---: |
| Nothing | 109.3 to 110.8 W | 57.3 to 58.0 W |
| `nvmlDeviceGetPowerUsage` | 108.4 to 110.2 W | 57.2 W |
| Instant power | 27.7 to 88.2 W | 57.1 W |

With the 1 s average that version 0.4.0 reads, the counter of the RTX 3080 Ti works. The report was
then within -2.3% to +2.2% of it (4 blocks, 3 runs). The total of the current connector has no
such check on that card.

## What the tool itself adds

The connector makes the program wait for the GPU around every kernel, so that each kernel
gets its own time. This costs time and energy when kernels are short. The table compares the same
kernels with and without the connector (A100, GPU 2, medians of 4 runs, energy from the
counter):

| Kernels | Time of one kernel without the connector | Added time | Added energy |
| ---: | ---: | ---: | ---: |
| 1,200,000 | 4 us | 268% (259 to 272) | 166% (156 to 175) |
| 240,000 | 19 us | 61% (60 to 62) | 30% (27 to 30) |
| 5,000 | 0.9 ms | 1.5% (0.7 to 1.9) | 2.2% (1.2 to 3.2) |

This can change the result of a comparison. The MueLu driver of Trilinos solves a 3D Laplace
problem with the conjugate gradient (CG), alone or with a multigrid preconditioner (AMG). Each run
solves 40 systems, and the first 5 are left out. The table gives AMG divided by CG on a grid of
130 x 130 x 130 (medians of 5 runs, lowest and highest):

| Connector | Time, AMG / CG | Energy, AMG / CG |
| :--- | ---: | ---: |
| None | 1.27 (1.27 to 1.28) | not measured |
| This version, waits around every kernel | 1.14 (1.14 to 1.14) | 0.944 (0.934 to 0.950) |
| Prototype, waits at the two outer levels of regions | 1.27 (1.27 to 1.28) | 1.005 (0.946 to 1.010) |

With this version, AMG looks 6% cheaper in energy. With the prototype, which adds less than 1% to the
time of each solver, that advantage is gone: AMG is cheaper in 2 runs and CG in 3. This
version makes CG 25% slower and AMG 12% slower. One CG system then reads 40.0 J, against 37.2 J
with the prototype. The prototype is not part of this version. The second row comes from another
series of runs, on the same day and GPU.

On a grid of 160 x 160 x 160, AMG stays cheaper in all 5 runs with the prototype: 0.909 (0.905 to
0.914), against 0.865 (0.858 to 0.872) with this version.

Before you compare two programs, time each one with and without the connector. If the added
time differs between them, the comparison of their energy is biased.

## What is not validated

- **No external power meter.** An error of the sensor of the card shows in no test on this page.
- **Version 0.4.0 on an H100.** That version reads a 1 s average. Regions of 1 s of load and 1 s of
  sleep in turn then read 153 to 160 W and 175 to 180 W: the order is wrong (3 runs). The current
  connector reads 223 to 234 W and 107 to 115 W (3 runs).
- **No connector run on a GH200.** The GH200 figures are replays.
- **Idle power is in every figure.** A card at rest still draws power, and the report charges it
  to the region that is running. An H100 draws about 94.5 W at rest: in the [H100
  example](tutorial.md), that is about 216 J of the 700 J of the main kernel (31%, 1 run). A slow
  kernel therefore costs more than its work alone.
- **Short regions.** The report has no error bar, and its note covers only events shorter than
  about 100 ms. Regions of 100 ms to 1 s get no warning.
- **The errors by length come from one load, and one or two cards of each model.** Another load
  or another card can give other errors.
- **One GPU per run.** No test on this page covers several GPUs or several MPI ranks.

## How to run it again

| Figures | How |
| :--- | :--- |
| Errors by length, on your GPU | `benchmark/duration_sweep` and `benchmark/sweep_report.py`, with the commands of [the README](../README.md#how-short-can-a-block-be) |
| RTX 3080 Ti table | `python3 benchmark/sweep_report.py --summarize benchmark/results/rtx3080ti/sweep.csv` |
| A100 table | `python3 benchmark/sweep_report.py --summarize benchmark/results/a100/sweep.csv` |
| H100 table | `python3 benchmark/sweep_report.py --summarize benchmark/results/h100/sweep.csv` |
| Share of idle power in the H100 example | `energy-dashboard-for-kokkos analyze examples/h100_arborx_fdbscan`: 94.5 W times the duration of `HalfTraversal`, divided by its energy |
| MueLu | The driver options below, once with `KOKKOS_TOOLS_LIBS` set and once without |
| Steps, replays, counter checks, cost per kernel | Not in this repository yet: the programs, the scripts and the raw data are missing |

The MueLu runs use `scaling-gpu.xml` from `packages/muelu/test/scaling` in Trilinos, one GPU and
one rank:

```bash
ARGS="--matrixType=Laplace3D --nx=130 --ny=130 --nz=130 --xml=scaling-gpu.xml --tol=1e-8 --stacked-timer"
# AMG, 40 systems with one setup each
MueLu_Driver $ARGS --rebuild=0 --resolve=0 --loops=40 --no-sacrificial-setup --no-sacrificial-solve
# CG, 40 systems
MueLu_Driver $ARGS --no-solve-preconditioned --its=2000 --resolve=39
```
