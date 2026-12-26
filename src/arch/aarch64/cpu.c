#include "arch/cpu.h"

#include "common/log.h"
#include "common/panic.h"

#include "arch/aarch64/cpu.h"

#include <stdint.h>

uint64_t g_aarch64_cpu_bsp_mpidr;

void arch_cpu_init() {
    uint64_t aa64mmfr0 = AARCH64_CPU_READ_SYSTEM_REG(id_aa64mmfr0_el1);
    if(((aa64mmfr0 >> 28) & 0xF) == 0xF) panic("missing support for 4k page granularity");

    g_aarch64_cpu_bsp_mpidr = AARCH64_CPU_READ_SYSTEM_REG(mpidr_el1) & ~((uint64_t) 1 << 31);
}

[[noreturn]] void arch_cpu_halt() {
    for(;;) asm volatile("wfi");
    __builtin_unreachable();
}
