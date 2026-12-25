#include "arch/time.h"

#include "common/log.h"
#include "common/panic.h"
#include "dev/dtb.h"

#include <esh_dtb.h>
#include <stdint.h>

static uint64_t get_timebase_freq() {
    static uint64_t freq = 0;

    if(freq != 0) return freq;

    if(g_dtb == nullptr) {
        log(LOG_LEVEL_WARN, "dtb missing");
        return 0;
    }

    eshd_node cpus;
    if(!eshd_find_child(g_dtb, eshd_root(g_dtb), "cpus", &cpus)) {
        log(LOG_LEVEL_WARN, "/cpus dtb node not found");
        return 0;
    }

    eshd_prop prop;
    if(!eshd_find_prop(g_dtb, cpus, "timebase-frequency", &prop)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property not found in /cpus dtb node");
        return 0;
    }

    uint32_t value;
    if(!eshd_bytes_extract_u32(eshd_prop_value(g_dtb, prop), 0, &value)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property is empty");
        return 0;
    }

    if(value == 0) panic("failed to detect timebase-frequency");
    freq = value;

    log(LOG_LEVEL_INFO, "timebase-frequency = %u Hz", value);

    return freq;
}

static inline uint64_t get_rdtime(void) {
    uint64_t val;
    __asm__ volatile("rdtime %0" : "=r"(val));
    return val;
}

time_t arch_time() {
    return get_rdtime() / get_timebase_freq();
}

void arch_time_stall(uint32_t microseconds) {
    uint64_t ticks = (microseconds * get_timebase_freq() + 999999) / 1000000;
    uint64_t start = get_rdtime();
    while(get_rdtime() - start < ticks);
}
