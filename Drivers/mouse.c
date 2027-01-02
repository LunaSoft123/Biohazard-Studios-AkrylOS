#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "mouse.h"

#define PS2_DATA_PORT   0x60
#define PS2_STATUS_PORT 0x64

static int mouse_x = 320;
static int mouse_y = 240;
static uint8_t mouse_buttons = 0;

static uint8_t packet[3];
static int packet_idx = 0;

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static void ps2_wait_write(void) {
    int timeout = 100000;
    while (timeout--) {
        if ((inb(PS2_STATUS_PORT) & 0x02) == 0) return;
    }
}

static void ps2_wait_read(void) {
    int timeout = 100000;
    while (timeout--) {
        if ((inb(PS2_STATUS_PORT) & 0x01) != 0) return;
    }
}

static void mouse_write(uint8_t val) {
    ps2_wait_write();
    outb(PS2_STATUS_PORT, 0xD4); // The next byte is for the second PS/2 port (mouse)
    ps2_wait_write();
    outb(PS2_DATA_PORT, val);
}

static uint8_t mouse_read(void) {
    ps2_wait_read();
    return inb(PS2_DATA_PORT);
}

int mouse_poll(int* x, int* y, uint8_t* buttons) {
    int updated = 0;

    while (1) {
        uint8_t status = inb(PS2_STATUS_PORT);
        // No data in buffer (bit 0 == 0)
        if ((status & 0x01) == 0) break;

        // Data is not from the mouse (bit 5 == 0 - this is the keyboard), we exit without taking someone else's byte
        if ((status & 0x20) == 0) break;

        uint8_t data = inb(PS2_DATA_PORT);

        // The first byte of a PS/2 mouse packet always has bit 3 (0x08) set
        if (packet_idx == 0 && (data & 0x08) == 0) {
            continue;
        }

        packet[packet_idx++] = data;

        if (packet_idx == 3) {
            packet_idx = 0;

            uint8_t flags = packet[0];
            // Discard packets with axis overflow
            if ((flags & 0x40) || (flags & 0x80)) continue;

            int dx = (int)packet[1] - ((flags & 0x10) ? 256 : 0);
            int dy = (int)packet[2] - ((flags & 0x20) ? 256 : 0);

            mouse_x += dx;
            mouse_y -= dy; // In PS/2 the Y axis is up, on the screen it is down

            int max_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
            int max_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;

            if (mouse_x < 0) mouse_x = 0;
            if (mouse_x >= max_w) mouse_x = max_w - 1;
            if (mouse_y < 0) mouse_y = 0;
            if (mouse_y >= max_h) mouse_y = max_h - 1;

            mouse_buttons = flags & 0x07; // Bit 0 = LMB, Bit 1 = RMB, Bit 2 = MMB
            updated = 1;
        }
    }

    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
    if (buttons) *buttons = mouse_buttons;
    return updated;
}

int driver_main(void) {
    // 1. Enable the second PS/2 port (AUX / mouse)
    ps2_wait_write();
    outb(PS2_STATUS_PORT, 0xA8);

    // 2. Read the 8042 configuration control byte, enable AUX and disable IRQ12 (work by polling)
    ps2_wait_write();
    outb(PS2_STATUS_PORT, 0x20);
    uint8_t compaq = mouse_read();
    compaq &= ~0x20;  // Unblock the mouse port
    compaq &= ~0x02;  // Leave IRQ12 disabled to run without interrupts
    ps2_wait_write();
    outb(PS2_STATUS_PORT, 0x60);
    ps2_wait_write();
    outb(PS2_DATA_PORT, compaq);

    // 3. Default mouse settings and start packet transmission (0xF4)
    mouse_write(0xF6);
    (void)mouse_read(); // ACK (0xFA)

    mouse_write(0xF4);
    (void)mouse_read(); // ACK (0xFA)

    if (SYS_TABLE) {
        if (SYS_TABLE->disp_w > 0) mouse_x = (int)SYS_TABLE->disp_w / 2;
        if (SYS_TABLE->disp_h > 0) mouse_y = (int)SYS_TABLE->disp_h / 2;
        SYS_TABLE->mouse_poll = mouse_poll;
    }

    return 1;
}
