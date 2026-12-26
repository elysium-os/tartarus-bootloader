#include "arch/cpu.h"
#include "common/assert.h"
#include "common/log.h"
#include "common/panic.h"
#include "core.h"
#include "dev/dtb.h"
#include "lib/math.h"
#include "memory/pmm.h"

#include "arch/riscv64/cpu.h"
#include "arch/riscv64/sbi.h"

#include <esh_dtb.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern nullptr_t ld_tartarus_start[];
extern nullptr_t ld_tartarus_end[];

static log_sink_t g_sbi_putchar_sink = {
    .level = LOG_LEVEL_DEBUG,
    .char_out = riscv64_sbi_legacy_putc,
};

static void tree_free_region(uintptr_t base, size_t len) {
    pmm_map_add(base, len, PMM_MAP_TYPE_FREE);
}

static void tree_reserve_region(uintptr_t base, size_t len) {
    pmm_map_set(base, len, PMM_MAP_TYPE_RESERVED, true);
}

[[noreturn]] void riscv64_opensbi_entry(uint64_t hart_id, uint64_t dtb_pointer) {
    riscv64_sbi_legacy_putc('\n');
    log_sink_add(&g_sbi_putchar_sink);

    log(LOG_LEVEL_DEBUG, "tartarus riscv <3");
    log(LOG_LEVEL_DEBUG, "hart = %lu, dtb = 0x%lx", hart_id, dtb_pointer);

    arch_cpu_init();

    if(dtb_pointer == 0) panic("Received null dtb pointer from opensbi");
    if(!dtb_init((void *) dtb_pointer)) panic("Failed to validate device tree");

    g_riscv64_cpu_bsp_hart_id = hart_id;

    eshd_node root = eshd_root(g_dtb);

    eshd_node node;
    if(eshd_find_child(g_dtb, root, "reserved-memory", &node)) {
        eshd_node child;
        for(bool found = eshd_first_child(g_dtb, node, &child); found; found = eshd_next_sibling(g_dtb, child, &child)) dtb_for_each_reg(g_dtb, node, child, tree_reserve_region);
    }

    for(bool found = eshd_first_child(g_dtb, root, &node); found; found = eshd_next_sibling(g_dtb, node, &node)) {
        eshd_prop device_type_prop;
        if(!eshd_find_prop(g_dtb, node, "device_type", &device_type_prop)) continue;

        eshd_bytes device_type = eshd_prop_value(g_dtb, device_type_prop);
        if(!eshd_bytes_eq_str(device_type, "memory")) continue;

        dtb_for_each_reg(g_dtb, root, node, tree_free_region);
    }

    // Claim tartarus and stack
    pmm_map_set((uintptr_t) ld_tartarus_start, (uintptr_t) ld_tartarus_end - (uintptr_t) ld_tartarus_start, PMM_MAP_TYPE_ALLOCATED, true);
    pmm_map_set((uintptr_t) dtb_pointer, MATH_CEIL(g_dtb->length, PMM_GRANULARITY), PMM_MAP_TYPE_DEVICE_TREE, true);

    core();
    ASSERT_UNREACHABLE();
}
