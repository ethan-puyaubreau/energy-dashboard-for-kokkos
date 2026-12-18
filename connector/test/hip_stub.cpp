// HIP stub: the process uses the one GPU that HIP_VISIBLE_DEVICES selects (0 by default) and
// sees it as device 0. Set HIP_STUB_NO_DEVICE to act like a process without a GPU.
#include <cstdio>
#include <cstdlib>

extern "C" {
int hipGetDevice(int *device) {
  if (std::getenv("HIP_STUB_NO_DEVICE")) return 100;  // hipErrorNoDevice
  *device = 0;
  return 0;
}
int hipDeviceGetPCIBusId(char *pci, int length, int) {
  const char *visible = std::getenv("HIP_VISIBLE_DEVICES");
  std::snprintf(pci, length, "0000:%s:00.0", visible && std::atoi(visible) == 1 ? "27" : "03");
  return 0;
}
}
