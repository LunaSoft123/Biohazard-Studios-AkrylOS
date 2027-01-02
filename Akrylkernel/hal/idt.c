#include "hal.h"
#include "io.h"
#include "../systable.h"

#pragma pack(push, 1)

typedef struct {
    uint16_t base_low;
    uint16_t sel;
    uint8_t  always0;
    uint8_t  flags;
    uint16_t base_high;
} IDTEntry;

typedef struct {
    uint16_t limit;
    uint32_t base;
} IDTPtr;
#pragma pack(pop)

static IDTEntry idt[256];
static IDTPtr   idtp;

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_low  = (uint16_t)(base & 0xFFFF);
    idt[num].base_high = (uint16_t)((base >> 16) & 0xFFFF);
    idt[num].sel       = sel;
    idt[num].always0   = 0;
    idt[num].flags     = flags;
}

static void pic_remap(void) {
    // Reprogram the Master PIC to vectors 32..39 (0x20..0x27)
    // and the Slave PIC to vectors 40..47 (0x28..0x2F)
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();

    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();

    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();

    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();

    // Mask all hardware IRQs so that random interrupts don't fly into empty vectors
    outb(0x21, 0xFE);
    outb(0xA1, 0xFF);

    // Clear the frozen scan code in the keyboard controller buffer
    while (inb(0x64) & 0x01) {
        inb(0x60);
    }
}

void hal_idt_init(void) {
    idtp.limit = (uint16_t)(sizeof(IDTEntry) * 256 - 1);
    idtp.base  = (uint32_t)&idt;

    uint32_t def_isr = SYS_TABLE->isr_default_addr;
    for (int i = 0; i < 256; i++) {
        idt_set_gate((uint8_t)i, def_isr, 0x08, 0x8E);
    }

    // Bind 32 processor exception vectors (0..31)
    uint32_t* exc_table = (uint32_t*)SYS_TABLE->isr_exc_table_addr;
    if (exc_table) {
        for (int i = 0; i < 32; i++) {
            idt_set_gate((uint8_t)i, exc_table[i], 0x08, 0x8E);
        }
    }

    // System call int 0x80
    idt_set_gate(0x80, SYS_TABLE->isr80_addr, 0x08, 0x8E);

    // PIT timer (IRQ0 -> vector 32) for task scheduler
    if (SYS_TABLE->irq0_addr) {
        idt_set_gate(32, SYS_TABLE->irq0_addr, 0x08, 0x8E);
    }

    // PIT timer (IRQ0 -> vector 32) for task scheduler
    pic_remap();

    __asm__ __volatile__("lidt %0" : : "m"(idtp));
}
