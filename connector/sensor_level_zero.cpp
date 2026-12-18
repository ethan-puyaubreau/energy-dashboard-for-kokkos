// Intel GPUs: cumulative energy counter of the card through Level Zero Sysman. The call that
// reads power, zesPowerGetUsage, is missing from older versions of the library.
#include "gpu_sensor.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <level_zero/ze_api.h>
#include <level_zero/zes_api.h>
#include <tuple>
#include <vector>

namespace KokkosTools::EnergyProfiler::GpuSensor {

namespace {

zes_pwr_handle_t g_domain;

using PciAddress = std::tuple<uint32_t, uint32_t, uint32_t>;  // domain, bus, device

/**
 * @brief Lists the devices this process can use, after ZE_AFFINITY_MASK.
 */
std::vector<ze_device_handle_t> list_visible_devices() {
  std::vector<ze_device_handle_t> devices;
  uint32_t driver_count = 0;
  if (zeInit(0) != ZE_RESULT_SUCCESS || zeDriverGet(&driver_count, nullptr) != ZE_RESULT_SUCCESS) {
    return devices;
  }
  std::vector<ze_driver_handle_t> drivers(driver_count);
  zeDriverGet(&driver_count, drivers.data());
  for (ze_driver_handle_t driver : drivers) {
    uint32_t count = 0;
    zeDeviceGet(driver, &count, nullptr);
    std::vector<ze_device_handle_t> found(count);
    zeDeviceGet(driver, &count, found.data());
    devices.insert(devices.end(), found.begin(), found.end());
  }
  return devices;
}

/**
 * @brief Lists the cards behind these devices.
 *
 * Both tiles of a card can appear as separate devices: they count as one card.
 */
std::vector<PciAddress> list_cards(const std::vector<ze_device_handle_t> &devices) {
  std::vector<PciAddress> cards;
  for (ze_device_handle_t device : devices) {
    ze_pci_ext_properties_t pci{};
    pci.stype = ZE_STRUCTURE_TYPE_PCI_EXT_PROPERTIES;
    if (zeDevicePciGetPropertiesExt(device, &pci) != ZE_RESULT_SUCCESS) continue;
    const PciAddress card{pci.address.domain, pci.address.bus, pci.address.device};
    if (std::find(cards.begin(), cards.end(), card) == cards.end()) cards.push_back(card);
  }
  return cards;
}

/**
 * @brief Lists the devices of Sysman.
 *
 * The SYCL runtime sets ZES_ENABLE_SYSMAN, which turns Sysman on through zeInit. zesInit then
 * fails, and the visible devices are valid Sysman handles.
 */
std::vector<zes_device_handle_t> list_sysman_devices(const std::vector<ze_device_handle_t> &visible) {
  std::vector<zes_device_handle_t> devices;
  uint32_t driver_count = 0;
  if (zesInit(0) != ZE_RESULT_SUCCESS || zesDriverGet(&driver_count, nullptr) != ZE_RESULT_SUCCESS) {
    for (ze_device_handle_t device : visible) {
      devices.push_back(reinterpret_cast<zes_device_handle_t>(device));
    }
    return devices;
  }
  std::vector<zes_driver_handle_t> drivers(driver_count);
  zesDriverGet(&driver_count, drivers.data());
  for (zes_driver_handle_t driver : drivers) {
    uint32_t count = 0;
    zesDeviceGet(driver, &count, nullptr);
    std::vector<zes_device_handle_t> found(count);
    zesDeviceGet(driver, &count, found.data());
    devices.insert(devices.end(), found.begin(), found.end());
  }
  return devices;
}

/**
 * @brief Selects the power domain of the whole card, not the one of a single tile.
 */
bool select_card_domain(zes_device_handle_t device) {
  uint32_t count = 0;
  zesDeviceEnumPowerDomains(device, &count, nullptr);
  std::vector<zes_pwr_handle_t> domains(count);
  zesDeviceEnumPowerDomains(device, &count, domains.data());
  for (zes_pwr_handle_t domain : domains) {
    zes_power_properties_t properties{};
    properties.stype = ZES_STRUCTURE_TYPE_POWER_PROPERTIES;
    if (zesPowerGetProperties(domain, &properties) != ZE_RESULT_SUCCESS || properties.onSubdevice) continue;
    g_domain = domain;
    double joules = 0.0;
    if (read(&joules)) return true;
  }
  return false;
}

/**
 * @brief Formats the UUID like xpu-smi, last byte first.
 */
std::string read_uuid(zes_device_handle_t device) {
  zes_device_properties_t properties{};
  properties.stype = ZES_STRUCTURE_TYPE_DEVICE_PROPERTIES;
  if (zesDeviceGetProperties(device, &properties) != ZE_RESULT_SUCCESS) return "";
  std::string uuid;
  for (int i = 15; i >= 0; --i) {
    char hex[3];
    std::snprintf(hex, sizeof(hex), "%02x", properties.core.uuid.id[i]);
    uuid += hex;
    if (i == 12 || i == 10 || i == 8 || i == 6) uuid += '-';
  }
  return uuid;
}

} // namespace

std::optional<Gpu> open() {
  const std::vector<ze_device_handle_t> visible = list_visible_devices();
  const std::vector<PciAddress> cards = list_cards(visible);
  if (cards.empty()) {
    std::cerr << "[energy-dashboard-connector] Warning: Level Zero finds no GPU, no GPU is sampled\n";
    return std::nullopt;
  }
  // No C function tells which device a SYCL queue uses, so the choice must be left to the user.
  if (cards.size() > 1) {
    std::cerr << "[energy-dashboard-connector] Warning: this process can use " << cards.size()
              << " GPUs, no GPU is sampled. Set ZE_AFFINITY_MASK to the one it uses\n";
    return std::nullopt;
  }
  unsigned int index = 0;
  for (zes_device_handle_t device : list_sysman_devices(visible)) {
    zes_pci_properties_t pci{};
    pci.stype = ZES_STRUCTURE_TYPE_PCI_PROPERTIES;
    if (zesDevicePciGetProperties(device, &pci) == ZE_RESULT_SUCCESS &&
        PciAddress{pci.address.domain, pci.address.bus, pci.address.device} == cards[0] &&
        select_card_domain(device)) {
      return Gpu{index, read_uuid(device), "level_zero_energy_counter", "gpu", true, "SYCL", 7, -1};
    }
    ++index;
  }
  std::cerr << "[energy-dashboard-connector] Warning: Level Zero Sysman has no energy counter for "
               "this GPU, no GPU is sampled\n";
  return std::nullopt;
}

bool read(double *value) {
  zes_power_energy_counter_t counter{};
  if (zesPowerGetEnergyCounter(g_domain, &counter) != ZE_RESULT_SUCCESS) return false;
  *value = static_cast<double>(counter.energy) * 1e-6;  // microjoules
  return true;
}

void close() {}

} // namespace KokkosTools::EnergyProfiler::GpuSensor
