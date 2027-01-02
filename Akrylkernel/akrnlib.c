#include "akrnlib.h"
#include "systable.h"

static uint32_t k_gate1(uint32_t num, uint32_t arg1) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(num), "b"(arg1) : "memory");
    return ret;
}

static inline void k_gate0(uint32_t num) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(num) : "memory");
}

static void lib_print(const char* str) { k_gate1(3, (uint32_t)str); }
static void lib_putchar(char c)        { k_gate1(4, (uint32_t)c); }
static void lib_clear(void)            { k_gate0(5); }


static char lib_getchar(void) {
    return SYS_TABLE->kbd_getchar ? SYS_TABLE->kbd_getchar() : 0;
}

static void lib_reboot(void) {
    if (SYS_TABLE && SYS_TABLE->hal_reboot) {
        SYS_TABLE->hal_reboot();
    }
    __asm__ __volatile__("cli");
    while (1) __asm__ __volatile__("hlt");
}

static void lib_shutdown(void) {
    if (SYS_TABLE && SYS_TABLE->hal_shutdown) {
        SYS_TABLE->hal_shutdown();
    }
    __asm__ __volatile__("cli");
    while (1) __asm__ __volatile__("hlt");
}

static int lib_exec(const char* path, uint32_t arg) {
    (void)arg;
    if (SYS_TABLE->mod_load_exec) {
        return (int)SYS_TABLE->mod_load_exec(path);
    }
    return 0;
}

static void* lib_malloc(size_t size) {
    return SYS_TABLE->kmalloc ? SYS_TABLE->kmalloc(size) : 0;
}

static void lib_free(void* ptr) {
    if (SYS_TABLE->kfree) SYS_TABLE->kfree(ptr);
}

static uint32_t lib_mem_total_kb(void) {
    return SYS_TABLE->mem_get_total_kb ? SYS_TABLE->mem_get_total_kb() : 0;
}

static uint32_t lib_mem_free_kb(void) {
    return SYS_TABLE->mem_get_free_kb ? SYS_TABLE->mem_get_free_kb() : 0;
}

static char lib_get_drive(void) {
    return SYS_TABLE->fs_get_drive ? SYS_TABLE->fs_get_drive() : 'C';
}

static int lib_set_drive(char letter) {
    return SYS_TABLE->fs_set_drive ? SYS_TABLE->fs_set_drive(letter) : 0;
}

static uint32_t lib_get_drives_mask(void) {
    return SYS_TABLE->fs_get_drives_mask ? SYS_TABLE->fs_get_drives_mask() : 0;
}

static int lib_list_entry(const char* dir_path, uint32_t index, char* name13, uint8_t* attr, uint32_t* size) {
    return SYS_TABLE->fs_list_entry ? SYS_TABLE->fs_list_entry(dir_path, index, name13, attr, size) : 0;
}

static int lib_mkdir(const char* path) {
    return SYS_TABLE->fs_mkdir ? SYS_TABLE->fs_mkdir(path) : 0;
}

static int lib_rmdir(const char* path) {
    return SYS_TABLE->fs_rmdir ? SYS_TABLE->fs_rmdir(path) : 0;
}

static int lib_write_file(const char* path, const uint8_t* data, uint32_t size) {
    return SYS_TABLE->fs_write_file ? SYS_TABLE->fs_write_file(path, data, size) : 0;
}

static int lib_read_file(const char* path, uint8_t* out_buf, uint32_t max_size, uint32_t* out_size) {
    return SYS_TABLE->fs_read_file ? SYS_TABLE->fs_read_file(path, out_buf, max_size, out_size) : 0;
}

static int lib_delete_file(const char* path) {
    return SYS_TABLE->fs_delete_file ? SYS_TABLE->fs_delete_file(path) : 0;
}

static int lib_rename_file(const char* old_path, const char* new_name) {
    return SYS_TABLE->fs_rename_file ? SYS_TABLE->fs_rename_file(old_path, new_name) : 0;
}

static void lib_get_time(uint8_t* h, uint8_t* m, uint8_t* s) {
    if (SYS_TABLE->time_get) SYS_TABLE->time_get(h, m, s);
}

