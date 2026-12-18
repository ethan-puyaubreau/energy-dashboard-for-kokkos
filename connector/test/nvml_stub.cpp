// NVML stub: three GPUs at a constant 100, 200 and 300 W. nvmlDeviceGetPowerUsage reports
// half of that, so the trace shows which call the connector used. Set NVML_STUB_NO_INSTANT to
// act like a driver without the instant power field.
#include "nvml.h"

#include <cstdlib>
#include <cstring>

static int gpus[3];
static nvmlDevice_t handle(unsigned int i) { return reinterpret_cast<nvmlDevice_t>(&gpus[i]); }
static unsigned int index_of(nvmlDevice_t d) {
  return static_cast<unsigned int>(reinterpret_cast<int *>(d) - gpus);
}

extern "C" {
nvmlReturn_t nvmlInit(void) { return NVML_SUCCESS; }
nvmlReturn_t nvmlShutdown(void) { return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetCount(unsigned int *count) {
  *count = 3;
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetHandleByIndex(unsigned int index, nvmlDevice_t *device) {
  *device = handle(index);
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetHandleByUUID(const char *uuid, nvmlDevice_t *device) {
  const char prefix[] = "GPU-abababab-abab-abab-abab-ababababab0";
  const size_t n = sizeof(prefix) - 1;
  if (std::strncmp(uuid, prefix, n) != 0 || uuid[n] < '0' || uuid[n] > '2' || uuid[n + 1]) {
    return NVML_ERROR_NOT_FOUND;
  }
  *device = handle(uuid[n] - '0');
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetIndex(nvmlDevice_t device, unsigned int *index) {
  *index = index_of(device);
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetPowerUsage(nvmlDevice_t device, unsigned int *power) {
  *power = 50000 * (index_of(device) + 1);  // milliwatts
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetFieldValues(nvmlDevice_t device, int count, nvmlFieldValue_t *values) {
  for (int i = 0; i < count; ++i) {
    if (values[i].fieldId != NVML_FI_DEV_POWER_INSTANT || std::getenv("NVML_STUB_NO_INSTANT")) {
      values[i].nvmlReturn = NVML_ERROR_NOT_SUPPORTED;
      continue;
    }
    values[i].valueType = NVML_VALUE_TYPE_UNSIGNED_INT;
    values[i].value.uiVal = 100000 * (index_of(device) + 1);  // milliwatts
    values[i].nvmlReturn = NVML_SUCCESS;
  }
  return NVML_SUCCESS;
}
}
