// The GPU reading behind the connector. CMake compiles one backend per build:
// sensor_nvml.cpp, sensor_amdsmi.cpp or sensor_level_zero.cpp.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace KokkosTools::EnergyProfiler::GpuSensor {

/**
 * @brief The GPU this process uses, and how it is read.
 */
struct Gpu {
  unsigned int index;       // index in the vendor tool (nvidia-smi, amd-smi, xpu-smi), not in the Kokkos runtime
  std::string uuid;
  const char *source;       // name of the reading, for power_sources in metadata.json
  const char *scope;        // what the reading covers: gpu, or apu when the CPU cores are included
  bool counter;             // read() gives joules since an arbitrary origin instead of watts
  const char *runtime;      // CUDA, HIP or SYCL
  uint32_t kokkos_backend;  // backend number in the device ids of the Kokkos Tools callbacks
  int runtime_device;       // device number in that runtime, or -1 when all of its devices are on this GPU
};

/**
 * @brief Finds the GPU the process uses and picks its reading. Call it once.
 * @return Empty, after a warning on stderr, when there is no GPU to read.
 */
std::optional<Gpu> open();

/**
 * @brief Reads the GPU that open() returned: watts, or joules when Gpu::counter is set.
 */
bool read(double *value);

/**
 * @brief Releases the vendor library. Call it only when open() returned a GPU.
 */
void close();

} // namespace KokkosTools::EnergyProfiler::GpuSensor
