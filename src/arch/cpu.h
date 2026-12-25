#pragma once

#include <stdint.h>

#ifdef __ARCH_X86_64
extern uint32_t g_bsp_lapic_id;
#elif __ARCH_AARCH64
extern uint64_t g_bsp_mpidr;
#elif __ARCH_RISCV64
extern uint64_t g_bsp_hart_id;
#endif

void arch_cpu_init();

[[noreturn]] void arch_cpu_halt();
