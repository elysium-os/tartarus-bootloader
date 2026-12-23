#pragma once

#include <esh_dtb.h>
#include <stddef.h>
#include <stdint.h>

/// Validate a device tree blob. Returns nullptr if the blob is rejected.
eshd_dtb *dtb_init(void *dtb_pointer);

/// Call `fn` for every (base, length) pair in the "reg" property of `node`, decoded using the cell counts of `parent`.
void dtb_for_each_reg(eshd_dtb *dtb, eshd_node parent, eshd_node node, void (*fn)(uintptr_t base, size_t length));

void dtb_init_devices();
void dtb_map_device_tree();
