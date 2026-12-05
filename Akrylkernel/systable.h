#ifndef AKRYL_SYSTABLE_H
#define AKRYL_SYSTABLE_H

#include <stdint.h>

#define SYS_TABLE_ADDR 0x00000600
#define SYS_TABLE_MAGIC 0x4C424153 // "SABL"

typedef struct {
    uint32_t magic;

    // Указатели, которые заполняет HAL.LBA
    void (*hal_reboot)(void);
    void (*hal_shutdown)(void);
    int (*ata_identify)(uint8_t drive);
    int  (*ata_read_sector)(uint8_t drive, uint32_t lba, uint8_t* buffer);
    void (*idt_set_gate)(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

    // Указатели, которые заполняет FAT32.ADR
    // Файловая система (FAT32.ADR)
    void     (*fs_init)(uint32_t drive_num, uint32_t fat_start, uint32_t data_start);
    uint32_t (*fs_load_exec)(const char* path, uint32_t load_addr);
    char     (*fs_get_drive)(void);
    int      (*fs_set_drive)(char letter);
    uint32_t (*fs_get_drives_mask)(void);
    int      (*fs_list_entry)(const char* dir_path, uint32_t index, char* out_name13, uint8_t* out_attr, uint32_t* out_size);

    // Указатель, который заполняет KEYBOARD.ADR
    char (*kbd_getchar)(void);

    // Заглушки из entry.asm для IDT (заполняет ядро при старте)
    uint32_t isr_default_addr;
    uint32_t isr80_addr;
    uint32_t isr_exc_table_addr;
} AkrylSysTable;

#define SYS_TABLE ((volatile AkrylSysTable*)SYS_TABLE_ADDR)

#endif
