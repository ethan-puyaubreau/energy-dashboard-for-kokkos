// AMD GPUs: cumulative energy counter through amd-smi. The power that amd-smi reports lags the
// load with a time constant of about 1.6 s on an MI210, so it cannot separate regions.
#include "gpu_sensor.hpp"

#include <amd_smi/amdsmi.h>
#include <cstdint>
#include <cstdio>
#include <dlfcn.h>
#include <iostream>
#include <vector>

namespace KokkosTools::EnergyProfiler::GpuSensor {

namespace {

amdsmi_processor_handle g_device;

/**
 * @brief PCI address without the function number.
 */
struct PciAddress {
  unsigned int domain, bus, device;
};

/**
 * @brief Finds the PCI address of the current HIP device.
 *
 * HIP_VISIBLE_DEVICES and ROCR_VISIBLE_DEVICES renumber the HIP devices, and amd-smi ignores
 * them. HIP is looked up in the process instead of linked.
 * @param hip_device Receives the HIP device number.
 * @return False when the process does not use HIP.
 */
bool find_hip_gpu(int *hip_device, PciAddress *pci) {
  auto get_device = reinterpret_cast<int (*)(int *)>(dlsym(RTLD_DEFAULT, "hipGetDevice"));
  auto get_pci = reinterpret_cast<int (*)(char *, int, int)>(dlsym(RTLD_DEFAULT, "hipDeviceGetPCIBusId"));
  char text[64] = {0};
  return get_device && get_pci && get_device(hip_device) == 0 &&
         get_pci(text, sizeof(text), *hip_device) == 0 &&
         std::sscanf(text, "%x:%x:%x", &pci->domain, &pci->bus, &pci->device) == 3;
}

/**
 * @brief Lists the GPUs in the order of `amd-smi list`.
 */
std::vector<amdsmi_processor_handle> list_gpus() {
  std::vector<amdsmi_processor_handle> gpus;
  uint32_t socket_count = 0;
  if (amdsmi_get_socket_handles(&socket_count, nullptr) != AMDSMI_STATUS_SUCCESS) return gpus;
  std::vector<amdsmi_socket_handle> sockets(socket_count);
  if (amdsmi_get_socket_handles(&socket_count, sockets.data()) != AMDSMI_STATUS_SUCCESS) return gpus;
  for (amdsmi_socket_handle socket : sockets) {
    uint32_t count = 0;
    if (amdsmi_get_processor_handles(socket, &count, nullptr) != AMDSMI_STATUS_SUCCESS) continue;
    std::vector<amdsmi_processor_handle> found(count);
    if (amdsmi_get_processor_handles(socket, &count, found.data()) != AMDSMI_STATUS_SUCCESS) continue;
    gpus.insert(gpus.end(), found.begin(), found.end());
  }
  return gpus;
}

} // namespace

std::optional<Gpu> open() {
  int hip_device = -1;
  PciAddress used{};
  if (!find_hip_gpu(&hip_device, &used)) {
    std::cerr << "[energy-dashboard-connector] Warning: this process has no HIP device, "
                 "no GPU is sampled\n";
    return std::nullopt;
  }
  if (amdsmi_init(AMDSMI_INIT_AMD_GPUS) != AMDSMI_STATUS_SUCCESS) {
    std::cerr << "[energy-dashboard-connector] Warning: amd-smi init failed, no GPU is sampled\n";
    return std::nullopt;
  }
  unsigned int index = 0;
  for (amdsmi_processor_handle gpu : list_gpus()) {
    amdsmi_bdf_t pci;
    if (amdsmi_get_gpu_device_bdf(gpu, &pci) == AMDSMI_STATUS_SUCCESS &&
        pci.domain_number == used.domain && pci.bus_number == used.bus &&
        pci.device_number == used.device) {
      g_device = gpu;
      double joules = 0.0;
      if (!read(&joules)) break;
      char uuid[AMDSMI_GPU_UUID_SIZE] = {0};
      unsigned int length = sizeof(uuid);
      amdsmi_get_gpu_device_uuid(gpu, &length, uuid);
      amdsmi_asic_info_t asic{};
      amdsmi_get_gpu_asic_info(gpu, &asic);
      // MI300A: the counter covers the whole socket, with the CPU cores and the memory.
      const char *scope = asic.device_id == 0x74a0 ? "apu" : "gpu";
      return Gpu{index, uuid, "amdsmi_energy_counter", scope, true, "HIP", 3, hip_device};
    }
    ++index;
  }
  std::cerr << "[energy-dashboard-connector] Warning: amd-smi has no energy counter for HIP device "
            << hip_device << ", no GPU is sampled\n";
  amdsmi_shut_down();
  return std::nullopt;
}

bool read(double *value) {
  uint64_t count = 0, timestamp = 0;
  float resolution = 0.0f;
  // 0 comes from the second die of an MI250, whose energy is counted on the first one. All
  // bits set means that the driver does not report the counter.
  if (amdsmi_get_energy_count(g_device, &count, &resolution, &timestamp) != AMDSMI_STATUS_SUCCESS ||
      count == 0 || count == UINT64_MAX) {
    return false;
  }
  // The amdgpu driver counts in units of 2^-16 J, 15.259 uJ. `resolution` is that value rounded
  // to 15.3 uJ, which makes every energy 0.27% too high.
  *value = static_cast<double>(count) / 65536.0;
  return true;
}

void close() { amdsmi_shut_down(); }

} // namespace KokkosTools::EnergyProfiler::GpuSensor
