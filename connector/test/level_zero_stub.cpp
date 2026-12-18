// Level Zero stub: two cards of two tiles, on PCI buses 2c and 5a, whose counters grow at 100
// and 200 W. Each tile is a device and has its own power domain at 10 W, listed before the one
// of the card. ZE_AFFINITY_MASK selects one card. Set ZE_STUB_NO_DEVICE for a machine without
// a GPU, ZES_STUB_NO_POWER for one without power domains. With ZES_ENABLE_SYSMAN=1, as the SYCL
// runtime sets it, zesInit fails and the Sysman calls accept the core device handles.
#include "level_zero/ze_api.h"
#include "level_zero/zes_api.h"

#include <chrono>
#include <cstdlib>

static int cards[2], tiles[4], domains[6];  // domains: tile, tile, card of each card
static uint32_t bus_of(long card) { return card ? 0x5a : 0x2c; }

template <typename Handle>
static long index_of(Handle handle, int *first) {
  return reinterpret_cast<int *>(handle) - first;
}
// Card of a Sysman device, which is a tile handle when it comes from the core API.
static long card_of(zes_device_handle_t device) {
  const long tile = index_of(device, tiles);
  return tile >= 0 && tile < 4 ? tile / 2 : index_of(device, cards);
}
template <typename Handle>
static ze_result_t list(uint32_t *count, Handle *out, int *first, uint32_t n) {
  *count = n;
  for (uint32_t i = 0; out && i < n; ++i) out[i] = reinterpret_cast<Handle>(first + i);
  return ZE_RESULT_SUCCESS;
}

extern "C" {
ze_result_t zeInit(uint32_t) {
  return std::getenv("ZE_STUB_NO_DEVICE") ? ZE_RESULT_ERROR_UNINITIALIZED : ZE_RESULT_SUCCESS;
}
ze_result_t zeDriverGet(uint32_t *count, ze_driver_handle_t *drivers) {
  return list(count, drivers, cards, 1);
}
ze_result_t zeDeviceGet(ze_driver_handle_t, uint32_t *count, ze_device_handle_t *devices) {
  const char *mask = std::getenv("ZE_AFFINITY_MASK");
  return list(count, devices, mask ? tiles + 2 * std::atoi(mask) : tiles, mask ? 2 : 4);
}
ze_result_t zeDevicePciGetPropertiesExt(ze_device_handle_t device, ze_pci_ext_properties_t *pci) {
  pci->address = {0, bus_of(index_of(device, tiles) / 2), 0, 0};
  return ZE_RESULT_SUCCESS;
}

ze_result_t zesInit(uint32_t) {
  return std::getenv("ZES_ENABLE_SYSMAN") ? ZE_RESULT_ERROR_UNINITIALIZED : ZE_RESULT_SUCCESS;
}
ze_result_t zesDriverGet(uint32_t *count, zes_driver_handle_t *drivers) {
  return list(count, drivers, cards, 1);
}
ze_result_t zesDeviceGet(zes_driver_handle_t, uint32_t *count, zes_device_handle_t *devices) {
  return list(count, devices, cards, 2);
}
ze_result_t zesDeviceGetProperties(zes_device_handle_t device, zes_device_properties_t *properties) {
  for (int i = 0; i < 16; ++i) properties->core.uuid.id[i] = static_cast<uint8_t>(i);
  properties->core.uuid.id[0] = static_cast<uint8_t>(0xa0 + card_of(device));
  return ZE_RESULT_SUCCESS;
}
ze_result_t zesDevicePciGetProperties(zes_device_handle_t device, zes_pci_properties_t *pci) {
  pci->address = {0, bus_of(card_of(device)), 0, 0};
  return ZE_RESULT_SUCCESS;
}
ze_result_t zesDeviceEnumPowerDomains(zes_device_handle_t device, uint32_t *count, zes_pwr_handle_t *out) {
  return list(count, out, domains + 3 * card_of(device), std::getenv("ZES_STUB_NO_POWER") ? 0 : 3);
}
ze_result_t zesPowerGetProperties(zes_pwr_handle_t domain, zes_power_properties_t *properties) {
  properties->onSubdevice = index_of(domain, domains) % 3 != 2;
  return ZE_RESULT_SUCCESS;
}
ze_result_t zesPowerGetEnergyCounter(zes_pwr_handle_t domain, zes_power_energy_counter_t *counter) {
  const long i = index_of(domain, domains);
  const std::chrono::duration<double> t = std::chrono::steady_clock::now().time_since_epoch();
  const double watts = i % 3 != 2 ? 10.0 : 100.0 * static_cast<double>(i / 3 + 1);
  counter->energy = static_cast<uint64_t>(watts * t.count() * 1e6);
  counter->timestamp = static_cast<uint64_t>(t.count() * 1e6);
  return ZE_RESULT_SUCCESS;
}
}
