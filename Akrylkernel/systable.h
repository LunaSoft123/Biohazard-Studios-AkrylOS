#ifndef SYSTABLE_H
#define SYSTABLE_H

#include <stdint.h>
#include <stddef.h>

#define SYS_TABLE_ADDR  0x00000600
#define SYS_TABLE_MAGIC 0x54535953 // "SYST"

typedef struct {
    uint32_t magic;
    uint32_t isr_default_addr;
    uint32_t isr80_addr;
    uint32_t isr_exc_table_addr;
    uint32_t active_drives_mask;

    // HAL (HAL.LBA)
    int  (*ata_identify)(uint8_t drive);
    int  (*ata_read_sector)(uint8_t drive, uint32_t lba, uint8_t* buffer);
    int  (*ata_write_sector)(uint8_t drive, uint32_t lba, const uint8_t* buffer);
    void (*hal_reboot)(void);
    void (*hal_shutdown)(void);

    // scheld
    int  (*sched_create_task)(uint32_t entry_point, uint32_t cr3);
    void (*sched_exit_current)(void);

    // Keyboard (KEYBOARD.ADR)
    char (*kbd_getchar)(void);
    char (*kbd_poll)(void);


    // File System (FAT32.ADR)
    void     (*fs_init)(uint32_t drive_num, uint32_t fat_start, uint32_t data_start);
    uint32_t (*fs_load_exec)(const char* path, uint32_t load_addr);
    char     (*fs_get_drive)(void);
    int      (*fs_set_drive)(char letter);
    uint32_t (*fs_get_drives_mask)(void);
    int      (*fs_list_entry)(const char* dir_path, uint32_t index, char* name13, uint8_t* attr, uint32_t* size);
    int      (*fs_mkdir)(const char* path);
    int      (*fs_write_file)(const char* path, const uint8_t* data, uint32_t size);
    int      (*fs_read_file)(const char* path, uint8_t* out_buf, uint32_t max_size, uint32_t* out_size);
    int (*fs_delete_file)(const char* path);
    int (*fs_rename_file)(const char* old_path, const char* new_name);
    int (*fs_rmdir)(const char* path);

    // Date (TIME.ADR)
    void (*time_get)(uint8_t* hour, uint8_t* min, uint8_t* sec);
    void (*date_get)(uint8_t* day, uint8_t* month, uint16_t* year);

    // Sound (SPEAKER.ADR)
    void (*speaker_set_enabled)(int enabled);
    void (*speaker_beep)(uint32_t freq_hz, uint32_t delay_loops);

    // Processor (CPUID.ADR)
    void     (*cpu_get_vendor)(char* out_vendor13);
    uint32_t (*cpu_get_features)(void);

        // Графическая подсистема v0.3 (SIMPDISP.ADR)
    int  (*hal_set_video_mode)(uint8_t mode);
    int  (*disp_set_graphics)(void);
    void (*disp_set_text)(void);
    void (*disp_clear)(uint8_t color);
    void (*disp_put_pixel)(int x, int y, uint8_t color);
    void (*disp_fill_rect)(int x, int y, int w, int h, uint8_t color);
    void (*disp_draw_rect)(int x, int y, int w, int h, uint8_t color);
    void (*disp_draw_glyph8)(int x, int y, const uint8_t* glyph16, uint8_t color,
                            int clip_x1, int clip_y1, int clip_x2, int clip_y2);
    void (*disp_draw_bitmap16)(int x, int y, const uint16_t* black_mask, const uint16_t* white_mask,
                            int clip_x1, int clip_y1, int clip_x2, int clip_y2);
    void (*disp_save_cursor)(int x, int y);
    void (*disp_restore_cursor)(void);

    // (PMM + VMM + Kernel Heap)
    uint32_t (*pmm_alloc_frame)(void);
    void     (*pmm_free_frame)(uint32_t phys_addr);
    void*    (*vmm_alloc_pages)(uint32_t virt_addr, uint32_t page_count, uint32_t flags);
    void     (*vmm_free_pages)(uint32_t virt_addr, uint32_t page_count);
    void     (*vmm_map_mmio)(uint32_t phys_addr, uint32_t size);
    uint32_t (*vmm_get_phys_addr)(uint32_t virt_addr);
    void*    (*kmalloc)(size_t size);
    void     (*kfree)(void* ptr);
    uint32_t (*mem_get_total_kb)(void);
    uint32_t (*mem_get_free_kb)(void);

    // Dynamic module loader (with relocation support)
    uint32_t (*mod_load_exec)(const char* path);

    void (*bootdisp_clear)(uint8_t bg_color);
    void (*bootdisp_print)(const char* str, uint8_t color);

    int (*mouse_poll)(int* x, int* y, uint8_t* buttons);

    int (*spawn_prog)(const char* path);

    int  bootdisp_disabled;
    void (*disp_blit_canvas)(int dst_x, int dst_y, int w, int h, const uint8_t* src,
                             int clip_x1, int clip_y1, int clip_x2, int clip_y2);

    int  (*sched_get_task_info)(int slot, char* out_name, uint32_t* out_cr3);
    int  (*sched_kill_task)(int slot);

    void (*bootdisp_text_init)(void);
    void (*bootdisp_loadscr_init)(void);
    void (*bootdisp_bugcheck_init)(void);
    void (*bootdisp_loadscr_progress)(int percent, const char* status);

    uint32_t total_ram_mb;
    char disp_name[32];

    void (*speaker_play)(uint32_t freq_hz);
    void (*speaker_stop)(void);
    void (*speaker_play_pcm)(const uint8_t* data, uint32_t num_samples,
                             uint32_t sample_rate, uint16_t bits_per_sample,
                             uint16_t channels);
    uint32_t irq0_addr;
    uint32_t disp_w;
    uint32_t disp_h;
    char     launch_arg[128];
} AkrylSysTable;


#define SYS_TABLE ((AkrylSysTable*)SYS_TABLE_ADDR)

#endif
