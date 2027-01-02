#include <stdint.h>
#include <stddef.h>
#include "systable.h"
#include "hal/io.h"
#include "MemMap/pmm.h"
#include "MemMap/vmm.h"
#include "MemMap/kheap.h"
#include "sched.h"
#include "akrylver.h"

#define BOOT_MAGIC      0x4F4B5241 // "AKRO"
#define AKRN_MAGIC      0x4E524B41 // "AKRN"

#define AKRNLIB_VADDR   0x18000000
#define SESMGR_VADDR    0x1C000000
#define DRV_SLOT_BASE   0x20000000
#define DRV_SLOT_STRIDE 0x00040000
#define PROG_VADDR_BASE 0x40000000 // 1 GB - virtual program database
#define PROG_VADDR_STEP 0x01000000 // 16 MB per process nesting level

#define VGA_MEM         ((volatile uint16_t*)0x000B8000)
#define KERNEL_BG       0x1F       // White text on a blue background

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t drive_num;
    uint32_t data_start;
    uint32_t fat_start;
    uint32_t kernel_size;
    uint32_t preloaded;
    uint32_t e820_count;
    uint32_t e820_addr;
} BootInfo;

typedef struct {
    uint32_t magic;
    uint32_t entry_offset;
    uint32_t image_size;
    uint8_t  type;
    uint8_t  reserved;
    uint16_t image_base_hi;
} __attribute__((packed)) AkrylModHeader;
#pragma pack(pop)

// Assembly stubs from entry.asm
extern void isr_default_stub(void);
extern void isr80_stub(void);
extern void isr_irq0_stub(void);
extern uint32_t isr_exc_table[];

// Kernel console output state and program nesting
static int cursor_x = 0;
static int cursor_y = 0;
static uint8_t current_attr = KERNEL_BG;
static uint32_t prog_nesting_depth = 0;

