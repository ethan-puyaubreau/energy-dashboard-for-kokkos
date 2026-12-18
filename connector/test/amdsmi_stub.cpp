// amd-smi stub: two GPUs, on PCI buses 03 and 27, whose counters grow at 100 and 200 W.
// Set AMDSMI_STUB_NO_COUNTER for a counter stuck at 0, AMDSMI_STUB_APU to act like an MI300A.
#include "amd_smi/amdsmi.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

static int gpus[2];
static int index_of(void *gpu) { return static_cast<int>(static_cast<int *>(gpu) - gpus); }

extern "C" {
amdsmi_status_t amdsmi_init(uint64_t) { return AMDSMI_STATUS_SUCCESS; }
amdsmi_status_t amdsmi_shut_down(void) { return AMDSMI_STATUS_SUCCESS; }
amdsmi_status_t amdsmi_get_socket_handles(uint32_t *count, amdsmi_socket_handle *sockets) {
  *count = 2;
  for (int i = 0; sockets && i < 2; ++i) sockets[i] = &gpus[i];
  return AMDSMI_STATUS_SUCCESS;
}
amdsmi_status_t amdsmi_get_processor_handles(amdsmi_socket_handle socket, uint32_t *count,
                                             amdsmi_processor_handle *processors) {
  *count = 1;
  if (processors) processors[0] = socket;
  return AMDSMI_STATUS_SUCCESS;
}
amdsmi_status_t amdsmi_get_gpu_device_bdf(amdsmi_processor_handle gpu, amdsmi_bdf_t *bdf) {
  bdf->as_uint = 0;
  bdf->bus_number = index_of(gpu) ? 0x27 : 0x03;
  return AMDSMI_STATUS_SUCCESS;
}
amdsmi_status_t amdsmi_get_gpu_device_uuid(amdsmi_processor_handle gpu, unsigned int *length, char *uuid) {
  std::snprintf(uuid, *length, "ababab0%d-0000-1000-80ab-abababababab", index_of(gpu));
  return AMDSMI_STATUS_SUCCESS;
}
amdsmi_status_t amdsmi_get_gpu_asic_info(amdsmi_processor_handle, amdsmi_asic_info_t *info) {
  info->device_id = std::getenv("AMDSMI_STUB_APU") ? 0x74a0 : 0x740f;
  return AMDSMI_STATUS_SUCCESS;
}
amdsmi_status_t amdsmi_get_energy_count(amdsmi_processor_handle gpu, uint64_t *count,
                                        float *resolution, uint64_t *timestamp) {
  const std::chrono::duration<double> t = std::chrono::steady_clock::now().time_since_epoch();
  const double joules = 100.0 * (index_of(gpu) + 1) * t.count();
  *count = std::getenv("AMDSMI_STUB_NO_COUNTER") ? 0 : static_cast<uint64_t>(joules * 65536.0);
  *resolution = 15.3f;
  *timestamp = 0;
  return AMDSMI_STATUS_SUCCESS;
}
}
