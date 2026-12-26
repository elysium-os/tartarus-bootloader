#pragma once

#include <stdint.h>

extern uint32_t g_x86_64_cpu_bsp_lapic_id;

extern bool g_x86_64_cpu_nx_support;
extern bool g_x86_64_cpu_lapic_support;
extern bool g_x86_64_cpu_pdpe1gb_support;
extern bool g_x86_64_cpu_la57_support;

static inline void x86_64_cpu_relax() {
    asm volatile("pause" : : : "memory");
}
