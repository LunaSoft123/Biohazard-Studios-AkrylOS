#include "pit.h"
#include "io.h"

#define PIT_BASE_FREQ 1193182U
#define PIT_CH0_PORT  0x40
#define PIT_CMD_PORT  0x43

void pit_init(uint32_t hz) {
    if (hz == 0) hz = 100;
    uint32_t divisor = PIT_BASE_FREQ / hz;
    if (divisor < 1) divisor = 1;
    if (divisor > 65535) divisor = 65535;

    // Channel 0, low/high byte access, mode 3 (square wave), binary counting
    outb(PIT_CMD_PORT, 0x36);
    io_wait();
    outb(PIT_CH0_PORT, (uint8_t)(divisor & 0xFF));
    io_wait();
    outb(PIT_CH0_PORT, (uint8_t)((divisor >> 8) & 0xFF));
    io_wait();
}
