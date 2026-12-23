#include "arch/time.h"

#include "common/log.h"
#include "common/panic.h"
#include "dev/firmware.h"

#include <esh_dtb.h>
#include <stddef.h>
#include <stdint.h>

static uint64_t get_timebase_freq() {
    eshd_dtb *dtb = firmware_get_dtb();
    if(dtb == nullptr) {
        log(LOG_LEVEL_WARN, "dtb missing");
        return 0;
    }

    eshd_node cpus;
    if(!eshd_find_child(dtb, eshd_root(dtb), "cpus", &cpus)) {
        log(LOG_LEVEL_WARN, "/cpus dtb node not found");
        return 0;
    }

    eshd_prop prop;
    if(!eshd_find_prop(dtb, cpus, "timebase-frequency", &prop)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property not found in /cpus dtb node");
        return 0;
    }

    uint32_t value;
    if(!eshd_bytes_extract_u32(eshd_prop_value(dtb, prop), 0, &value)) {
        log(LOG_LEVEL_WARN, "timebase-frequency property is empty");
        return 0;
    }

    log(LOG_LEVEL_INFO, "timebase-frequency = %u Hz", value);

    return value;
}

static inline uint64_t get_rdtime(void) {
    uint64_t val;
    __asm__ volatile("rdtime %0" : "=r"(val));
    return val;
}

time_t arch_time() {
    static bool cached = false;
    static uint64_t freq;

    if(!cached) {
        freq = get_timebase_freq();
        if(freq == 0) panic("failed to detect timebase-frequency");
        cached = true;
    }

    return get_rdtime() / freq;
}
