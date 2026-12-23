#include "arch/ptm.h"

#include "common/log.h"
#include "common/panic.h"
#include "dev/acpi/tables/rhct.h"
#include "dev/firmware.h"
#include "lib/mem.h"
#include "memory/heap.h"
#include "memory/pmm.h"

#include "arch/riscv64/csr.h"

#include <esh_dtb.h>
#include <stddef.h>
#include <stdint.h>

#define PTE_V ((uint64_t) (1ULL << 0))
#define PTE_R ((uint64_t) (1ULL << 1))
#define PTE_W ((uint64_t) (1ULL << 2))
#define PTE_X ((uint64_t) (1ULL << 3))
#define PTE_G ((uint64_t) (1ULL << 5))
#define PTE_A ((uint64_t) (1ULL << 6))
#define PTE_D ((uint64_t) (1ULL << 7))
#define PTE_PPN_SHIFT 10
#define PTE_PPN_MASK ((uint64_t) (((uint64_t) 1 << 44) - 1))

#define PA_TO_PPN(pa) (((uint64_t) (uintptr_t) (pa) >> 12) & PTE_PPN_MASK)
#define PTE_TO_PA(pte) ((uintptr_t) (((pte) >> PTE_PPN_SHIFT) << 12))
#define VADDR_TO_INDEX(vaddr, level) ((unsigned int) (((uint64_t) (vaddr) >> (12 + 9 * ((int) (level) - 1))) & 0x1FFUL))

#define PAGE_SIZE_AT_LEVEL(level) ((uint64_t) PTM_PAGE_SIZE_4K << (9 * ((int) (level) - 1)))

static size_t detect_max_level_count_device_tree(eshd_dtb *dtb) {
    eshd_node root = eshd_root(dtb);

    eshd_node cpus_node;
    if(!eshd_find_child(dtb, root, "cpus", &cpus_node)) {
        log(LOG_LEVEL_WARN, "fdt: /cpus node not found");
        return 0;
    }

    eshd_node node;
    for(bool found = eshd_first_child(dtb, cpus_node, &node); found; found = eshd_next_sibling(dtb, node, &node)) {
        eshd_prop device_type_prop;
        if(!eshd_find_prop(dtb, node, "device_type", &device_type_prop)) continue;

        eshd_bytes device_type = eshd_prop_value(dtb, device_type_prop);
        if(!eshd_bytes_eq_str(device_type, "cpu")) continue;

        eshd_prop status_prop;
        if(!eshd_find_prop(dtb, node, "status", &status_prop)) continue;

        eshd_bytes status = eshd_prop_value(dtb, status_prop);
        if(!eshd_bytes_eq_str(status, "okay") && !eshd_bytes_eq_str(status, "ok")) continue;

        eshd_prop mmu_prop;
        if(!eshd_find_prop(dtb, node, "mmu-type", &mmu_prop)) continue;

        eshd_bytes mmu = eshd_prop_value(dtb, mmu_prop);

        if(eshd_bytes_eq_str(mmu, "riscv,sv57")) {
            log(LOG_LEVEL_DEBUG, "ptm: mmu-type = \"%.*s\"", (int) mmu.length, (const char *) mmu.ptr);
            return 5;
        }

        if(eshd_bytes_eq_str(mmu, "riscv,sv48")) {
            log(LOG_LEVEL_DEBUG, "ptm: mmu-type = \"%.*s\"", (int) mmu.length, (const char *) mmu.ptr);
            return 4;
        }

        if(eshd_bytes_eq_str(mmu, "riscv,sv39")) {
            log(LOG_LEVEL_DEBUG, "ptm: mmu-type = \"%.*s\"", (int) mmu.length, (const char *) mmu.ptr);
            return 3;
        }

        log(LOG_LEVEL_DEBUG, "fdt: unknown mmu-type \"%.*s\"", (int) mmu.length, (const char *) mmu.ptr);
        panic("unsupported mmu type");
    }

    log(LOG_LEVEL_WARN, "could not determine mmu level count from device tree");
    return 0;
}

static size_t detect_max_level_count_acpi() {
    rhct_t *rhct = (rhct_t *) acpi_find_table(firmware_get_rdsp(), "RHCT");
    if(rhct == nullptr) {
        log(LOG_LEVEL_WARN, "Failed to find RHCT table");
        return 0;
    }

    rhct_node_mmu_type_t mmu_type = 0xff;

    size_t base = (size_t) rhct->nodes_offset;
    for(size_t i = 0; i < rhct->node_count; i++) {
        rhct_node_t *node = (rhct_node_t *) ((uintptr_t) rhct + base);
        base += node->length;
        if(node->type == ACPI_RHCT_ENTRY_TYPE_MMU) {
            rhct_node_mmu_t *mmu = (rhct_node_mmu_t *) node;
            mmu_type = mmu->mmu_type;
            break;
        }
    }

    if(mmu_type == ACPI_RHCT_MMU_TYPE_SV57) {
        log(LOG_LEVEL_INFO, "acpi: mmu-type = \"riscv,sv57\"");
        return 5;
    }
    if(mmu_type == ACPI_RHCT_MMU_TYPE_SV48) {
        log(LOG_LEVEL_INFO, "acpi: mmu-type = \"riscv,sv48\"");
        return 4;
    }
    if(mmu_type == ACPI_RHCT_MMU_TYPE_SV39) {
        log(LOG_LEVEL_INFO, "acpi: mmu-type = \"riscv,sv39\"");
        return 3;
    }
    if(mmu_type == 0xff) {
        log(LOG_LEVEL_WARN, "acpi: mmu-type not found");
        return 0;
    }
    log(LOG_LEVEL_WARN, "acpi: unknown mmu-type %#x", mmu_type);
    return 0;
}

