#pragma once

#include <esh_dtb.h>
#include <stdint.h>

typedef struct {
    // dtb and rsdp can be null
    eshd_dtb *dtb;
    void *rsdp;

    // lapic, mpidr, hartid of the boot core
    uint64_t boot_cpu_id;
} firmware_t;

extern firmware_t g_firmware;

void *firmware_get_rdsp();
eshd_dtb *firmware_get_dtb();
