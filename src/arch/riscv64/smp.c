#include "arch/smp.h"

#include "arch/cpu.h"
#include "arch/time.h"
#include "common/log.h"
#include "dev/acpi.h"
#include "dev/acpi/tables/madt.h"
#include "dev/acpi/tables/rhct.h"
#include "dev/dtb.h"
#include "esh_dtb.h"
#include "memory/heap.h"
#include "memory/pmm.h"

#include "arch/riscv64/cpu.h"
#include "arch/riscv64/csr.h"
#include "arch/riscv64/sbi.h"

#include <stddef.h>
#include <stdint.h>

#define ISA_EXT(C) (1u << ((C) - 'a'))
#define ISA_BASELINE (ISA_EXT('i') | ISA_EXT('m') | ISA_EXT('a') | ISA_EXT('f') | ISA_EXT('d') | ISA_EXT('c'))

// has to match corresponding values in apinit.S
#define AP_INIT_OK 67
#define AP_INIT_SATP_UNSUPPORTED 68

// has to match boot_info in apinit.S
typedef struct {
    uint64_t init;
    uint64_t stack;
    uint64_t satp;
    uint64_t park_address;
} ap_info_t;

extern nullptr_t g_riscv64_apinit_start[];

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

static size_t mmu_level_count_device_tree(eshd_dtb *dtb, eshd_node node) {
    eshd_prop prop;
    if(!eshd_find_prop(dtb, node, "mmu-type", &prop)) return 0;

    eshd_bytes mmu = eshd_prop_value(dtb, prop);
    if(eshd_bytes_eq_str(mmu, "riscv,sv57")) return 5;
    if(eshd_bytes_eq_str(mmu, "riscv,sv48")) return 4;
    if(eshd_bytes_eq_str(mmu, "riscv,sv39")) return 3;
    return 0;
}