// ===========================================================================
// 1. Basic kernel text output (VGA 80x25)
// ===========================================================================
static void vga_update_cursor(void) {
    uint16_t pos = (uint16_t)(cursor_y * 80 + cursor_x);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

static void kclear_screen(uint8_t attr) {
    current_attr = attr;

    if (SYS_TABLE && SYS_TABLE->bootdisp_clear) {
        SYS_TABLE->bootdisp_clear((attr >> 4) & 0x0F);
        return;
    }

    uint16_t blank = ((uint16_t)attr << 8) | ' ';
    for (int i = 0; i < 80 * 25; i++) {
        VGA_MEM[i] = blank;
    }
    cursor_x = 0;
    cursor_y = 0;
    vga_update_cursor();
}

static void kputchar(char c) {
    if (SYS_TABLE && SYS_TABLE->bootdisp_disabled) return;

    if (SYS_TABLE && SYS_TABLE->bootdisp_print) {
        char buf[2] = { c, '\0' };
        SYS_TABLE->bootdisp_print(buf, current_attr & 0x0F);
        return;
    }

    if (c == '\n') {
        cursor_x = 0;
        cursor_y++;
    } else if (c == '\r') {
        cursor_x = 0;
    } else if (c == '\b') {
        if (cursor_x > 0) {
            cursor_x--;
        } else if (cursor_y > 0) {
            cursor_y--;
            cursor_x = 79;
        }
        VGA_MEM[cursor_y * 80 + cursor_x] = ((uint16_t)current_attr << 8) | ' ';
    } else {
        VGA_MEM[cursor_y * 80 + cursor_x] = ((uint16_t)current_attr << 8) | (uint8_t)c;
        cursor_x++;
        if (cursor_x >= 80) {
            cursor_x = 0;
            cursor_y++;
        }
    }

    if (cursor_y >= 25) {
        for (int y = 1; y < 25; y++) {
            for (int x = 0; x < 80; x++) {
                VGA_MEM[(y - 1) * 80 + x] = VGA_MEM[y * 80 + x];
            }
        }
        uint16_t blank = ((uint16_t)current_attr << 8) | ' ';
        for (int x = 0; x < 80; x++) {
            VGA_MEM[24 * 80 + x] = blank;
        }
        cursor_y = 24;
    }

    vga_update_cursor();
}


static void kprint(const char* s) {
    if (!s) return;
    if (SYS_TABLE && SYS_TABLE->bootdisp_disabled) return;

    if (SYS_TABLE && SYS_TABLE->bootdisp_print) {
        SYS_TABLE->bootdisp_print(s, current_attr & 0x0F);
        return;
    }

    while (*s) kputchar(*s++);
}

static void kprint_hex(uint32_t val) {
    const char* hex = "0123456789ABCDEF";
    kprint("0x");
    for (int i = 28; i >= 0; i -= 4) {
        kputchar(hex[(val >> i) & 0xF]);
    }
}

static void kprint_uint(uint32_t val) {
    if (val == 0) { kputchar('0'); return; }
    char buf[16];
    int i = 0;
    while (val > 0) {
        buf[i++] = '0' + (val % 10);
        val /= 10;
    }
    while (--i >= 0) kputchar(buf[i]);
}

static int bugcheck_active = 0;

void kernel_bugcheck(const char* code, uint32_t param) {
    __asm__ __volatile__("cli");

    if (!bugcheck_active) {
        bugcheck_active = 1;
        if (SYS_TABLE && SYS_TABLE->bootdisp_bugcheck_init) {
            SYS_TABLE->bootdisp_bugcheck_init();
        } else if (SYS_TABLE) {
            SYS_TABLE->bootdisp_disabled = 0;
        }
    }

    kprint("\n*** STOP: ");
    kprint(code);
    kprint(" (");
    kprint_hex(param);
    kprint(")\n\nSystem halted. Please reset your computer manually.\n");

    while (1) __asm__ __volatile__("hlt");
}

static const char* exception_name(uint32_t vec) {
    switch (vec) {
        case 0x00: return "DIVIDE_BY_ZERO";
        case 0x06: return "INVALID_OPCODE";
        case 0x08: return "DOUBLE_FAULT";
        case 0x0D: return "GENERAL_PROTECTION_FAULT";
        case 0x0E: return "PAGE_FAULT";
        default:   return "CPU_EXCEPTION";
    }
}

uint32_t syscall_handler(uint32_t num, uint32_t arg1, uint32_t arg2, uint32_t arg3) {
    (void)arg2; (void)arg3;

    switch (num) {
        case 3: // lib_print(const char* str)
            if (arg1) kprint((const char*)arg1);
            return 1;
        case 4: // lib_putchar(char c)
            kputchar((char)arg1);
            return 1;
        case 5: // lib_clear()
            kclear_screen(KERNEL_BG);
            return 1;
        default:
            return 0;
    }
}

// Processor exception handler (called from entry.asm)
void cpu_exception_handler(uint32_t vector, uint32_t err_code, uint32_t eip) {
    if (vector == 1 || vector == 3) return;

    uint32_t cr2 = 0;
    __asm__ __volatile__("mov %%cr2, %0" : "=r"(cr2));

    if (!bugcheck_active) {
        bugcheck_active = 1;
        if (SYS_TABLE && SYS_TABLE->bootdisp_bugcheck_init) {
            SYS_TABLE->bootdisp_bugcheck_init();
        } else if (SYS_TABLE) {
            SYS_TABLE->bootdisp_disabled = 0;
        }
    }

    kprint("\nEXCEPTION: "); kprint(exception_name(vector));
    kprint("\nVEC="); kprint_hex(vector);
    kprint("  EIP="); kprint_hex(eip);
    kprint("\nCR2="); kprint_hex(cr2);
    kprint("  ERR="); kprint_hex(err_code);

    if (vector == 0x0E) {
        kprint(" [");
        kprint((err_code & 1) ? "PROT " : "NOT_PRESENT ");
        kprint((err_code & 2) ? "WRITE " : "READ ");
        kprint((err_code & 4) ? "USER" : "KERNEL");
        kprint("]");
    }

    kernel_bugcheck(exception_name(vector), vector);
}

// ===========================================================================
// 2. Virtual module loader (VMM mapping without relocations!)
// ===========================================================================
static int exec_preloaded_module(uint32_t phys_addr) {
    AkrylModHeader* hdr = (AkrylModHeader*)phys_addr;
    if (hdr->magic != AKRN_MAGIC) return 0;
    int (*entry)(void) = (int (*)(void))(phys_addr + hdr->entry_offset);
    return entry();
}

// Загружает модуль с диска по точному виртуальному адресу target_vaddr
static uint32_t next_dyn_lba_vaddr = 0x30000000;

static uint32_t load_module_to_vaddr(const char* path, uint32_t target_vaddr, uint32_t* out_pages) {
    uint32_t max_size = 64 * 1024;
    uint8_t* io_buf = (uint8_t*)kmalloc(max_size);
    if (!io_buf) return 0;

    uint32_t file_size = 0;
    if (!SYS_TABLE->fs_read_file(path, io_buf, max_size, &file_size) || file_size < sizeof(AkrylModHeader)) {
        kfree(io_buf);
        return 0;
    }

    AkrylModHeader* hdr = (AkrylModHeader*)io_buf;
    if (hdr->magic != AKRN_MAGIC || hdr->image_size == 0) {
        kfree(io_buf);
        return 0;
    }

    uint32_t pages = (hdr->image_size + PAGE_SIZE - 1) / PAGE_SIZE + 8;
    void* mapped = vmm_alloc_pages(target_vaddr, pages, PAGE_PRESENT | PAGE_RW | PAGE_USER);
    if (!mapped) {
        kfree(io_buf);
        return 0;
    }

    uint32_t cr3;
    __asm__ __volatile__("mov %%cr3, %0" : "=r"(cr3));
    __asm__ __volatile__("mov %0, %%cr3" : : "r"(cr3));

    uint8_t* dst = (uint8_t*)target_vaddr;
    for (uint32_t i = 0; i < pages * PAGE_SIZE; i++) dst[i] = 0;

    uint32_t copy_len = (file_size < hdr->image_size) ? file_size : hdr->image_size;
    for (uint32_t i = 0; i < copy_len; i++) dst[i] = io_buf[i];

    uint32_t entry = target_vaddr + hdr->entry_offset;
    if (out_pages) *out_pages = pages;

    kfree(io_buf);
    return entry;
}

// Universal program launch (.prg) via SYS_TABLE->mod_load_exec
uint32_t mod_load_exec(const char* path) {
    uint32_t vaddr = PROG_VADDR_BASE + (prog_nesting_depth * PROG_VADDR_STEP);
    uint32_t pages = 0;
    uint32_t entry = load_module_to_vaddr(path, vaddr, &pages);
    if (!entry) return 0;

    // Return the entry address; the akrnlib wrapper calls it and clears the slot on exit
    prog_nesting_depth++;
    return entry;
}

// Freeing up the program's virtual slot after its completion
void mod_unload_last_prog(void) {
    if (prog_nesting_depth > 0) {
        prog_nesting_depth--;
        uint32_t vaddr = PROG_VADDR_BASE + (prog_nesting_depth * PROG_VADDR_STEP);
        // Free up to 1024 pages (4 MB) in the terminated program slot
        vmm_free_pages(vaddr, 1024);
    }
}

static void switch_proc_cr3(uint32_t target_pd, uint32_t* out_prev_pd) {
    uint32_t eflags;
    __asm__ __volatile__("pushfl; popl %0; cli" : "=r"(eflags));
    uint32_t prev = vmm_switch_address_space(target_pd);
    sched_set_current_cr3(target_pd);
    if (out_prev_pd) *out_prev_pd = prev;
    if (eflags & 0x200) {
        __asm__ __volatile__("sti");
    }
}

static int run_isolated_program(const char* path) {
    uint32_t proc_pd = vmm_create_address_space();
    if (!proc_pd) return 0;

    uint32_t parent_pd = 0;
    switch_proc_cr3(proc_pd, &parent_pd);

    uint32_t entry = load_module_to_vaddr(path, PROG_VADDR_BASE, 0);
    if (!entry) {
        switch_proc_cr3(parent_pd, 0);
        vmm_destroy_address_space(proc_pd);
        return 0;
    }

    ((int (*)(void))entry)();

    switch_proc_cr3(parent_pd, 0);
    vmm_destroy_address_space(proc_pd);
    return 1;
}

static int str_ends_with_lik(const char* path) {
    if (!path) return 0;
    int len = 0;
    while (path[len]) len++;
    if (len < 4) return 0;
    char c1 = path[len - 4];
    char c2 = path[len - 3];
    char c3 = path[len - 2];
    char c4 = path[len - 1];
    return (c1 == '.' &&
           (c2 == 'L' || c2 == 'l') &&
           (c3 == 'I' || c3 == 'i') &&
           (c4 == 'K' || c4 == 'k'));
}
static void parse_lik_file(const char* lik_path, char* out_target, int max_target, char* out_name, int max_name) {
    if (out_target && max_target > 0) {
        int i = 0;
        while (lik_path && lik_path[i] && i < max_target - 1) {
            out_target[i] = lik_path[i];
            i++;
        }
        out_target[i] = '\0';
    }
    if (out_name && max_name > 0) out_name[0] = '\0';

    if (!str_ends_with_lik(lik_path)) return;
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file) return;

    char buf[256];
    uint32_t fsize = 0;
    if (!SYS_TABLE->fs_read_file(lik_path, buf, sizeof(buf) - 1, &fsize) || fsize == 0) return;
    buf[fsize] = '\0';

    for (uint32_t pos = 0; pos < fsize; pos++) {
        if (pos == 0 || buf[pos - 1] == '\n' || buf[pos - 1] == '\r') {
            /* Check TARGET= */
            if (out_target && max_target > 0 &&
                (buf[pos] == 'T' || buf[pos] == 't') &&
                (buf[pos + 1] == 'A' || buf[pos + 1] == 'a') &&
                (buf[pos + 2] == 'R' || buf[pos + 2] == 'r') &&
                (buf[pos + 3] == 'G' || buf[pos + 3] == 'g') &&
                (buf[pos + 4] == 'E' || buf[pos + 4] == 'e') &&
                (buf[pos + 5] == 'T' || buf[pos + 5] == 't') &&
                buf[pos + 6] == '=') {
                uint32_t p = pos + 7;
                while (buf[p] == ' ' || buf[p] == '\t') p++;
                int dst = 0;
                while (buf[p] && buf[p] != '\r' && buf[p] != '\n' && dst < max_target - 1) {
                    out_target[dst++] = buf[p++];
                }
                while (dst > 0 && (out_target[dst - 1] == ' ' || out_target[dst - 1] == '\t')) dst--;
                out_target[dst] = '\0';
            }
            /* Check NAME= */
            if (out_name && max_name > 0 &&
                (buf[pos] == 'N' || buf[pos] == 'n') &&
                (buf[pos + 1] == 'A' || buf[pos + 1] == 'a') &&
                (buf[pos + 2] == 'M' || buf[pos + 2] == 'm') &&
                (buf[pos + 3] == 'E' || buf[pos + 3] == 'e') &&
                buf[pos + 4] == '=') {
                uint32_t p = pos + 5;
                while (buf[p] == ' ' || buf[p] == '\t') p++;
                int dst = 0;
                while (buf[p] && buf[p] != '\r' && buf[p] != '\n' && dst < max_name - 1) {
                    out_name[dst++] = buf[p++];
                }
                while (dst > 0 && (out_name[dst - 1] == ' ' || out_name[dst - 1] == '\t')) dst--;
                out_name[dst] = '\0';
            }
        }
    }
}

