// Minimal stand-in for the Level Zero Sysman header: only what the connector calls.
#pragma once

#include "ze_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  ZES_STRUCTURE_TYPE_DEVICE_PROPERTIES = 0x1,
  ZES_STRUCTURE_TYPE_PCI_PROPERTIES = 0x2,
  ZES_STRUCTURE_TYPE_POWER_PROPERTIES = 0xd
} zes_structure_type_t;
typedef struct _zes_driver_handle_t *zes_driver_handle_t;
typedef struct _zes_device_handle_t *zes_device_handle_t;
typedef struct _zes_pwr_handle_t *zes_pwr_handle_t;

typedef struct {
  zes_structure_type_t stype;
  void *pNext;
  ze_device_properties_t core;
} zes_device_properties_t;
typedef struct {
  uint32_t domain, bus, device, function;
} zes_pci_address_t;
typedef struct {
  zes_structure_type_t stype;
  void *pNext;
  zes_pci_address_t address;
} zes_pci_properties_t;
typedef struct {
  zes_structure_type_t stype;
  void *pNext;
  ze_bool_t onSubdevice;
} zes_power_properties_t;
typedef struct {
  uint64_t energy;     // microjoules
  uint64_t timestamp;  // microseconds
} zes_power_energy_counter_t;

ze_result_t zesInit(uint32_t flags);
ze_result_t zesDriverGet(uint32_t *count, zes_driver_handle_t *drivers);
ze_result_t zesDeviceGet(zes_driver_handle_t driver, uint32_t *count, zes_device_handle_t *devices);
ze_result_t zesDeviceGetProperties(zes_device_handle_t device, zes_device_properties_t *properties);
ze_result_t zesDevicePciGetProperties(zes_device_handle_t device, zes_pci_properties_t *pci);
ze_result_t zesDeviceEnumPowerDomains(zes_device_handle_t device, uint32_t *count, zes_pwr_handle_t *domains);
ze_result_t zesPowerGetProperties(zes_pwr_handle_t domain, zes_power_properties_t *properties);
ze_result_t zesPowerGetEnergyCounter(zes_pwr_handle_t domain, zes_power_energy_counter_t *counter);

#ifdef __cplusplus
}
#endif
