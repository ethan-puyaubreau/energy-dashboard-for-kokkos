// NVIDIA GPUs: instant power through NVML.
#include "gpu_sensor.hpp"

#include <cstdio>
#include <dlfcn.h>
#include <iostream>
#include <nvml.h>

// The NVML header defines this field from CUDA 12.2 on.
#ifndef NVML_FI_DEV_POWER_INSTANT
#define NVML_FI_DEV_POWER_INSTANT 186
#endif

namespace KokkosTools::EnergyProfiler::GpuSensor {

namespace {

nvmlDevice_t g_device;

/**
 * @brief False: nvmlDeviceGetPowerUsage, for drivers without the instant field.
 */
bool g_instant = false;

/**
 * @brief Reads the instantaneous GPU power through the NVML field API.
 *
 * nvmlDeviceGetPowerUsage returns a 1 s average on Ampere (except GA100) and newer GPUs,
 * which moves energy from one region to the next.
 * @param dev NVML device handle.
 * @param power_mw Receives the power in milliwatts.
 * @return False if the device or the driver does not provide the field.
 */
bool read_instant_power(nvmlDevice_t dev, unsigned int *power_mw) {
  nvmlFieldValue_t field{};  // scopeId 0 is the GPU alone, not the whole module
  field.fieldId = NVML_FI_DEV_POWER_INSTANT;
  if (nvmlDeviceGetFieldValues(dev, 1, &field) != NVML_SUCCESS ||
      field.nvmlReturn != NVML_SUCCESS ||
      field.valueType != NVML_VALUE_TYPE_UNSIGNED_INT) {
    return false;
  }
  *power_mw = field.value.uiVal;
  return true;
}

/**
 * @brief Finds the UUID of the GPU behind the current CUDA context.
 *
 * Kokkos creates its CUDA context before it loads the tools. The CUDA driver library is
 * looked up in the process instead of linked, so the connector builds and runs without CUDA.
 * @param cuda_device Receives the CUDA device number.
 * @return UUID in the NVML format, or an empty string when the process has no CUDA context.
 */
std::string find_cuda_gpu_uuid(int *cuda_device) {
  void *cuda = dlopen("libcuda.so.1", RTLD_LAZY | RTLD_NOLOAD);
  if (!cuda) return "";
  auto get_device = reinterpret_cast<int (*)(int *)>(dlsym(cuda, "cuCtxGetDevice"));
  auto get_uuid = reinterpret_cast<int (*)(unsigned char *, int)>(dlsym(cuda, "cuDeviceGetUuid"));
  unsigned char bytes[16];
  int device = -1;
  std::string uuid;
  if (get_device && get_uuid && get_device(&device) == 0 && get_uuid(bytes, device) == 0) {
    *cuda_device = device;
    uuid = "GPU-";
    for (int i = 0; i < 16; ++i) {
      char hex[3];
      std::snprintf(hex, sizeof(hex), "%02x", bytes[i]);
      if (i == 4 || i == 6 || i == 8 || i == 10) uuid += '-';
      uuid += hex;
    }
  }
  dlclose(cuda);
  return uuid;
}

} // namespace

std::optional<Gpu> open() {
  if (nvmlInit() != NVML_SUCCESS) {
    std::cerr << "[energy-dashboard-connector] Warning: NVML init failed, running without GPU telemetry\n";
    return std::nullopt;
  }
  int cuda_device = -1;
  const std::string uuid = find_cuda_gpu_uuid(&cuda_device);
  if (uuid.empty()) {
    std::cerr << "[energy-dashboard-connector] Warning: this process has no CUDA device, "
                 "no GPU is sampled\n";
    return std::nullopt;
  }
  unsigned int index = 0;
  if (nvmlDeviceGetHandleByUUID(uuid.c_str(), &g_device) != NVML_SUCCESS ||
      nvmlDeviceGetIndex(g_device, &index) != NVML_SUCCESS) {
    std::cerr << "[energy-dashboard-connector] Warning: NVML does not know GPU " << uuid
              << ", no GPU is sampled\n";
    return std::nullopt;
  }
  unsigned int power_mw = 0;
  g_instant = read_instant_power(g_device, &power_mw);
  return Gpu{index, uuid, g_instant ? "nvml_power_instant" : "nvml_power_usage", "gpu", false,
             "CUDA", 2, cuda_device};
}

bool read(double *value) {
  unsigned int power_mw = 0;
  if (g_instant ? !read_instant_power(g_device, &power_mw)
                : nvmlDeviceGetPowerUsage(g_device, &power_mw) != NVML_SUCCESS) {
    return false;
  }
  *value = static_cast<double>(power_mw) / 1000.0;
  return true;
}

void close() { nvmlShutdown(); }

} // namespace KokkosTools::EnergyProfiler::GpuSensor