static size_t detect_max_level_count() {
    size_t level_count = 0;

    eshd_dtb *dtb = firmware_get_dtb();
    if(dtb != nullptr) {
        level_count = detect_max_level_count_device_tree(dtb);
        if(level_count != 0) { return level_count; }
    }

    if(firmware_get_rdsp() != nullptr) {
        level_count = detect_max_level_count_acpi();
        if(level_count != 0) { return level_count; }
    }

    panic("could not determine mmu type count");
}

ptm_address_space_t *arch_ptm_create_address_space() {
    ptm_address_space_t *as = heap_alloc(sizeof(ptm_address_space_t));
    as->level_count = detect_max_level_count();

    void *top_pagemap = pmm_alloc(PMM_AREA_STANDARD, 1);
    memset(top_pagemap, 0, PMM_GRANULARITY);
    as->top_page_table = top_pagemap;

    uint64_t mode = 0;
    switch(as->level_count) {
        case 3: mode = ARCH_CSR_SATP_MODE_SV39; break;
        case 4: mode = ARCH_CSR_SATP_MODE_SV48; break;
        case 5: mode = ARCH_CSR_SATP_MODE_SV57; break;
    }

    as->satp_value = ARCH_CSR_SATP_MAKE(mode, (uintptr_t) as->top_page_table);

    return as;
}

static void map_page(ptm_address_space_t *address_space, uint64_t paddr, uint64_t vaddr, ptm_page_size_t page_size, bool readonly, bool exec_never) {
    uint64_t leaf_flags = PTE_V | PTE_R | PTE_A;
    if(!readonly) leaf_flags |= PTE_W | PTE_D;
    if(!exec_never) leaf_flags |= PTE_X;

    int lowest_index;
    switch(page_size) {
        case PTM_PAGE_SIZE_4K: lowest_index = 1; break;
        case PTM_PAGE_SIZE_2M: lowest_index = 2; break;
        case PTM_PAGE_SIZE_1G: lowest_index = 3; break;
    }

    uint64_t *table = (uint64_t *) (address_space->top_page_table);

    for(int level = address_space->level_count; level > lowest_index; level--) {
        uint64_t index = VADDR_TO_INDEX(vaddr, level);
        uint64_t entry = table[index];

        if((table[index] & PTE_V) == 0) {
            uint64_t *new_table = pmm_alloc(PMM_AREA_STANDARD, 1);
            memset(new_table, 0, PMM_GRANULARITY);
            table[index] = (PA_TO_PPN(new_table) << PTE_PPN_SHIFT) | PTE_V;

            table = new_table;
            continue;
        } else if(entry & (PTE_R | PTE_W | PTE_X)) {
            panic("ptm: walked into existing leaf PTE at level %d (vaddr=0x%lx)", level, vaddr);
        }

        table = (uint64_t *) (PTE_TO_PA(entry));
    }

    uint64_t idx = VADDR_TO_INDEX(vaddr, lowest_index);
    table[idx] = (PA_TO_PPN(paddr) << PTE_PPN_SHIFT) | leaf_flags;
}

static bool is_canonical(ptm_address_space_t *address_space, uint64_t vaddr) {
    uint64_t upper = (uint64_t) ((int64_t) vaddr >> (PTM_VA_BITS(address_space) - 1));
    return upper == 0 || upper == UINT64_MAX;
}

void arch_ptm_map(ptm_address_space_t *address_space, uint64_t paddr, uint64_t vaddr, uint64_t length, uint8_t flags) {
    if(paddr % PTM_PAGE_GRANULARITY != 0 || vaddr % PTM_PAGE_GRANULARITY != 0 || length % PTM_PAGE_GRANULARITY != 0) panic("unaligned mapping (%#llx -> %#llx / %#llx)", paddr, vaddr, length);
    if(length > 0 && (!is_canonical(address_space, vaddr) || !is_canonical(address_space, vaddr + length - 1))) panic("non-canonical mapping (%#llx -> %#llx / %#llx)", paddr, vaddr, length);
    if((flags & PTM_FLAG_READ) == 0) log(LOG_LEVEL_WARN, "mapping with no read permission");

    uint64_t offset = 0;
    while(offset < length) {
        ptm_page_size_t page_size = PTM_PAGE_SIZE_4K;
        if(paddr % PTM_PAGE_SIZE_2M == 0 && vaddr % PTM_PAGE_SIZE_2M == 0 && length - offset >= PTM_PAGE_SIZE_2M) page_size = PTM_PAGE_SIZE_2M;
        if(paddr % PTM_PAGE_SIZE_1G == 0 && vaddr % PTM_PAGE_SIZE_1G == 0 && length - offset >= PTM_PAGE_SIZE_1G) page_size = PTM_PAGE_SIZE_1G;

        map_page(address_space, paddr, vaddr, page_size, (flags & PTM_FLAG_WRITE) == 0, (flags & PTM_FLAG_EXEC) == 0);
        paddr += page_size;
        vaddr += page_size;
        offset += page_size;
    }
}