static int str_ends_with_set(const char* path) {
    if (!path) return 0;
    int len = 0;
    while (path[len]) len++;
    if (len < 4) return 0;
    return (path[len - 4] == '.' &&
           (path[len - 3] == 'S' || path[len - 3] == 's') &&
           (path[len - 2] == 'E' || path[len - 2] == 'e') &&
           (path[len - 1] == 'T' || path[len - 1] == 't'));
}

static int spawn_isolated_program(const char* raw_path) {
    char path[128];
    parse_lik_file(raw_path, path, sizeof(path), 0, 0);
        if (str_ends_with_set(path)) {
        if (SYS_TABLE) {
            int i = 0;
            while (path[i] && i < 127) {
                SYS_TABLE->launch_arg[i] = path[i];
                i++;
            }
            SYS_TABLE->launch_arg[i] = '\0';
        }
        const char* host = "C:\\AKRYLOS\\RUNLBA.PRG";
        int i = 0;
        while (host[i]) {
            path[i] = host[i];
            i++;
        }
        path[i] = '\0';
    }

    sched_lock();

    uint32_t proc_pd = vmm_create_address_space();
    if (!proc_pd) {
        sched_unlock();
        return -1;
    }
    uint32_t prev_pd = 0;
    switch_proc_cr3(proc_pd, &prev_pd);

    uint32_t entry = load_module_to_vaddr(path, PROG_VADDR_BASE, 0);
    switch_proc_cr3(prev_pd, 0);

    if (!entry) {
        vmm_destroy_address_space(proc_pd);
        sched_unlock();
        return -1;
    }

    int task_id = sched_create_task(entry, proc_pd);
    if (task_id < 0) {
        vmm_destroy_address_space(proc_pd);
        sched_unlock();
        return -1;
    }

    const char* short_name = path;
    for (int i = 0; path[i]; i++) {
        if (path[i] == '\\' || path[i] == '/') short_name = &path[i + 1];
    }
    sched_set_task_name(task_id, short_name);

    sched_unlock();
    return task_id;
}

