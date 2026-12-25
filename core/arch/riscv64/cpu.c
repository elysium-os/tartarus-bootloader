#include "arch/riscv64/cpu.h"

#include <stdint.h>

size_t g_riscv64_cpu_max_level_count = 5;

uint64_t g_bsp_hart_id;

[[noreturn]] void arch_cpu_halt() {
    for(;;) asm volatile("wfi");
    __builtin_unreachable();
}

void arch_cpu_init() {}
