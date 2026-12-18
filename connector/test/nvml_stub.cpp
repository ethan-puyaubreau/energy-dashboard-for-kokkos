// NVML stub: one GPU at a constant 100 W. nvmlDeviceGetPowerUsage reports 50 W instead,
// so the trace shows which call the connector used. Set NVML_STUB_NO_INSTANT to act like a
// driver without the instant power field.
#include "nvml.h"

#include <cstdlib>

extern "C" {
nvmlReturn_t nvmlInit(void) { return NVML_SUCCESS; }
nvmlReturn_t nvmlShutdown(void) { return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetCount(unsigned int *count) {
  *count = 1;
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetHandleByIndex(unsigned int, nvmlDevice_t *device) {
  *device = nullptr;
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetPowerUsage(nvmlDevice_t, unsigned int *power) {
  *power = 50000;  // milliwatts
  return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetFieldValues(nvmlDevice_t, int count, nvmlFieldValue_t *values) {
  for (int i = 0; i < count; ++i) {
    if (values[i].fieldId != NVML_FI_DEV_POWER_INSTANT || std::getenv("NVML_STUB_NO_INSTANT")) {
      values[i].nvmlReturn = NVML_ERROR_NOT_SUPPORTED;
      continue;
    }
    values[i].valueType = NVML_VALUE_TYPE_UNSIGNED_INT;
    values[i].value.uiVal = 100000;  // milliwatts
    values[i].nvmlReturn = NVML_SUCCESS;
  }
  return NVML_SUCCESS;
}
}
