#include "hal.h"
#include "io.h"

void hal_reboot(void) {
    __asm__ __volatile__("cli");

    outb(0x92, inb(0x92) | 0x01);

    uint32_t timeout = 100000;
    while ((inb(0x64) & 0x02) && timeout--) {
        __asm__ __volatile__("pause");
    }
    outb(0x64, 0xFE);

    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) null_idt = { 0, 0 };
    __asm__ __volatile__("lidt %0; int $3" : : "m"(null_idt));

    while (1) __asm__ __volatile__("hlt");
}

void hal_shutdown(void) {
    // 1. Standard ACPI ports / emulators (QEMU / Bochs / VirtualBox / VMware)
    outw(0x604,  0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    outw(0x1004, 0x3400);
    outw(0x0404, 0x3400);
    outw(0x1804, 0x3400);

    // 2. Stop the processor if the power is not turned off by hardware
    __asm__ __volatile__("cli");
    while (1) __asm__ __volatile__("hlt");
}
