#ifndef HAL_H
#define HAL_H

#include <stdint.h>

void hal_gdt_init(void); // Or gdt_init(void) — as it's called in your gdt.c
void hal_idt_init(void);
void hal_reboot(void);
void hal_shutdown(void);
int  hal_init(void);

#endif
