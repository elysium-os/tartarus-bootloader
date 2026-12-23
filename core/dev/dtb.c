#include "dev/dtb.h"

#include "arch/ptm.h"
#include "common/log.h"
#include "dev/firmware.h"
#include "dev/virtio/virtio_mmio.h"
#include "memory/pmm.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static eshd_dtb g_dtb;

eshd_dtb *dtb_init(void *dtb_pointer) {
    eshd_result result = eshd_init(dtb_pointer, 0, &g_dtb);
    if(result != ESHD_RESULT_OK) {
        log(LOG_LEVEL_WARN, "dtb: rejected device tree blob at %#" LOGFMT_XPTR " (result %u)", (uintptr_t) dtb_pointer, result);
        return nullptr;
    }

    return &g_dtb;
}

static uint64_t read_cells(eshd_bytes bytes, size_t index, uint32_t count) {
    uint64_t value = 0;
    for(uint32_t i = 0; i < count; i++) {
        uint32_t cell = 0;
        eshd_bytes_extract_u32(bytes, index + i, &cell);
        value = (value << 32) | cell;
    }
    return value;
}

void dtb_for_each_reg(eshd_dtb *dtb, eshd_node parent, eshd_node node, void (*fn)(uintptr_t base, size_t length)) {
    eshd_prop prop;

    uint32_t addr_cells = 2;
    uint32_t size_cells = 1;
    if(eshd_find_prop(dtb, parent, "#address-cells", &prop)) eshd_bytes_extract_u32(eshd_prop_value(dtb, prop), 0, &addr_cells);
    if(eshd_find_prop(dtb, parent, "#size-cells", &prop)) eshd_bytes_extract_u32(eshd_prop_value(dtb, prop), 0, &size_cells);

    if(!eshd_find_prop(dtb, node, "reg", &prop)) return;

    if(addr_cells == 0 || addr_cells > 2 || size_cells > 2) {
        log(LOG_LEVEL_WARN, "dtb: unsupported reg layout (#address-cells = %u, #size-cells = %u)", addr_cells, size_cells);
        return;
    }

    eshd_bytes reg = eshd_prop_value(dtb, prop);

    size_t entry_cells = addr_cells + size_cells;
    if(reg.length % (entry_cells * 4) != 0) {
        log(LOG_LEVEL_WARN, "dtb: reg property length %zu is not a multiple of %zu cells", reg.length, entry_cells);
        return;
    }

    for(size_t index = 0; index < reg.length / 4; index += entry_cells) {
        uint64_t base = read_cells(reg, index, addr_cells);
        uint64_t length = read_cells(reg, index + addr_cells, size_cells);
        fn((uintptr_t) base, (size_t) length);
    }
}

typedef struct {
    const char *compatible;
    void (*register_device)(uintptr_t base, size_t len);
} dtb_driver_t;

static const dtb_driver_t g_dtb_drivers[] = {
    {"virtio,mmio", virtio_mmio_register},
};

void dtb_init_devices() {
    eshd_dtb *dtb = firmware_get_dtb();
    if(dtb == nullptr) {
        log(LOG_LEVEL_WARN, "dtb: no device tree, skipping device discovery");
        return;
    }

    for(size_t i = 0; i < sizeof(g_dtb_drivers) / sizeof(g_dtb_drivers[0]); i++) {
        const dtb_driver_t *driver = &g_dtb_drivers[i];

        eshd_node current = eshd_root(dtb);
        while(eshd_find_next_compatible(dtb, current, driver->compatible, &current)) {
            eshd_node parent;
            if(!eshd_parent(dtb, current, &parent)) {
                log(LOG_LEVEL_WARN, "Failed to find parent of compatible dtb node");
                continue;
            }

            dtb_for_each_reg(dtb, parent, current, driver->register_device);
        }
    }
}

// TODO: duplicate from acpi
static bool check_padding(uint64_t base, uint64_t length) {
    uint64_t top = base + length;

    for(size_t i = 0; i < g_pmm_map_size; i++) {
        pmm_map_entry_t *entry = &g_pmm_map[i];
        if(entry->base >= top || entry->base + entry->length <= base) { continue; }
        if(entry->type != PMM_MAP_TYPE_FREE && entry->type != PMM_MAP_TYPE_RESERVED) { return false; }
    }

    return true;
}

// TODO: duplicate from acpi
static void map_table(uintptr_t addr, size_t length) {
    uint64_t aligned_base = MATH_FLOOR(addr, PTM_PAGE_GRANULARITY);
    uint64_t aligned_top = MATH_CEIL(addr + length, PTM_PAGE_GRANULARITY);

    if(!check_padding(aligned_base, addr - aligned_base)) { aligned_base = addr; }
    if(!check_padding(addr + length, aligned_top - (addr + length))) { aligned_base = addr; }

    pmm_map_type_t map_type = -1;
    for(size_t i = 0; i < g_pmm_map_size; i++) {
        pmm_map_entry_t *entry = &g_pmm_map[i];
        if(addr >= entry->base && addr < entry->base + entry->length) {
            map_type = entry->type;
            break;
        }
    }

    if(map_type == PMM_MAP_TYPE_RESERVED || map_type == PMM_MAP_TYPE_FREE) { pmm_map_set(aligned_base, aligned_top - aligned_base, PMM_MAP_TYPE_DEVICE_TREE, true); }
}

void dtb_map_device_tree() {
    eshd_dtb *dtb = firmware_get_dtb();
    if(dtb == nullptr) return;

    map_table(dtb->base, dtb->length);
}