static int load_shared_library(const char* path, uint32_t base_vaddr) {
    uint32_t entry = load_module_to_vaddr(path, base_vaddr, 0);
    if (!entry) return 0;

    uint32_t krn_cr3 = sched_get_kernel_cr3();
    if (krn_cr3) {
        uint32_t cur_cr3;
        __asm__ __volatile__("mov %%cr3, %0" : "=r"(cur_cr3));
        uint32_t* cur_pd = (uint32_t*)(cur_cr3 & ~0xFFF);
        uint32_t* krn_pd = (uint32_t*)(krn_cr3 & ~0xFFF);
        uint32_t pd_idx = base_vaddr >> 22;
        krn_pd[pd_idx] = cur_pd[pd_idx];
    }

    ((void (*)(void))entry)();
    return 1;
}

static int is_lba_module(const char* path) {
    if (!path) return 0;
    int len = 0;
    while (path[len]) len++;
    if (len < 4) return 0;
    char c1 = path[len - 3];
    char c2 = path[len - 2];
    char c3 = path[len - 1];
    if (path[len - 4] != '.') return 0;

    int is_lba = ((c1 == 'L' || c1 == 'l') &&
                  (c2 == 'B' || c2 == 'b') &&
                  (c3 == 'A' || c3 == 'a'));
    int is_set = ((c1 == 'S' || c1 == 's') &&
                  (c2 == 'E' || c2 == 'e') &&
                  (c3 == 'T' || c3 == 't'));
    return is_lba || is_set;
}

