#pragma once

#include <esh_dtb.h>
#include <stddef.h>
#include <stdint.h>

extern eshd_dtb *g_dtb;

/// Validate and initialize dtb.
/// @details On success, writes `g_dtb`.
/// @returns false on validation failure
bool dtb_init(void *dtb_pointer);

/// Call `fn` for every (base, length) pair in the "reg" property of `node`, decoded using the cell counts of `parent`.
void dtb_for_each_reg(eshd_dtb *dtb, eshd_node parent, eshd_node node, void (*fn)(uintptr_t base, size_t length));

void dtb_init_devices();
void dtb_map_device_tree();
