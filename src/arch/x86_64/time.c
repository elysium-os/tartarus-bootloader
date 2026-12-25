#include "arch/time.h"

#include "arch/x86_64/cpu.h"
#include "arch/x86_64/tsc.h"

#include <stdint.h>

void arch_time_initialize() {
    x86_64_tsc_calibrate();
}

void arch_time_stall(uint32_t microseconds) {
    uint64_t ticks = time_microseconds_to_ticks(microseconds, g_x86_64_tsc_frequency);
    uint64_t start = x86_64_tsc_read();
    while(x86_64_tsc_read() - start < ticks) x86_64_cpu_relax();
}
