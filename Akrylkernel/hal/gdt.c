#include <stdint.h>
#include "hal.h"

#pragma pack(push, 1)
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_middle;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} GdtEntry;

typedef struct {
    uint16_t limit;
    uint32_t base;
} GdtPtr;
#pragma pack(pop)

// 5 descriptors: Null, Kernel Code, Kernel Data, User Code, User Data
static GdtEntry gdt_entries[5];
static GdtPtr   gdt_ptr;

static void gdt_set_gate(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt_entries[num].base_low    = (base & 0xFFFF);
    gdt_entries[num].base_middle = (base >> 16) & 0xFF;
    gdt_entries[num].base_high   = (base >> 24) & 0xFF;

    gdt_entries[num].limit_low   = (limit & 0xFFFF);
    gdt_entries[num].granularity = (limit >> 16) & 0x0F;
    gdt_entries[num].granularity |= gran & 0xF0;
    gdt_entries[num].access      = access;
}

void gdt_init(void) {
    gdt_ptr.limit = (sizeof(GdtEntry) * 5) - 1;
    gdt_ptr.base  = (uint32_t)&gdt_entries;

    gdt_set_gate(0, 0, 0, 0x00, 0x00);          // 0x00: Null descriptor
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF); // 0x08: Kernel code (Ring 0, 4 GB)
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF); // 0x10: Kernel data (Ring 0, 4 GB)
    gdt_set_gate(3, 0, 0xFFFFFFFF, 0xFA, 0xCF); // 0x18: User code (Ring 3, 4 GB)
    gdt_set_gate(4, 0, 0xFFFFFFFF, 0xF2, 0xCF); // 0x20: User Data (Ring 3, 4 GB)

    // Load GDTR and update the processor segment registers
    __asm__ __volatile__(
        "lgdt (%0)\n\t"
        "mov $0x10, %%ax\n\t"
        "mov %%ax, %%ds\n\t"
        "mov %%ax, %%es\n\t"
        "mov %%ax, %%fs\n\t"
        "mov %%ax, %%gs\n\t"
        "mov %%ax, %%ss\n\t"
        "ljmp $0x08, $.flush_cs\n\t"
        ".flush_cs:\n\t"
        : : "r"(&gdt_ptr) : "eax", "memory"
    );
}

// Leave the wrapper if hal_gdt_init is declared in hal.h
void hal_gdt_init(void) {
    gdt_init();
}
