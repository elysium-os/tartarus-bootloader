#include "arch/time.h"

#include "common/assert.h"

#include "arch/riscv64/cpu.h"
#include "arch/riscv64/time.h"

time_t arch_time() {
    ASSERT(g_riscv64_time_frequency != 0);
    return RISCV64_CPU_READ_TIME() / g_riscv64_time_frequency;
}