static size_t mmu_level_count_acpi(rhct_t *rhct, uint32_t acpi_processor_uid) {
    size_t base = (size_t) rhct->nodes_offset;
    for(size_t i = 0; i < rhct->node_count; i++) {
        rhct_node_t *node = (rhct_node_t *) ((uintptr_t) rhct + base);
        base += node->length;
        if(node->type != ACPI_RHCT_ENTRY_TYPE_HART_INFO) continue;

        rhct_node_hart_info_t *hart_info = (rhct_node_hart_info_t *) node;
        if(hart_info->acpi_processor_uid != acpi_processor_uid) continue;

        for(size_t j = 0; j < hart_info->offset_count; j++) {
            rhct_node_t *ref = (rhct_node_t *) ((uintptr_t) rhct + hart_info->offsets[j]);
            if(ref->type != ACPI_RHCT_ENTRY_TYPE_MMU) continue;

            switch(((rhct_node_mmu_t *) ref)->mmu_type) {
                case ACPI_RHCT_MMU_TYPE_SV57: return 5;
                case ACPI_RHCT_MMU_TYPE_SV48: return 4;
                case ACPI_RHCT_MMU_TYPE_SV39: return 3;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

static void limit_max_level_count(uint64_t hartid, size_t level_count) {
    if(level_count == 0) {
        log(LOG_LEVEL_WARN, "Could not determine mmu-type of hart %" LOGFMT_U64 ", not accounting for it", hartid);
        return;
    }

    log(LOG_LEVEL_DEBUG, "Hart %" LOGFMT_U64 " supports up to sv%d", hartid, (int) (12 + 9 * level_count));
    if(level_count < g_riscv64_cpu_max_level_count) g_riscv64_cpu_max_level_count = level_count;
}

static smp_cpu_t *discover_cpus_device_tree(eshd_dtb *dtb) {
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

        bool is_bsp = hart_id == g_riscv64_cpu_bsp_hart_id;
        if(!is_cpu_bootable(dtb, current, hart_id)) {
            if(!is_bsp) {
                log(LOG_LEVEL_WARN, "Rejecting CPU (hart %u)", hart_id);
                continue;
            }

            log(LOG_LEVEL_WARN, "BSP CPU appears not bootable, but continuing...");
        }

        limit_max_level_count(hart_id, mmu_level_count_device_tree(dtb, current));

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

static smp_cpu_t *discover_cpus_acpi(acpi_rsdp_t *rsdp) {
    madt_t *madt = (madt_t *) acpi_find_table(rsdp, "APIC");
    if(madt == nullptr) {
        log(LOG_LEVEL_WARN, "Failed to find APIC table");
        return nullptr;
    }

    rhct_t *rhct = (rhct_t *) acpi_find_table(rsdp, "RHCT");
    if(rhct == nullptr) log(LOG_LEVEL_WARN, "Failed to find RHCT table, cannot account for CPU mmu-types");

    smp_cpu_t *cpus = nullptr;
    for(size_t count = sizeof(madt_t); count < madt->sdt_header.length; count += ((madt_record_t *) ((uintptr_t) madt + count))->length) {
        madt_record_t *record = (madt_record_t *) ((uintptr_t) madt + count);
        if(record->type != MADT_RINTC) continue;

        if(record->length < sizeof(madt_record_rintc_t)) {
            log(LOG_LEVEL_WARN, "Found MADT RINTC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_rintc_t));
            continue;
        }

        madt_record_rintc_t *rintc_record = (madt_record_rintc_t *) record;
        if((rintc_record->flags & MADT_RINTC_FLAG_ENABLED) == 0) continue;

        if(rhct != nullptr) limit_max_level_count(rintc_record->hartid, mmu_level_count_acpi(rhct, rintc_record->acpi_processor_uid));

        smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
        cpu->init_failed = false;
        cpu->park_address = nullptr;
        cpu->hartid = rintc_record->hartid;
        cpu->is_bsp = rintc_record->hartid == g_riscv64_cpu_bsp_hart_id;
        cpu->next = cpus;
        cpus = cpu;
    }
    return cpus;
}

smp_cpu_t *arch_smp_discover_cpus() {
    if(g_dtb != nullptr) return discover_cpus_device_tree(g_dtb);
    if(g_rsdp != nullptr) return discover_cpus_acpi(g_rsdp);
    return nullptr;
}

void arch_smp_initialize_aps(smp_cpu_t *cpu_list, ptm_address_space_t *address_space, uint64_t stack_pgcnt, uint64_t hhdm_offset) {
    uint64_t mode = 0;
    switch(address_space->level_count) {
        case 3: mode = RISCV64_CSR_SATP_MODE_SV39; break;
        case 4: mode = RISCV64_CSR_SATP_MODE_SV48; break;
        case 5: mode = RISCV64_CSR_SATP_MODE_SV57; break;
    }
    uint64_t satp = RISCV64_CSR_SATP_MAKE(mode, (uintptr_t) address_space->top_page_table);

    for(smp_cpu_t *cpu = cpu_list; cpu != nullptr; cpu = cpu->next) {
        if(cpu->is_bsp) continue;
        log(LOG_LEVEL_INFO, "Initializing cpu [hartid %" LOGFMT_U64 "]", cpu->hartid);

        cpu->park_address = heap_alloc(sizeof(uint64_t) + sizeof(uint64_t));
        *cpu->park_address = 0;

        ap_info_t *ap_info = (ap_info_t *) heap_alloc(sizeof(ap_info_t));
        ap_info->init = 0;
        ap_info->stack = (uintptr_t) pmm_alloc(PMM_AREA_STANDARD, stack_pgcnt) + (PMM_GRANULARITY * stack_pgcnt) + hhdm_offset;
        ap_info->satp = satp;
        ap_info->park_address = (uintptr_t) cpu->park_address;

        riscv64_sbi_ret_t ret = riscv64_sbi_start_hart(cpu->hartid, (uint64_t) g_riscv64_apinit_start, (uint64_t) ap_info);
        cpu->init_failed = ret.error != 0;

        if(!cpu->init_failed) {
            for(uint32_t waited = 0; waited < SMP_AP_INIT_TIMEOUT_US; waited += SMP_AP_INIT_POLL_US) {
                arch_time_stall(SMP_AP_INIT_POLL_US);
                uint64_t init = __atomic_load_n(&ap_info->init, __ATOMIC_ACQUIRE);
                if(init == AP_INIT_OK) goto end;
                if(init == AP_INIT_SATP_UNSUPPORTED) {
                    log(LOG_LEVEL_WARN, "AP does not support sv%d paging, it has been halted", PTM_VA_BITS(address_space));
                    cpu->init_failed = true;
                    goto end;
                }
            }
            log(LOG_LEVEL_WARN, "AP timed out");
            cpu->init_failed = true;
        }

    end:
        if(cpu->init_failed) {
            log(LOG_LEVEL_WARN, "Failed to initialize cpu [hartid %" LOGFMT_U64 "]", cpu->hartid);
        } else {
            log(LOG_LEVEL_INFO, "Successfully initialized cpu [hartid %" LOGFMT_U64 "]", cpu->hartid);
        }
    }
}
