// Minimal stand-in for the amd-smi header: only what the connector calls.
// Used to build and test the connector on machines without a GPU.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { AMDSMI_STATUS_SUCCESS = 0, AMDSMI_STATUS_INVAL = 1 } amdsmi_status_t;
typedef enum { AMDSMI_INIT_AMD_GPUS = 2 } amdsmi_init_flags_t;
typedef void *amdsmi_socket_handle;
typedef void *amdsmi_processor_handle;

#define AMDSMI_GPU_UUID_SIZE 38

typedef union {
  struct {
    uint64_t function_number : 3;
    uint64_t device_number : 5;
    uint64_t bus_number : 8;
    uint64_t domain_number : 48;
  };
  uint64_t as_uint;
} amdsmi_bdf_t;

typedef struct {
  uint64_t device_id;
} amdsmi_asic_info_t;

amdsmi_status_t amdsmi_init(uint64_t flags);
amdsmi_status_t amdsmi_shut_down(void);
amdsmi_status_t amdsmi_get_socket_handles(uint32_t *count, amdsmi_socket_handle *sockets);
amdsmi_status_t amdsmi_get_processor_handles(amdsmi_socket_handle socket, uint32_t *count,
                                             amdsmi_processor_handle *processors);
amdsmi_status_t amdsmi_get_gpu_device_bdf(amdsmi_processor_handle gpu, amdsmi_bdf_t *bdf);
amdsmi_status_t amdsmi_get_gpu_device_uuid(amdsmi_processor_handle gpu, unsigned int *length, char *uuid);
amdsmi_status_t amdsmi_get_gpu_asic_info(amdsmi_processor_handle gpu, amdsmi_asic_info_t *info);
amdsmi_status_t amdsmi_get_energy_count(amdsmi_processor_handle gpu, uint64_t *count,
                                        float *resolution, uint64_t *timestamp);

#ifdef __cplusplus
}
#endif
