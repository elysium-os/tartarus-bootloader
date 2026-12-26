#include "arch/time.h"

#include "common/assert.h"
#include "common/log.h"
#include "common/panic.h"
#include "dev/acpi.h"
#include "dev/acpi/tables/rhct.h"
#include "dev/dtb.h"

#include "arch/riscv64/cpu.h"
#include "arch/riscv64/time.h"

#include <esh_dtb.h>
#include <stdint.h>

uint64_t g_riscv64_time_frequency = 0;

static uint64_t frequency_device_tree(eshd_dtb *dtb) {
    eshd_node cpus;
    if(!eshd_find_child(dtb, eshd_root(dtb), "cpus", &cpus)) {
        log(LOG_LEVEL_WARN, "/cpus dtb node not found");
        return 0;
    }

    eshd_prop prop;
    if(!eshd_find_prop(dtb, cpus, "timebase-frequency", &prop)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property not found in /cpus dtb node");
        return 0;
    }

    uint32_t value;
    if(!eshd_bytes_extract_u32(eshd_prop_value(dtb, prop), 0, &value)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property is empty");
        return 0;
    }

    return value;
}

static uint64_t frequency_acpi(acpi_rsdp_t *rsdp) {
    rhct_t *rhct = (rhct_t *) acpi_find_table(rsdp, "RHCT");
    if(rhct == nullptr) {
        log(LOG_LEVEL_WARN, "Failed to find RHCT table");
        return 0;
    }

    return rhct->time_base_frequency;
}

void arch_time_initialize() {
    uint64_t frequency = 0;
    if(g_dtb != nullptr) frequency = frequency_device_tree(g_dtb);
    if(frequency == 0 && g_rsdp != nullptr) frequency = frequency_acpi(g_rsdp);
    if(frequency == 0) panic("failed to detect timebase-frequency (device tree %s, acpi %s)", g_dtb != nullptr ? "present" : "missing", g_rsdp != nullptr ? "present" : "missing");

    log(LOG_LEVEL_INFO, "detected timebase-frequency = %" LOGFMT_U64 " Hz", frequency);

    g_riscv64_time_frequency = frequency;
}

void arch_time_stall(uint32_t microseconds) {
    ASSERT(g_riscv64_time_frequency != 0);
    uint64_t ticks = time_microseconds_to_ticks(microseconds, g_riscv64_time_frequency);
    uint64_t start = RISCV64_CPU_READ_TIME();
    while(RISCV64_CPU_READ_TIME() - start < ticks) riscv64_cpu_relax();
}
