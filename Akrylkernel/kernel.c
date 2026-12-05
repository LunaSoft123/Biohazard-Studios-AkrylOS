#include <stdint.h>
#include "systable.h"

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;         // "AKRO" (0x4F4B5241)
    uint32_t drive_num;
    uint32_t data_start;
    uint32_t fat_start;
    uint32_t kernel_size;
} BootInfo;

typedef struct {
    uint32_t magic;         // "AKRN" (0x4E524B41)
    uint32_t entry_offset;
    uint32_t image_size;
    uint8_t  type;
    uint8_t  reserved[3];
} AkrylModHeader;

typedef struct {
    char     name[11];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t fst_clus_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t fst_clus_lo;
    uint32_t file_size;
} EarlyDirEntry;
#pragma pack(pop)

#define BOOT_MAGIC  0x4F4B5241
#define AKRN_MAGIC  0x4E524B41
#define VGA_WIDTH   80
#define VGA_HEIGHT  25
#define KERNEL_BG   0x1F
#define PANIC_COLOR 0x4F

static volatile uint16_t* const vga_buffer = (uint16_t*)0xB8000;
static int cursor_x = 0;
static int cursor_y = 0;

extern void isr_default_stub(void);
extern void isr80_stub(void);

static inline uint8_t k_inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void k_outb(uint16_t port, uint8_t val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t k_inw(uint16_t port) {
    uint16_t ret;
    __asm__ __volatile__("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

// --- ÒÅÊÑÒÎÂÛÉ ÂÛÂÎÄ ßÄÐÀ (EARLY CONSOLE / PANIC) ---
static void update_hw_cursor(void) {
    uint16_t pos = cursor_y * VGA_WIDTH + cursor_x;
    k_outb(0x3D4, 0x0F); k_outb(0x3D5, (uint8_t)(pos & 0xFF));
    k_outb(0x3D4, 0x0E); k_outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

static void sync_hw_cursor(void) {
    k_outb(0x3D4, 0x0F);
    uint16_t pos = k_inb(0x3D5);
    k_outb(0x3D4, 0x0E);
    pos |= ((uint16_t)k_inb(0x3D5)) << 8;

    cursor_x = pos % VGA_WIDTH;
    cursor_y = pos / VGA_WIDTH;
    if (cursor_y >= VGA_HEIGHT) {
        cursor_y = VGA_HEIGHT - 1;
        cursor_x = 0;
    }

    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        char ch = (char)(vga_buffer[i] & 0xFF);
        vga_buffer[i] = (uint16_t)ch | ((uint16_t)KERNEL_BG << 8);
    }
}

void kclear_screen(uint8_t color) {
    uint16_t blank = (' ' | (color << 8));
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) vga_buffer[i] = blank;
    cursor_x = 0; cursor_y = 0;
    update_hw_cursor();
}

static void kscroll(uint8_t color) {
    if (cursor_y >= VGA_HEIGHT) {
        for (int y = 1; y < VGA_HEIGHT; y++) {
            for (int x = 0; x < VGA_WIDTH; x++) {
                vga_buffer[(y - 1) * VGA_WIDTH + x] = vga_buffer[y * VGA_WIDTH + x];
            }
        }
        uint16_t blank = (' ' | (color << 8));
        for (int x = 0; x < VGA_WIDTH; x++) vga_buffer[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = blank;
        cursor_y = VGA_HEIGHT - 1;
    }
}

void kputchar(char c, uint8_t color) {
    if (c == '\n') {
        cursor_x = 0; cursor_y++;
    } else if (c == '\b') {
        if (cursor_x > 0) {
            cursor_x--;
            vga_buffer[cursor_y * VGA_WIDTH + cursor_x] = (' ' | (color << 8));
        }
    } else {
        vga_buffer[cursor_y * VGA_WIDTH + cursor_x] = (c | (color << 8));
        cursor_x++;
        if (cursor_x >= VGA_WIDTH) { cursor_x = 0; cursor_y++; }
    }
    kscroll(color);
}

void kprint(const char* str) {
    for (int i = 0; str[i] != '\0'; i++) {
        kputchar(str[i], KERNEL_BG);
    }
    update_hw_cursor();
}

// --- BUGCHECK / STOP ---
void kernel_bugcheck(const char* stop_code, uint32_t err_addr) {
    __asm__ __volatile__("cli");
    kclear_screen(PANIC_COLOR);

    const char* stop_lbl = "Stop: ";
    for (int i = 0; stop_lbl[i]; i++) kputchar(stop_lbl[i], PANIC_COLOR);
    for (int i = 0; stop_code[i]; i++) kputchar(stop_code[i], PANIC_COLOR);

    const char* addr_lbl = " (0x";
    for (int i = 0; addr_lbl[i]; i++) kputchar(addr_lbl[i], PANIC_COLOR);
    const char* hex = "0123456789ABCDEF";
    for (int i = 28; i >= 0; i -= 4) kputchar(hex[(err_addr >> i) & 0xF], PANIC_COLOR);
    kputchar(')', PANIC_COLOR);

    const char* halt_msg = "\n\nSystem halted. Please reset your computer manually.";
    for (int i = 0; halt_msg[i]; i++) kputchar(halt_msg[i], PANIC_COLOR);

    while (1) __asm__ __volatile__("hlt");
}

extern uint32_t isr_exc_table[32];

void cpu_exception_handler(uint32_t vector, uint32_t err_code, uint32_t eip) {
    static const char* const exc_names[32] = {
        "DIVIDE_BY_ZERO",
        "DEBUG_EXCEPTION",
        "NON_MASKABLE_INTERRUPT",
        "BREAKPOINT_TRAP",
        "OVERFLOW_TRAP",
        "BOUND_RANGE_EXCEEDED",
        "INVALID_OPCODE",
        "DEVICE_NOT_AVAILABLE",
        "DOUBLE_FAULT",
        "COPROCESSOR_SEGMENT_OVERRUN",
        "INVALID_TSS",
        "SEGMENT_NOT_PRESENT",
        "STACK_SEGMENT_FAULT",
        "GENERAL_PROTECTION_FAULT",
        "PAGE_FAULT",
        "RESERVED_EXCEPTION_15",
        "X87_FPU_FLOATING_POINT_ERROR",
        "ALIGNMENT_CHECK",
        "MACHINE_CHECK",
        "SIMD_FLOATING_POINT_ERROR",
        "VIRTUALIZATION_EXCEPTION",
        "CONTROL_PROTECTION_EXCEPTION",
        "RESERVED_EXCEPTION_22",
        "RESERVED_EXCEPTION_23",
        "RESERVED_EXCEPTION_24",
        "RESERVED_EXCEPTION_25",
        "RESERVED_EXCEPTION_26",
        "RESERVED_EXCEPTION_27",
        "HYPERVISOR_INJECTION_EXCEPTION",
        "VMM_COMMUNICATION_EXCEPTION",
        "SECURITY_EXCEPTION",
        "RESERVED_EXCEPTION_31"
    };

    const char* name = (vector < 32) ? exc_names[vector] : "UNKNOWN_CPU_EXCEPTION";
    kernel_bugcheck(name, eip);
}

// --- EARLY BOOT LOADER (ÒÎËÜÊÎ ÄËß ÇÀÃÐÓÇÊÈ HAL.LBA È FAT32.ADR) ---
static int early_read_sector(uint32_t lba, uint8_t* buf) {
    k_outb(0x1F6, 0xE0 | ((lba >> 24) & 0x0F));
    for (int i = 0; i < 4; i++) k_inb(0x3F6);
    uint8_t st = k_inb(0x1F7);
    if (st == 0xFF || st == 0x00) return 0;

    k_outb(0x1F2, 1);
    k_outb(0x1F3, (uint8_t)(lba & 0xFF));
    k_outb(0x1F4, (uint8_t)((lba >> 8) & 0xFF));
    k_outb(0x1F5, (uint8_t)((lba >> 16) & 0xFF));
    k_outb(0x1F7, 0x20);

    uint32_t timeout = 1000000;
    while (timeout--) {
        st = k_inb(0x1F7);
        if (st & 0x01) return 0;
        if (!(st & 0x80) && (st & 0x08)) break;
    }
    if (timeout == 0) return 0;

    uint16_t* ptr = (uint16_t*)buf;
    for (int i = 0; i < 256; i++) ptr[i] = k_inw(0x1F0);
    return 1;
}

static int early_memcmp(const void* a, const void* b, int n) {
    const uint8_t* p1 = (const uint8_t*)a;
    const uint8_t* p2 = (const uint8_t*)b;
    for (int i = 0; i < n; i++) if (p1[i] != p2[i]) return 1;
    return 0;
}

static uint32_t early_find_entry(BootInfo* info, uint32_t dir_clus, const char* name11) {
    uint8_t sec[512];
    if (!early_read_sector(info->data_start + (dir_clus - 2), sec)) return 0;
    EarlyDirEntry* ent = (EarlyDirEntry*)sec;
    for (int i = 0; i < 16; i++) {
        if (ent[i].name[0] == 0) return 0;
        if (early_memcmp(ent[i].name, name11, 11) == 0) {
            return ((uint32_t)ent[i].fst_clus_hi << 16) | ent[i].fst_clus_lo;
        }
    }
    return 0;
}

static int early_load_and_exec(BootInfo* info, uint32_t file_clus, uint32_t load_addr) {
    if (file_clus < 2) return 0;
    uint8_t* dest = (uint8_t*)load_addr;
    uint8_t fat_sec[512];
    uint32_t clus = file_clus;

    while (clus >= 2 && clus < 0x0FFFFFF8) {
        if (!early_read_sector(info->data_start + (clus - 2), dest)) return 0;
        dest += 512;
        if (!early_read_sector(info->fat_start + (clus * 4) / 512, fat_sec)) return 0;
        clus = (*(uint32_t*)(fat_sec + (clus * 4) % 512)) & 0x0FFFFFFF;
    }

    AkrylModHeader* hdr = (AkrylModHeader*)load_addr;
    if (hdr->magic != AKRN_MAGIC) return 0;
    void (*entry)(void) = (void (*)(void))(load_addr + hdr->entry_offset);
    entry();
    return 1;
}

// --- ÑÈÑÒÅÌÍÛÅ ÂÛÇÎÂÛ (INT 0x80) ---
uint32_t syscall_handler(uint32_t num, uint32_t arg1, uint32_t arg2, uint32_t arg3) {
    switch (num) {
        case 1: kprint((const char*)arg1); break;
        case 2:
            kputchar((char)arg1, KERNEL_BG);
            update_hw_cursor();
            break;
        case 3:
            if (!SYS_TABLE->kbd_getchar) kernel_bugcheck("KEYBOARD_DRIVER_MISSING", 0);
            return (uint32_t)SYS_TABLE->kbd_getchar();
        case 4: kclear_screen(KERNEL_BG); break;
        case 5:
            if (!SYS_TABLE->hal_reboot) kernel_bugcheck("HAL_MISSING", 0);
            SYS_TABLE->hal_reboot();
            break;
        case 6:
            if (SYS_TABLE->hal_shutdown) SYS_TABLE->hal_shutdown();
            __asm__ __volatile__("cli");
            kclear_screen(KERNEL_BG);
            cursor_y = 11; cursor_x = 18;
            kprint("It is now safe to turn off your computer.");
            while (1) __asm__ __volatile__("hlt");
            break;
        case 7: // SYS_EXEC
            if (!SYS_TABLE->fs_load_exec) kernel_bugcheck("FS_DRIVER_MISSING", 0);
            {
                uint32_t entry = SYS_TABLE->fs_load_exec((const char*)arg1, arg2);
                if (!entry) return 0;
                void (*prog)(void) = (void (*)(void))entry;
                prog();
                return 1;
            }
        case 8: // SYS_PANIC
            kernel_bugcheck((const char*)arg1, arg2);
            break;
        case 9:
            return SYS_TABLE->fs_get_drive ? (uint32_t)SYS_TABLE->fs_get_drive() : 0;
        case 10:
            return SYS_TABLE->fs_set_drive ? (uint32_t)SYS_TABLE->fs_set_drive((char)arg1) : 0;
        case 11:
            return SYS_TABLE->fs_get_drives_mask ? SYS_TABLE->fs_get_drives_mask() : 0;
        case 12:
            if (!SYS_TABLE->fs_list_entry) return 0;
            {
                uint32_t* args = (uint32_t*)arg1;
                return (uint32_t)SYS_TABLE->fs_list_entry(
                    (const char*)args[0],
                    args[1],
                    (char*)args[2],
                    (uint8_t*)args[3],
                    (uint32_t*)args[4]
                );
            }
    }
    return 0;
}

static void kprint_uint(uint32_t num) {
    char buf[12];
    int i = 0;
    if (num == 0) {
        kputchar('0', KERNEL_BG);
        update_hw_cursor();
        return;
    }
    while (num > 0) {
        buf[i++] = (char)('0' + (num % 10));
        num /= 10;
    }
    while (i > 0) {
        kputchar(buf[--i], KERNEL_BG);
    }
    update_hw_cursor();
}

// --- ÒÎ×ÊÀ ÂÕÎÄÀ ßÄÐÀ ---
void kernel_main(BootInfo* info) {
    kclear_screen(KERNEL_BG);
    kprint("Biohazard Studios AkrylOS v0.1\n\n");

    if (!info || info->magic != BOOT_MAGIC) {
        kernel_bugcheck("INVALID_BOOT_INFO_MAGIC", (uint32_t)info);
    }

    uint8_t* st = (uint8_t*)SYS_TABLE_ADDR;
    for (uint32_t i = 0; i < sizeof(AkrylSysTable); i++) st[i] = 0;

    SYS_TABLE->magic              = SYS_TABLE_MAGIC;
    SYS_TABLE->isr_default_addr   = (uint32_t)isr_default_stub;
    SYS_TABLE->isr80_addr         = (uint32_t)isr80_stub;
    SYS_TABLE->isr_exc_table_addr = (uint32_t)isr_exc_table;

    uint32_t akrylos_clus = early_find_entry(info, 2, "AKRYLOS    ");
    uint32_t drivers_clus = early_find_entry(info, akrylos_clus, "DRIVERS    ");
    if (!akrylos_clus || !drivers_clus) {
        kernel_bugcheck("SYSTEM_DIR_CORRUPTED", 0);
    }

    // 1. Çàãðóæàåì HAL.LBA (0x20000)
    uint32_t hal_clus = early_find_entry(info, akrylos_clus, "HAL     LBA");
    if (!early_load_and_exec(info, hal_clus, 0x00020000) || !SYS_TABLE->ata_read_sector) {
        kernel_bugcheck("HAL_LOAD_FAILED", 0x00020000);
    }

    int drivers_loaded = 0;

    // 2. Äðàéâåð ôàéëîâîé ñèñòåìû FAT32.ADR (êðèòè÷åñêèé)
    uint32_t fat_clus = early_find_entry(info, drivers_clus, "FAT32   ADR");
    if (!early_load_and_exec(info, fat_clus, 0x00030000) || !SYS_TABLE->fs_init) {
        kprint("FAT32.ADR - driver is not loaded\n");
        kernel_bugcheck("FAT32_DRIVER_FAILED", 0x00030000);
    } else {
        drivers_loaded++;
    }

    // 3. Äðàéâåð êëàâèàòóðû KEYBOARD.ADR
    uint32_t kbd_clus = early_find_entry(info, drivers_clus, "KEYBOARDADR");
    if (!early_load_and_exec(info, kbd_clus, 0x00040000) || !SYS_TABLE->kbd_getchar) {
        kprint("KEYBOARD.ADR - driver is not loaded\n");
    } else {
        drivers_loaded++;
    }

    kprint("Drivers loaded: ");
    kprint_uint(drivers_loaded);
    kprint("\n\n");

    // 4. Ìîíòèðóåì ÔÑ è çàïóñêàåì SESMGR.KRN (0x50000)
    SYS_TABLE->fs_init(info->drive_num, info->fat_start, info->data_start);
    __asm__ __volatile__("sti");

    uint32_t sesmgr_entry = SYS_TABLE->fs_load_exec("C:\\AKRYLOS\\SESMGR.KRN", 0x00050000);
    if (sesmgr_entry == 0) {
        kernel_bugcheck("SESMGR_INIT_FAILED", 0x00050000);
    }

    void (*start_sesmgr)(void) = (void (*)(void))sesmgr_entry;
    start_sesmgr();

    kernel_bugcheck("SESMGR_TERMINATED_UNEXPECTEDLY", sesmgr_entry);
}

