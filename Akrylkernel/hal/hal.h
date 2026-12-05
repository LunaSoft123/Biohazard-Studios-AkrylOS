#ifndef HAL_H
#define HAL_H

#include <stdint.h>

// Управление процессором
static inline void hal_cli(void) { __asm__ __volatile__("cli"); }
static inline void hal_sti(void) { __asm__ __volatile__("sti"); }
static inline void hal_hlt(void) { __asm__ __volatile__("hlt"); }

// Инициализация всего слоя HAL
void hal_init(void);

// Прерывания и PIC
void hal_idt_init(void);
void hal_pic_remap(void);
void hal_idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

// Питание
void hal_reboot(void);
void hal_shutdown(void);

// Дисковый контроллер ATA (drive: 0 = Primary Master, 1 = Primary Slave)
int  hal_ata_identify(uint8_t drive);
int  hal_ata_read_sector(uint8_t drive, uint32_t lba, uint8_t* buffer);

#endif
