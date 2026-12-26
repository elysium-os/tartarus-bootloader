#include "arch/riscv64/cpu.h"

#include <stddef.h>
#include <stdint.h>

size_t g_riscv64_cpu_max_level_count = 5;

uint64_t g_riscv64_cpu_bsp_hart_id;

void arch_cpu_init() {}

[[noreturn]] void arch_cpu_halt() {
    for(;;) asm volatile("wfi");
    __builtin_unreachable();
}
