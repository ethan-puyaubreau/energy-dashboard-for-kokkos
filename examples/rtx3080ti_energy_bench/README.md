One run of `energy_bench` from [`benchmark/`](../../benchmark), recorded on an NVIDIA
RTX 3080 Ti (driver 610.88) under WSL2 on 2026-12-19, with Kokkos 5.2.2 and the connector of
commit [deae7ee](https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos/commit/deae7ee).
The connector read instant power every 20 ms. This is the run with the median total energy
out of three: the totals went from 2384.41 J to 2395.57 J. In `metadata.json`, the host name
is replaced and the UUID of the GPU is removed.

The benchmark runs `daxpy` for 2 s outside any region as a warmup, then loops on `matvec`
inside the `MatVec` region and on `reduce` inside the `Reduction` region, about 4 s each.
Almost every kernel is shorter than the NVML refresh of about 100 ms, so the report adds a
note: their power is interpolated between readings rather than measured.
