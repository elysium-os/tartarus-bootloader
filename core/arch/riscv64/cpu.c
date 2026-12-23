#include "arch/riscv64/cpu.h"

size_t g_riscv64_cpu_max_level_count = 5;

[[noreturn]] void arch_cpu_halt() {
    for(;;) asm volatile("wfi");
    __builtin_unreachable();
}

void arch_cpu_init() {}
