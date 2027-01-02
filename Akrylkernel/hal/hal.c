#include "hal.h"
#include "pit.h"
#include "../systable.h"

extern void gdt_init(void);

int hal_init(void) {
    gdt_init();     // Switch to the kernel's pure GDT
    hal_idt_init(); // Set up the interrupt table
    pit_init(100);  // Accelerate the PIT timer to 100 Hz (every 10 ms)

    SYS_TABLE->hal_reboot   = hal_reboot;
    SYS_TABLE->hal_shutdown = hal_shutdown;

    return 1;
}
