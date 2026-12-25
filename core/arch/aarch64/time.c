#include "arch/time.h"

#include "common/log.h"
#include "common/panic.h"

#include "arch/aarch64/cpu.h"

#include <stdint.h>

void arch_time_initialize() {
    uint64_t counter_frequency = AARCH64_CPU_COUNTER_FREQUENCY();
    if(counter_frequency == 0) panic("generic timer frequency (cntfrq_el0) is not set");
    log(LOG_LEVEL_INFO, "Generic timer frequency: %" LOGFMT_U64 " Hz", counter_frequency);
}

void arch_time_stall(uint32_t microseconds) {
    uint64_t ticks = time_microseconds_to_ticks(microseconds, AARCH64_CPU_COUNTER_FREQUENCY());
    uint64_t start = AARCH64_CPU_COUNTER_READ();
    while(AARCH64_CPU_COUNTER_READ() - start < ticks) aarch64_cpu_relax();
}