static uint32_t next_extra_lba_vaddr = 0x30300000;

static int str_contains_ci(const char* s, const char* sub) {
    if (!s || !sub) return 0;
    for (int i = 0; s[i]; i++) {
        int j = 0;
        while (sub[j] && s[i + j]) {
            char a = s[i + j];
            char b = sub[j];
            if (a >= 'a' && a <= 'z') a -= 32;
            if (b >= 'a' && b <= 'z') b -= 32;
            if (a != b) break;
            j++;
        }
        if (!sub[j]) return 1;
    }
    return 0;
}

static uint32_t mod_load_exec_isolated(const char* path) {
    if (is_lba_module(path)) {
        uint32_t base = 0;
        if (str_contains_ci(path, "AIELIB")) {
            base = 0x30000000;
        } else if (str_contains_ci(path, "SYSRES")) {
            base = 0x30100000;
        } else if (str_contains_ci(path, "AIECON")) {
            base = 0x30200000;
        } else if (str_contains_ci(path, "SETOSUI")) {
            base = 0x30300000;
        } else if (str_contains_ci(path, "LOGAKLIB")) {
            base = 0x30400000;
        } else if (str_ends_with_set(path)) {
            base = 0x30500000;
        } else {
            base = next_extra_lba_vaddr;
            next_extra_lba_vaddr += 0x00100000;
        }
        return (uint32_t)load_shared_library(path, base);
    }
    return (uint32_t)run_isolated_program(path);
}