static void lib_get_date(uint8_t* d, uint8_t* mo, uint16_t* y) {
    if (SYS_TABLE->date_get) SYS_TABLE->date_get(d, mo, y);
}

static void lib_cpu_vendor(char* out13) {
    if (SYS_TABLE->cpu_get_vendor) SYS_TABLE->cpu_get_vendor(out13);
}

static uint32_t lib_cpu_features(void) {
    return SYS_TABLE->cpu_get_features ? SYS_TABLE->cpu_get_features() : 0;
}

static void lib_speaker_enable(int enabled) {
    if (SYS_TABLE->speaker_set_enabled) SYS_TABLE->speaker_set_enabled(enabled);
}

static void lib_beep(uint32_t freq_hz, uint32_t delay_loops) {
    if (SYS_TABLE->speaker_beep) SYS_TABLE->speaker_beep(freq_hz, delay_loops);
}

static void lib_print_uint(uint32_t num) {
    char buf[12];
    int i = 0;
    if (num == 0) { lib_putchar('0'); return; }
    while (num > 0) { buf[i++] = (char)('0' + (num % 10)); num /= 10; }
    while (i > 0) lib_putchar(buf[--i]);
}

static void lib_print_int(int32_t num) {
    if (num < 0) { lib_putchar('-'); num = -num; }
    lib_print_uint((uint32_t)num);
}

static int lib_strlen(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int lib_strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return *(const unsigned char*)a - *(const unsigned char*)b;
}

static char up_ch(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static int lib_str_eq_icase(const char* a, const char* b) {
    while (*a && *b) {
        if (up_ch(*a) != up_ch(*b)) return 0;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void lib_memset(void* dst, uint8_t val, uint32_t size) {
    uint8_t* p = (uint8_t*)dst;
    for (uint32_t i = 0; i < size; i++) p[i] = val;
}

static void lib_memcpy(void* dst, const void* src, uint32_t size) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < size; i++) d[i] = s[i];
}

int lib_init(void) {
    AKRNLIB->magic           = AKRNLIB_MAGIC;
    AKRNLIB->print           = lib_print;
    AKRNLIB->putchar         = lib_putchar;
    AKRNLIB->getchar         = lib_getchar;
    AKRNLIB->clear           = lib_clear;
    AKRNLIB->print_int       = lib_print_int;
    AKRNLIB->print_uint      = lib_print_uint;
    AKRNLIB->malloc       = lib_malloc;
    AKRNLIB->free         = lib_free;
    AKRNLIB->mem_total_kb = lib_mem_total_kb;
    AKRNLIB->mem_free_kb  = lib_mem_free_kb;
    AKRNLIB->strlen          = lib_strlen;
    AKRNLIB->strcmp          = lib_strcmp;
    AKRNLIB->str_eq_icase    = lib_str_eq_icase;
    AKRNLIB->memset          = lib_memset;
    AKRNLIB->memcpy          = lib_memcpy;
    AKRNLIB->exec            = lib_exec;
    AKRNLIB->reboot          = lib_reboot;
    AKRNLIB->shutdown        = lib_shutdown;
    AKRNLIB->get_drive       = lib_get_drive;
    AKRNLIB->set_drive       = lib_set_drive;
    AKRNLIB->get_drives_mask = lib_get_drives_mask;
    AKRNLIB->list_entry      = lib_list_entry;
    AKRNLIB->mkdir           = lib_mkdir;
    AKRNLIB->write_file      = lib_write_file;
    AKRNLIB->read_file       = lib_read_file;
    AKRNLIB->delete_file     = lib_delete_file;
    AKRNLIB->rmdir           = lib_rmdir;
    AKRNLIB->rename_file     = lib_rename_file;
    AKRNLIB->get_time        = lib_get_time;
    AKRNLIB->get_date        = lib_get_date;
    AKRNLIB->cpu_vendor      = lib_cpu_vendor;
    AKRNLIB->cpu_features    = lib_cpu_features;
    AKRNLIB->speaker_enable  = lib_speaker_enable;
    AKRNLIB->beep            = lib_beep;
    return 1;
}
