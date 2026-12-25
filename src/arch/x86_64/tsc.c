#include "tsc.h"

#include "common/log.h"
#include "common/panic.h"

#if defined(__PLATFORM_X86_64_BIOS)
#include "arch/x86_64/pit.h"
#elif defined(__UEFI)
#include "arch/uefi/uefi.h"
#endif

#define CALIBRATION_US 10000

uint64_t g_x86_64_tsc_frequency = 0;

static inline uint64_t read() {
    uint32_t high, low;
    asm volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t) high << 32) | low;
}

uint64_t x86_64_tsc_read() {
    return read();
}

void x86_64_tsc_calibrate() {
    uint64_t start = read();
#if defined(__PLATFORM_X86_64_BIOS)
    x86_64_pit_stall(CALIBRATION_US);
#elif defined(__UEFI)
    g_uefi_system_table->BootServices->Stall(CALIBRATION_US);
#endif
    uint64_t elapsed = read() - start;
    if(elapsed == 0) panic("TSC calibration failed");

    g_x86_64_tsc_frequency = elapsed * (1000000 / CALIBRATION_US);
    log(LOG_LEVEL_INFO, "TSC frequency: %" LOGFMT_U64 " Hz", g_x86_64_tsc_frequency);
}