// ===========================================================================
// 3. The main entry point of the AkrylOS microkernel
// ===========================================================================
void kernel_main(BootInfo* info) {
    if (!info || info->magic != BOOT_MAGIC || !info->preloaded) {
        kernel_bugcheck("INVALID_BOOT_INFO", (uint32_t)info);
    }

    // 1. Сначала очищаем и заполняем базовую SYS_TABLE (0x00000600)
    uint8_t* st_raw = (uint8_t*)SYS_TABLE_ADDR;
    for (uint32_t i = 0; i < sizeof(AkrylSysTable); i++) st_raw[i] = 0;

    SYS_TABLE->magic              = SYS_TABLE_MAGIC;
    SYS_TABLE->isr_default_addr   = (uint32_t)isr_default_stub;
    SYS_TABLE->isr80_addr         = (uint32_t)isr80_stub;
    SYS_TABLE->irq0_addr          = (uint32_t)isr_irq0_stub;
    SYS_TABLE->isr_exc_table_addr = (uint32_t)isr_exc_table;
    SYS_TABLE->mod_load_exec      = mod_load_exec_isolated;
    SYS_TABLE->spawn_prog = spawn_isolated_program;

    // 2. Launch BOOTDISP.LBA and immediately enable the mode from the preloaded 0x0003C000 (BOOTDISP.CFG)
    exec_preloaded_module(0x00034000);

    int use_loadscr = 0;
    const char* pre_cfg = (const char*)0x0003C000;
    for (int i = 0; i < 240 && pre_cfg[i]; i++) {
        if (pre_cfg[i] == 'm' && pre_cfg[i+1] == 'o' && pre_cfg[i+2] == 'd' &&
            pre_cfg[i+3] == 'e' && pre_cfg[i+4] == '=') {
            if (pre_cfg[i+5] == 'l' && pre_cfg[i+6] == 'o' && pre_cfg[i+7] == 'a' &&
                pre_cfg[i+8] == 'd' && pre_cfg[i+9] == 's' && pre_cfg[i+10] == 'c') {
                use_loadscr = 1;
            }
            break;
        }
    }

    if (use_loadscr && SYS_TABLE->bootdisp_loadscr_init) {
        SYS_TABLE->bootdisp_loadscr_init();
        SYS_TABLE->bootdisp_disabled = 1;
        if (SYS_TABLE->bootdisp_loadscr_progress) {
            SYS_TABLE->bootdisp_loadscr_progress(10, 0);
        }
    } else {
        if (SYS_TABLE->bootdisp_text_init) {
            SYS_TABLE->bootdisp_text_init();
        } else {
            kclear_screen(0x00);
        }
        kprint("Biohazard Studios " AKRYLOS_FULL_VER "\n\n");
    }

    #define BOOT_PROGRESS(pct) do { \
        if (use_loadscr && SYS_TABLE->bootdisp_loadscr_progress) { \
            SYS_TABLE->bootdisp_loadscr_progress((pct), 0); \
        } \
    } while (0)


    if (!info || info->magic != BOOT_MAGIC || !info->preloaded) {
        kernel_bugcheck("INVALID_BOOT_INFO", (uint32_t)info);
    }

    // 2. Включаем PMM + VMM + Kernel Heap (до 4 ГБ RAM)
    pmm_init((E820Entry*)info->e820_addr, info->e820_count, 0x01000000);
    vmm_init(0x00100000);
    kheap_init(0x08000000, 1024); // The kernel heap starts at 128 MB and grows to 4 GB

        // 3. Initialize the preemptive task scheduler (IRQ0)
    uint32_t k_cr3;
    __asm__ __volatile__("mov %%cr3, %0" : "=r"(k_cr3));
    sched_init(k_cr3);
    BOOT_PROGRESS(20);

    SYS_TABLE->pmm_alloc_frame   = pmm_alloc_frame;
    SYS_TABLE->pmm_free_frame    = pmm_free_frame;
    SYS_TABLE->vmm_alloc_pages   = vmm_alloc_pages;
    SYS_TABLE->vmm_free_pages    = vmm_free_pages;
    SYS_TABLE->vmm_map_mmio      = vmm_map_mmio;
    SYS_TABLE->vmm_get_phys_addr = vmm_get_phys_addr;
    SYS_TABLE->kmalloc           = kmalloc;
    SYS_TABLE->kfree             = kfree;
    SYS_TABLE->mem_get_total_kb  = pmm_get_total_ram_kb;
    SYS_TABLE->mem_get_free_kb   = pmm_get_free_ram_kb;
    SYS_TABLE->sched_create_task  = sched_create_task;
    SYS_TABLE->sched_exit_current = sched_exit_current;
    SYS_TABLE->sched_get_task_info = sched_get_task_info;
    SYS_TABLE->sched_kill_task     = sched_kill_task;

    kprint("[OK] Memory Manager: ");
    kprint_uint(pmm_get_total_ram_kb() / 1024);
    kprint(" MB RAM detected.\n");
    SYS_TABLE->total_ram_mb = pmm_get_total_ram_kb() / 1024;

    // 3. Launch the HAL layer (GDT, IDT, Power)
    if (!exec_preloaded_module(0x00020000)) {
        kernel_bugcheck("HAL_INIT_FAILED", 0x00020000);
    }
    BOOT_PROGRESS(30);

    extern void isr_irq0_stub(void);
    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) cur_idtr;
    __asm__ __volatile__("sidt %0" : "=m"(cur_idtr));

    uint32_t irq0_addr = (uint32_t)isr_irq0_stub;
    uint16_t* idt32 = (uint16_t*)(cur_idtr.base + 32 * 8);
    idt32[0] = (uint16_t)(irq0_addr & 0xFFFF);
    idt32[1] = 0x08;
    idt32[2] = 0x8E00;
    idt32[3] = (uint16_t)((irq0_addr >> 16) & 0xFFFF);

    __asm__ __volatile__("sti");

    // 4. Launching the startup drivers (ATA + SATA + USB_EHCI -> KEYBOARD -> FAT32)
    exec_preloaded_module(0x00048000); // IDE (ATA.ADR)
    int sata_res = exec_preloaded_module(0x00038000); // SATA AHCI (SATA.ADR)
    (void)sata_res;

    int usb_res = 0;
    if (!SYS_TABLE->ata_read_sector) {
        usb_res = exec_preloaded_module(0x0004C000);
    }

    if (!SYS_TABLE->ata_read_sector) {
        kernel_bugcheck("DISK_DRIVER_FAILED", (uint32_t)usb_res);
    }

    BOOT_PROGRESS(40);
    // 1. Запускаем FAT32 (0x00030000) и монтируем том
    if (!exec_preloaded_module(0x00030000)) {
        kernel_bugcheck("FAT32_DRIVER_FAILED", 0x00030000);
    }
    if (SYS_TABLE->fs_init) {
        SYS_TABLE->fs_init(info->drive_num, info->fat_start, info->data_start);
    }
    BOOT_PROGRESS(50);

    __asm__ __volatile__("sti");
    kprint("[OK] Core drivers (HAL, ATA, FAT32) online.\n");

    // 5. Load dynamic drivers strictly from C:\AKRYLOS\CONFIG\DRIVERS.CFG
    char cfg_buf[1024];
    uint32_t cfg_size = 0;

    if (SYS_TABLE->fs_read_file &&
        SYS_TABLE->fs_read_file("C:\\AKRYLOS\\CONFIG\\DRIVERS.CFG", (uint8_t*)cfg_buf, 1023, &cfg_size) &&
        cfg_size > 0) {
        cfg_buf[cfg_size] = 0;

        uint32_t pos = 0;
        while (pos < cfg_size) {
            while (pos < cfg_size && (cfg_buf[pos] == ' ' || cfg_buf[pos] == '\t' ||
                   cfg_buf[pos] == '\r' || cfg_buf[pos] == '\n')) pos++;
            if (pos >= cfg_size) break;

            if (cfg_buf[pos] == '#' || cfg_buf[pos] == ';') {
                while (pos < cfg_size && cfg_buf[pos] != '\n') pos++;
                continue;
            }

            if (cfg_buf[pos] >= '0' && cfg_buf[pos] <= '9' &&
                (pos + 1 < cfg_size) && cfg_buf[pos + 1] == '=') {
                uint32_t slot = (uint32_t)(cfg_buf[pos] - '0');
                pos += 2;

                char path[64];
                uint32_t k = 0;
                while (pos < cfg_size && cfg_buf[pos] != '\r' && cfg_buf[pos] != '\n' &&
                       cfg_buf[pos] != '#' && cfg_buf[pos] != ';') {
                    if (k < 63) path[k++] = cfg_buf[pos];
                    pos++;
                }
                while (k > 0 && (path[k - 1] == ' ' || path[k - 1] == '\t')) k--;
                path[k] = 0;

                if (path[0]) {
                    uint32_t vaddr = DRV_SLOT_BASE + (slot * DRV_SLOT_STRIDE);
                    uint32_t entry = load_module_to_vaddr(path, vaddr, 0);
                    if (entry) {
                        ((int (*)(void))entry)();
                        BOOT_PROGRESS(55 + (slot + 1) * 3);
                    } else {
                        kprint("Fail drv: "); kprint(path); kprint("\n");
                    }
                }
            }

            while (pos < cfg_size && cfg_buf[pos] != '\n') pos++;
        }
        kprint("[OK] Extended drivers loaded from DRIVERS.CFG\n");
    } else {
        kernel_bugcheck("DRIVERS_CFG_MISSING", 0x00000001);
    }


kprint("[OK] Extended drivers mapped to virtual slots.\n");
// 6. Load the AKRNLIB.LBA library (0x18000000) and the SESMGR.KRN session manager (0x1C000000)
uint32_t lib_entry = load_module_to_vaddr("C:\\AKRYLOS\\AKRNLIB.LBA", AKRNLIB_VADDR, 0);
if (!lib_entry || !((int (*)(void))lib_entry)()) {
kernel_bugcheck("AKRNLIB_FAILED", AKRNLIB_VADDR);
}
BOOT_PROGRESS(92);

uint32_t ses_entry = load_module_to_vaddr("C:\\AKRYLOS\\SESMGR.KRN", SESMGR_VADDR, 0);
if (!ses_entry) {
kernel_bugcheck("SESMGR_FAILED", SESMGR_VADDR);
}
BOOT_PROGRESS(100);
// 7. Transfer control to the session manager (launch SHELL.PRG at 0x40000000)
((void (*)(void))ses_entry)();
kernel_bugcheck("SESMGR_EXITED", ses_entry);
}
