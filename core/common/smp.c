#include "arch/smp.h"

#include "common/log.h"
#include "common/panic.h"
#include "dev/acpi/tables/madt.h"
#include "dev/firmware.h"
#include "lib/mem.h"
#include "lib/string.h"
#include "memory/heap.h"
#include "memory/pmm.h"

#include <esh_dtb.h>
#include <stdint.h>

#if defined(__ARCH_X86_64)
#define LAPIC_FLAG_ENABLED (1 << 0)

static inline smp_cpu_t *parse_lapic_entry(madt_record_t *record) {
    if(record->length < sizeof(madt_record_lapic_t)) {
        log(LOG_LEVEL_WARN, "Found MADT LAPIC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_lapic_t));
        return nullptr;
    }

    madt_record_lapic_t *lapic_record = (madt_record_lapic_t *) record;
    if((lapic_record->flags & LAPIC_FLAG_ENABLED) == 0) return nullptr;

    smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
    cpu->init_failed = false;
    cpu->park_address = nullptr;
    cpu->lapic_id = lapic_record->lapic_id;
    cpu->is_bsp = lapic_record->lapic_id == g_firmware.boot_cpu_id;
    return cpu;
}

static inline smp_cpu_t *parse_x2apic_entry(madt_record_t *record) {
    if(record->length < sizeof(madt_record_x2apic_t)) {
        log(LOG_LEVEL_WARN, "Found MADT x2APIC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_x2apic_t));
        return nullptr;
    }

    madt_record_x2apic_t *lapic_record = (madt_record_x2apic_t *) record;
    if((lapic_record->flags & LAPIC_FLAG_ENABLED) == 0) return nullptr;

    smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
    cpu->init_failed = false;
    cpu->park_address = nullptr;
    cpu->lapic_id = lapic_record->lapic_id;
    cpu->is_bsp = lapic_record->lapic_id == g_firmware.boot_cpu_id;
    return cpu;
}
#endif

#if defined(__ARCH_AARCH64)
#define GICC_FLAG_ENABLED (1 << 0)

static inline smp_cpu_t *parse_gicc_entry(madt_record_t *record) {
    if(record->length < sizeof(madt_record_gicc_t)) {
        log(LOG_LEVEL_WARN, "Found MADT GICC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_gicc_t));
        return nullptr;
    }

    madt_record_gicc_t *gicc_record = (madt_record_gicc_t *) record;
    if((gicc_record->flags & GICC_FLAG_ENABLED) == 0) return nullptr;

    smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
    cpu->init_failed = false;
    cpu->park_address = nullptr;
    cpu->mpidr = gicc_record->mpidr;
    cpu->is_bsp = gicc_record->mpidr == g_firmware.boot_cpu_id;
    return cpu;
}
#endif

#if defined(__ARCH_RISCV64)
#define RINTC_FLAG_ENABLED (1 << 0)

static inline smp_cpu_t *parse_rintc_entry(madt_record_t *record) {
    if(record->length < sizeof(madt_record_rintc_t)) {
        log(LOG_LEVEL_WARN, "Found MADT RINTC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_rintc_t));
        return nullptr;
    }

    madt_record_rintc_t *rintc_record = (madt_record_rintc_t *) record;
    if((rintc_record->flags & RINTC_FLAG_ENABLED) == 0) return nullptr;

    smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
    cpu->init_failed = false;
    cpu->park_address = nullptr;
    cpu->hartid = rintc_record->hartid;
    cpu->is_bsp = rintc_record->hartid == g_firmware.boot_cpu_id;
    return cpu;
}
#endif


smp_cpu_t *smp_discover_cpus_acpi() {
    madt_t *madt = (madt_t *) acpi_find_table(firmware_get_rdsp(), "APIC");
    if(madt == nullptr) {
        log(LOG_LEVEL_WARN, "Failed to find APIC table");
        return nullptr;
    }

    smp_cpu_t *cpus = nullptr;
    for(size_t count = sizeof(madt_t); count < madt->sdt_header.length; count += ((madt_record_t *) ((uintptr_t) madt + count))->length) {
        madt_record_t *record = (madt_record_t *) ((uintptr_t) madt + count);
        smp_cpu_t *cpu = nullptr;
        switch(record->type) {
#if defined(__ARCH_X86_64)
            case MADT_LAPIC:   cpu = parse_lapic_entry(record); break;
            case MADT_LX2APIC: cpu = parse_x2apic_entry(record); break;
#endif
#if defined(__ARCH_AARCH64)
            case MADT_GICC: cpu = parse_gicc_entry(record); break;
#endif
#if defined(__ARCH_RISCV64)
            case MADT_RINTC: cpu = parse_rintc_entry(record); break;
#endif
        }

        if(cpu != nullptr) {
            cpu->next = cpus;
            cpus = cpu;
        }
    }
    return cpus;
}

#if defined(__ARCH_RISCV64)

#define ISA_EXT(C) (1u << ((C) - 'a'))
#define ISA_BASELINE (ISA_EXT('i') | ISA_EXT('m') | ISA_EXT('a') | ISA_EXT('f') | ISA_EXT('d') | ISA_EXT('c'))

static uint32_t parse_isa_string(const char *isa, size_t length) {
    static const char prefix[] = {'r', 'v', '6', '4'};
    if(length < sizeof(prefix)) return 0;
    for(size_t i = 0; i < sizeof(prefix); i++) {
        if(isa[i] != prefix[i]) return 0;
    }

    uint32_t extensions = 0;
    for(size_t i = sizeof(prefix); i < length && isa[i] != '\0'; i++) {
        char c = isa[i];

        if(c == '_' || c == 's' || c == 'x' || c == 'z') break;

        if(c == 'g') {
            extensions |= ISA_EXT('i') | ISA_EXT('m') | ISA_EXT('a') | ISA_EXT('f') | ISA_EXT('d');
        } else if(c >= 'a' && c <= 'z') {
            extensions |= ISA_EXT(c);
        }
    }
    return extensions;
}

static uint32_t parse_isa_extensions(const char *list, size_t length) {
    uint32_t extensions = 0;
    size_t start = 0;
    for(size_t i = 0; i < length; i++) {
        if(list[i] != '\0') continue;
        if(i - start == 1 && list[start] >= 'a' && list[start] <= 'z') extensions |= ISA_EXT(list[start]);
        start = i + 1;
    }
    return extensions;
}

static bool is_cpu_bootable(eshd_dtb *dtb, eshd_node node, uint32_t hart_id) {
    eshd_prop prop;

    if(eshd_find_prop(dtb, node, "status", &prop) && !eshd_bytes_eq_str(eshd_prop_value(dtb, prop), "okay") && !eshd_bytes_eq_str(eshd_prop_value(dtb, prop), "ok")) return false;

    if(!eshd_find_prop(dtb, node, "mmu-type", &prop) || eshd_bytes_eq_str(eshd_prop_value(dtb, prop), "riscv,none")) {
        log(LOG_LEVEL_WARN, "CPU has no mmu (hart %u)", hart_id);
        return false;
    }

    uint32_t extensions = 0;

    eshd_prop base_prop;
    if(eshd_find_prop(dtb, node, "riscv,isa-base", &base_prop) && eshd_find_prop(dtb, node, "riscv,isa-extensions", &prop)) {
        if(eshd_bytes_eq_str(eshd_prop_value(dtb, base_prop), "rv64i")) {
            eshd_bytes value = eshd_prop_value(dtb, prop);
            extensions = parse_isa_extensions(value.ptr, value.length);
        }
    } else if(eshd_find_prop(dtb, node, "riscv,isa", &prop)) {
        eshd_bytes value = eshd_prop_value(dtb, prop);
        extensions = parse_isa_string(value.ptr, value.length);
    }

    if((extensions & ISA_BASELINE) != ISA_BASELINE) {
        log(LOG_LEVEL_WARN, "CPU does not support rv64imafdc (hart %u)", hart_id);
        return false;
    }

    return true;
}

smp_cpu_t *smp_discover_cpus_device_tree() {
    eshd_dtb *dtb = firmware_get_dtb();
    if(dtb == nullptr) return nullptr;

    smp_cpu_t *cpus = nullptr;

    eshd_node current = eshd_root(dtb);
    while(eshd_find_next_compatible(dtb, current, "riscv", &current)) {
        eshd_prop prop;

        if(!eshd_find_prop(dtb, current, "device_type", &prop)) continue;
        if(!eshd_bytes_eq_str(eshd_prop_value(dtb, prop), "cpu")) continue;

        uint32_t hart_id;
        if(!eshd_find_prop(dtb, current, "reg", &prop)) continue;
        if(!eshd_bytes_extract_u32(eshd_prop_value(dtb, prop), 0, &hart_id)) {
            log(LOG_LEVEL_WARN, "Rejecting CPU with empty reg property");
            continue;
        }

        bool is_bsp = hart_id == g_firmware.boot_cpu_id;
        if(!is_cpu_bootable(dtb, current, hart_id)) {
            if(!is_bsp) {
                log(LOG_LEVEL_WARN, "Rejecting CPU (hart %u)", hart_id);
                continue;
            }

            log(LOG_LEVEL_WARN, "BSP CPU appears not bootable, but continuing...");
        }

        smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
        cpu->next = cpus;
        cpus = cpu;

        cpu->init_failed = false;
        cpu->park_address = nullptr;
        cpu->hartid = hart_id;
        cpu->is_bsp = is_bsp;
    }

    return cpus;
}
#else
smp_cpu_t *smp_discover_cpus_device_tree() {
    return nullptr;
}
#endif


smp_cpu_t *smp_discover_cpus() {
    smp_cpu_t *result = nullptr;

    result = smp_discover_cpus_device_tree();
    if(result != nullptr) return result;

    result = smp_discover_cpus_acpi();
    if(result != nullptr) return result;

    log(LOG_LEVEL_WARN, "Failed to detect smp cpu information, will not start APs!");

    return nullptr;
}
