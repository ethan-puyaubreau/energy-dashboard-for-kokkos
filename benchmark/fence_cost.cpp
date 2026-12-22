// Measures what the connector adds to a program, with its two ways of placing fences.
// Part 1: a fixed number of asynchronous kernels of three sizes, one region each, no fence
//   in the program except before the clock starts and after it stops.
// Part 2: hot and cold regions in turn. The hot region launches kernels without waiting for
//   the last ones, so work runs into the cold region unless a fence stops it.
// Reads the NVML energy counter and the clock around each block: works with or without a tool.
// benchmark/rerun/fences.sh runs it. Usage: fence_cost NVML_INDEX OUT_CSV
#include <Kokkos_Core.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <nvml.h>
#include <string>
#include <thread>
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::milliseconds;

static void launch(Kokkos::View<float*> v, int n, int work) {
  Kokkos::parallel_for("fma", n, KOKKOS_LAMBDA(int i) {
    float a = v(i), b = a + 1.0f;
    for (int k = 0; k < work; ++k) {
      a = a * 0.999f + 0.001f;
      b = b * 0.999f + 0.001f;
    }
    v(i) = a + b;
  });
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  FILE* out = std::fopen(argv[2], "w");
  nvmlInit();
  nvmlDevice_t dev;
  unsigned long long mj = 0;
  if (!out || nvmlDeviceGetHandleByIndex(std::atoi(argv[1]), &dev) != NVML_SUCCESS ||
      nvmlDeviceGetTotalEnergyConsumption(dev, &mj) != NVML_SUCCESS) {
    std::fprintf(stderr, "fence_cost: cannot write %s or read the energy counter of GPU %s\n", argv[2], argv[1]);
    return 1;
  }
  auto counter = [&] { unsigned long long e = 0; nvmlDeviceGetTotalEnergyConsumption(dev, &e); return e / 1000.0; };
  Kokkos::initialize(argc, argv);
  {
    Kokkos::View<float*> v("v", 1 << 20);
    for (int i = 0; i < 2000; ++i) launch(v, 1 << 20, 200);
    Kokkos::fence();
    std::fprintf(out, "block,kernels,seconds,counter_j\n");
    auto block = [&](const std::string& name, int kernels, auto body) {
      std::this_thread::sleep_for(Ms(2000));
      const double e0 = counter();
      const auto t0 = Clock::now();
      Kokkos::Profiling::pushRegion("block_" + name);
      body();
      Kokkos::Profiling::popRegion();
      Kokkos::fence();
      const double s = std::chrono::duration<double>(Clock::now() - t0).count();
      std::this_thread::sleep_for(Ms(300));  // let the counter catch up; same idle for all modes
      std::fprintf(out, "%s,%d,%.6f,%.3f\n", name.c_str(), kernels, s, counter() - e0);
      std::fflush(out);
    };
    const struct { const char* name; int count, n, work; } sizes[] = {
        {"tiny", 1200000, 1000, 20}, {"short", 240000, 1 << 20, 60}, {"long", 5000, 1 << 20, 4000}};
    for (auto& z : sizes)
      block(z.name, z.count, [&] { for (int i = 0; i < z.count; ++i) launch(v, z.n, z.work); });
    const int plan[][2] = {{300, 10}, {1000, 4}, {3000, 2}};
    for (auto [ms, pairs] : plan)
      block("alt" + std::to_string(ms), 0, [&] {
        auto edge = Clock::now();
        const std::string s = std::to_string(ms);
        for (int i = 0; i < pairs; ++i) {
          edge += Ms(ms);
          Kokkos::Profiling::pushRegion("hot_" + s);
          while (Clock::now() < edge) {
            Kokkos::fence();
            for (int k = 0; k < 100; ++k) launch(v, 1 << 20, 200);
          }
          Kokkos::Profiling::popRegion();
          edge += Ms(ms);
          Kokkos::Profiling::pushRegion("cold_" + s);
          std::this_thread::sleep_until(edge);
          Kokkos::Profiling::popRegion();
        }
      });
  }
  Kokkos::finalize();
  std::fclose(out);
  nvmlShutdown();
}
