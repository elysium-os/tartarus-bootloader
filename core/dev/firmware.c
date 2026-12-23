#include "firmware.h"

#include "arch/acpi.h"
#include "arch/dtb.h"
#include "dev/dtb.h"

firmware_t g_firmware = {
    .dtb = nullptr,
    .rsdp = nullptr,
};

void *firmware_get_rdsp() {
    static bool cached = false;
    if(cached || g_firmware.rsdp != nullptr) { return g_firmware.rsdp; }

    g_firmware.rsdp = arch_acpi_find_rsdp();
    cached = true;
    return g_firmware.rsdp;
}

eshd_dtb *firmware_get_dtb() {
    static bool cached = false;
    if(cached || g_firmware.dtb != nullptr) { return g_firmware.dtb; }

    void *dtb_blob = arch_dtb_find_dtb();
    if(dtb_blob != nullptr) g_firmware.dtb = dtb_init(dtb_blob);

    cached = true;

    return g_firmware.dtb;
}
