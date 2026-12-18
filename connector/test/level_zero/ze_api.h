// Minimal stand-in for the Level Zero core header: only what the connector calls.
// Used to build and test the connector on machines without a GPU.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { ZE_RESULT_SUCCESS = 0, ZE_RESULT_ERROR_UNINITIALIZED = 0x78000001 } ze_result_t;
typedef enum { ZE_STRUCTURE_TYPE_PCI_EXT_PROPERTIES = 0x10008 } ze_structure_type_t;
typedef uint8_t ze_bool_t;
typedef struct _ze_driver_handle_t *ze_driver_handle_t;
typedef struct _ze_device_handle_t *ze_device_handle_t;

typedef struct {
  uint8_t id[16];
} ze_device_uuid_t;
typedef struct {
  ze_device_uuid_t uuid;
} ze_device_properties_t;
typedef struct {
  uint32_t domain, bus, device, function;
} ze_pci_address_ext_t;
typedef struct {
  ze_structure_type_t stype;
  void *pNext;
  ze_pci_address_ext_t address;
} ze_pci_ext_properties_t;

ze_result_t zeInit(uint32_t flags);
ze_result_t zeDriverGet(uint32_t *count, ze_driver_handle_t *drivers);
ze_result_t zeDeviceGet(ze_driver_handle_t driver, uint32_t *count, ze_device_handle_t *devices);
ze_result_t zeDevicePciGetPropertiesExt(ze_device_handle_t device, ze_pci_ext_properties_t *pci);

#ifdef __cplusplus
}
#endif
