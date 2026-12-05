#include "hal.h"
#include "io.h"

void hal_reboot(void) {
    hal_cli();
    uint8_t good = 0x02;
    while (good & 0x02) {
        good = inb(0x64);
    }
    outb(0x64, 0xFE);
    while (1) hal_hlt();
}

void hal_shutdown(void) {
    outw(0x604, 0x2000);  // QEMU
    outw(0xB004, 0x2000); // Bochs / старый QEMU
    outw(0x4004, 0x3400); // VirtualBox
}
