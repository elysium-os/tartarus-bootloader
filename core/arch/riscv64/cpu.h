#pragma once

#include <stddef.h>
#include <stdint.h>

extern size_t g_riscv64_cpu_max_level_count;

#define RISCV_CPU_READ_TIME()                    \
    ({                                           \
        uint64_t value;                          \
        asm volatile("rdtime %0" : "=r"(value)); \
        value;                                   \
    })

static inline void riscv64_cpu_relax() {
    asm volatile("pause" : : : "memory");
}
