// CUDA driver stub: the process uses the one GPU that CUDA_VISIBLE_DEVICES selects (0 by
// default) and sees it as device 0. Set CUDA_STUB_NO_DEVICE to act like a process without CUDA.
#include <cstdlib>
#include <cstring>

extern "C" {
int cuCtxGetDevice(int *device) {
  if (std::getenv("CUDA_STUB_NO_DEVICE")) return 201;  // CUDA_ERROR_INVALID_CONTEXT
  *device = 0;
  return 0;
}
int cuDeviceGetUuid(unsigned char *uuid, int device) {
  const char *visible = std::getenv("CUDA_VISIBLE_DEVICES");
  std::memset(uuid, 0xab, 16);
  uuid[15] = static_cast<unsigned char>((visible ? std::atoi(visible) : 0) + device);
  return 0;
}
}
