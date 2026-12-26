#include "arch/smp.h"

#include "arch/cpu.h"
#include "arch/time.h"
#include "common/log.h"
#include "common/panic.h"
#include "dev/acpi.h"
#include "dev/acpi/tables/madt.h"
#include "lib/mem.h"
#include "memory/heap.h"
#include "memory/pmm.h"

#include "arch/x86_64/cpu.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/lapic.h"
#include "arch/x86_64/smp.h"

#include <stdint.h>

#define INIT_DELAY_US 10000
#define SIPI_DELAY_US 200

// has to match boot_info in apinit.asm
typedef struct [[gnu::packed]] {
    uint8_t init;
    uint8_t lapic_id;
    uint32_t pml4;
    uint64_t park_address;
    uint64_t stack;
    uint16_t gdtr_limit;
    uint32_t gdtr_base;
    uint8_t set_nx;
    uint8_t set_la57;
} ap_info_t;

extern nullptr_t g_x86_64_apinit_start[];
extern nullptr_t g_x86_64_apinit_end[];

void *g_x86_64_smp_reserved_init_page;

smp_cpu_t *arch_smp_discover_cpus() {
    madt_t *madt = (madt_t *) acpi_find_table(g_rsdp, "APIC");
    if(madt == nullptr) {
        log(LOG_LEVEL_WARN, "Failed to find APIC table");
        return nullptr;
    }

    smp_cpu_t *cpus = nullptr;
    for(size_t count = sizeof(madt_t); count < madt->sdt_header.length; count += ((madt_record_t *) ((uintptr_t) madt + count))->length) {
        madt_record_t *record = (madt_record_t *) ((uintptr_t) madt + count);

        uint32_t lapic_id;
        switch(record->type) {
            case MADT_LAPIC: {
                if(record->length < sizeof(madt_record_lapic_t)) {
                    log(LOG_LEVEL_WARN, "Found MADT LAPIC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_lapic_t));
                    continue;
                }

                madt_record_lapic_t *lapic_record = (madt_record_lapic_t *) record;
                if((lapic_record->flags & MADT_LAPIC_FLAG_ENABLED) == 0) continue;
                lapic_id = lapic_record->lapic_id;
            } break;
            case MADT_LX2APIC: {
                if(record->length < sizeof(madt_record_x2apic_t)) {
                    log(LOG_LEVEL_WARN, "Found MADT x2APIC record that is shorter than expected (%#x/%#zx)", record->length, sizeof(madt_record_x2apic_t));
                    continue;
                }

                madt_record_x2apic_t *lapic_record = (madt_record_x2apic_t *) record;
                if((lapic_record->flags & MADT_LAPIC_FLAG_ENABLED) == 0) continue;
                lapic_id = lapic_record->lapic_id;
            } break;
        }

        smp_cpu_t *cpu = heap_alloc(sizeof(smp_cpu_t));
        cpu->init_failed = false;
        cpu->park_address = nullptr;
        cpu->lapic_id = lapic_id;
        cpu->is_bsp = lapic_id == g_x86_64_cpu_bsp_lapic_id;
        cpu->next = cpus;
        cpus = cpu;
    }

    return cpus;
}

void arch_smp_initialize_aps(smp_cpu_t *cpu_list, ptm_address_space_t *address_space, uint64_t stack_pgcnt, uint64_t hhdm_offset) {
    size_t apinit_size = (uintptr_t) g_x86_64_apinit_end - (uintptr_t) g_x86_64_apinit_start;
    if(apinit_size + sizeof(ap_info_t) > PMM_GRANULARITY) panic("Unable to fit AP initialization code into a page");
    memcpy(g_x86_64_smp_reserved_init_page, (void *) g_x86_64_apinit_start, apinit_size);

    ap_info_t *ap_info = (ap_info_t *) (g_x86_64_smp_reserved_init_page + apinit_size);
    ap_info->pml4 = (uintptr_t) address_space->top_page_table;
    ap_info->gdtr_limit = g_x86_64_gdt_limit;
    ap_info->gdtr_base = (uintptr_t) g_x86_64_gdt;
    ap_info->set_nx = g_x86_64_cpu_nx_support;
    ap_info->set_la57 = g_x86_64_cpu_la57_support;

    for(smp_cpu_t *cpu = cpu_list; cpu; cpu = cpu->next) {
        if(cpu->is_bsp) continue;

        log(LOG_LEVEL_INFO, "Initializing cpu [lapic id %" LOGFMT_U64 "]", cpu_list->lapic_id);
        cpu->park_address = heap_alloc(sizeof(uint64_t) + sizeof(uint64_t));
        *cpu->park_address = 0;

        ap_info->init = 0;
        ap_info->lapic_id = cpu->lapic_id;
        ap_info->park_address = (uintptr_t) cpu->park_address;
        ap_info->stack = (uintptr_t) pmm_alloc(PMM_AREA_STANDARD, stack_pgcnt) + (PMM_GRANULARITY * stack_pgcnt) + hhdm_offset;

        asm volatile("" : : : "memory");

        x86_64_lapic_ipi_init(cpu->lapic_id);
        arch_time_stall(INIT_DELAY_US);
        x86_64_lapic_ipi_startup(cpu->lapic_id, g_x86_64_smp_reserved_init_page);
        arch_time_stall(SIPI_DELAY_US);
        x86_64_lapic_ipi_startup(cpu->lapic_id, g_x86_64_smp_reserved_init_page);

        if(!cpu->init_failed) {
            for(uint32_t waited = 0; waited < SMP_AP_INIT_TIMEOUT_US; waited += SMP_AP_INIT_POLL_US) {
                arch_time_stall(SMP_AP_INIT_POLL_US);
                uint8_t value = 0;
                asm volatile("lock xadd %0, %1" : "+r"(value) : "m"(ap_info->init) : "memory");
                if(value > 0) goto end;
            }
            log(LOG_LEVEL_WARN, "AP timed out");
            cpu->init_failed = true;
        }

    end:
        if(cpu->init_failed) {
            log(LOG_LEVEL_WARN, "Failed to initialize cpu [lapic id %" LOGFMT_U64 "]", cpu->lapic_id);
        } else {
            log(LOG_LEVEL_INFO, "Successfully initialized cpu [lapic id %" LOGFMT_U64 "]", cpu->lapic_id);
        }
    }
}
