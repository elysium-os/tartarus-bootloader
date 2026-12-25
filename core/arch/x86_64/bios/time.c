#include "arch/time.h"

#include "arch/x86_64/bios/int.h"
#include "arch/x86_64/io.h"

#define EFLAGS_CF (1 << 0)

#define PIT_FREQUENCY 1193182
#define PIT_PORT_CHANNEL2 0x42
#define PIT_PORT_COMMAND 0x43
#define PIT_COMMAND_CHANNEL2_ONESHOT 0xB0
#define PIT_MAX_CHUNK_US 50000

#define PORT_SYSTEM_CONTROL 0x61
#define SYSTEM_CONTROL_GATE2 (1 << 0)
#define SYSTEM_CONTROL_SPEAKER (1 << 1)
#define SYSTEM_CONTROL_OUT2 (1 << 5)

static uint8_t convert_bcd(uint8_t bcd) {
    return (bcd & 0x0F) + ((bcd & 0xF0) >> 4) * 10;
}

time_t arch_time() {
    int_regs_t regs;

restart:
    regs = (int_regs_t) {.eax = (0x4 << 8)};
    int_exec(0x1A, &regs);
    if(regs.eflags & EFLAGS_CF) return 0;
    uint16_t year = convert_bcd((uint8_t) regs.ecx) + convert_bcd((uint8_t) (regs.ecx >> 8)) * 100;
    uint8_t month = convert_bcd((uint8_t) (regs.edx >> 8));
    uint8_t day = convert_bcd((uint8_t) regs.edx);

    regs = (int_regs_t) {.eax = (0x2 << 8)};
    int_exec(0x1A, &regs);
    if(regs.eflags & EFLAGS_CF) return 0;
    uint8_t hour = convert_bcd((uint8_t) (regs.ecx >> 8));
    uint8_t minute = convert_bcd((uint8_t) regs.ecx);
    uint8_t second = convert_bcd((uint8_t) (regs.edx >> 8));

    regs = (int_regs_t) {.eax = (0x4 << 8)};
    int_exec(0x1A, &regs);
    if(regs.eflags & EFLAGS_CF) return 0;
    if(convert_bcd((uint8_t) regs.edx) != day) goto restart;

    return time_datetime_to_unix_time(year, month, day, hour, minute, second);
}

void arch_time_stall(uint32_t microseconds) {
    uint8_t control = arch_io_port_read_u8(PORT_SYSTEM_CONTROL);
    arch_io_port_write_u8(PORT_SYSTEM_CONTROL, (control & ~SYSTEM_CONTROL_SPEAKER) | SYSTEM_CONTROL_GATE2);

    while(microseconds > 0) {
        uint32_t chunk = microseconds < PIT_MAX_CHUNK_US ? microseconds : PIT_MAX_CHUNK_US;
        microseconds -= chunk;

        uint32_t count = (uint32_t) (((uint64_t) chunk * PIT_FREQUENCY + 999999) / 1000000);
        arch_io_port_write_u8(PIT_PORT_COMMAND, PIT_COMMAND_CHANNEL2_ONESHOT);
        arch_io_port_write_u8(PIT_PORT_CHANNEL2, (uint8_t) count);
        arch_io_port_write_u8(PIT_PORT_CHANNEL2, (uint8_t) (count >> 8));
        while(!(arch_io_port_read_u8(PORT_SYSTEM_CONTROL) & SYSTEM_CONTROL_OUT2));
    }

    arch_io_port_write_u8(PORT_SYSTEM_CONTROL, control);
}
