#include "pit.h"

#include "arch/x86_64/portio.h"

#define PIT_FREQUENCY 1193182
#define PIT_PORT_CHANNEL2 0x42
#define PIT_PORT_COMMAND 0x43
#define PIT_COMMAND_CHANNEL2_ONESHOT 0xB0
#define PIT_MAX_CHUNK_US 50000

#define PORT_SYSTEM_CONTROL 0x61
#define SYSTEM_CONTROL_GATE2 (1 << 0)
#define SYSTEM_CONTROL_SPEAKER (1 << 1)
#define SYSTEM_CONTROL_OUT2 (1 << 5)

void x86_64_pit_stall(uint32_t microseconds) {
    uint8_t control = x86_64_portio_read_u8(PORT_SYSTEM_CONTROL);
    x86_64_portio_write_u8(PORT_SYSTEM_CONTROL, (control & ~SYSTEM_CONTROL_SPEAKER) | SYSTEM_CONTROL_GATE2);

    while(microseconds > 0) {
        uint32_t chunk = microseconds < PIT_MAX_CHUNK_US ? microseconds : PIT_MAX_CHUNK_US;
        microseconds -= chunk;

        uint32_t count = (uint32_t) (((uint64_t) chunk * PIT_FREQUENCY + 999999) / 1000000);
        x86_64_portio_write_u8(PIT_PORT_COMMAND, PIT_COMMAND_CHANNEL2_ONESHOT);
        x86_64_portio_write_u8(PIT_PORT_CHANNEL2, (uint8_t) count);
        x86_64_portio_write_u8(PIT_PORT_CHANNEL2, (uint8_t) (count >> 8));
        while(!(x86_64_portio_read_u8(PORT_SYSTEM_CONTROL) & SYSTEM_CONTROL_OUT2));
    }

    x86_64_portio_write_u8(PORT_SYSTEM_CONTROL, control);
}
