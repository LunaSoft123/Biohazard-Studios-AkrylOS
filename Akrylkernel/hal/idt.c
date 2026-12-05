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
static IDTPtr   idtr;

void hal_idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_low  = (base & 0xFFFF);
    idt[num].base_high = (base >> 16) & 0xFFFF;
    idt[num].sel       = sel;
    idt[num].always0   = 0;
    idt[num].flags     = flags;
}

void hal_pic_remap(void) {
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();

    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();

    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();

    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();

    outb(0x21, 0xFB);
    outb(0xA1, 0xFF);
}

void hal_idt_init(void) {
    uint32_t* exc_table = (uint32_t*)SYS_TABLE->isr_exc_table_addr;

    for (int i = 0; i < 32; i++) {
        uint32_t handler = (exc_table && exc_table[i]) ? exc_table[i] : SYS_TABLE->isr_default_addr;
        hal_idt_set_gate((uint8_t)i, handler, 0x08, 0x8E);
    }

    for (int i = 32; i < 256; i++) {
        hal_idt_set_gate((uint8_t)i, SYS_TABLE->isr_default_addr, 0x08, 0x8E);
    }

    hal_idt_set_gate(0x80, SYS_TABLE->isr80_addr, 0x08, 0x8E);

    volatile IDTPtr idtr_val;
    idtr_val.limit = sizeof(idt) - 1;
    idtr_val.base  = (uint32_t)&idt;
    __asm__ __volatile__("lidt %0" : : "m"(idtr_val) : "memory");
}


