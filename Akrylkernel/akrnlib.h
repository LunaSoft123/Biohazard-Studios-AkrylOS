#ifndef AKRNLIB_H
#define AKRNLIB_H

#include <stdint.h>
#include <stddef.h>

#define AKRNLIB_TABLE_ADDR 0x00000800
#define AKRNLIB_MAGIC      0x424C4B41 // "AKLB"

typedef struct {
    uint32_t magic;

    // Console and input-output
    void (*print)(const char* str);
    void (*putchar)(char c);
    char (*getchar)(void);
    void (*clear)(void);
    void (*print_int)(int32_t num);
    void (*print_uint)(uint32_t num);

    // Strings and memory
    int  (*strlen)(const char* s);
    int  (*strcmp)(const char* a, const char* b);
    int  (*str_eq_icase)(const char* a, const char* b);
    void (*memset)(void* dst, uint8_t val, uint32_t size);
    void (*memcpy)(void* dst, const void* src, uint32_t size);

    // Memory Management (Heap and RAM Statistics)
    void*    (*malloc)(size_t size);
    void     (*free)(void* ptr);
    uint32_t (*mem_total_kb)(void);
    uint32_t (*mem_free_kb)(void);

    // Processes and system
    int  (*exec)(const char* path, uint32_t load_addr);
    void (*reboot)(void);
    void (*shutdown)(void);

    // Disks and files
    char     (*get_drive)(void);
    int      (*set_drive)(char letter);
    uint32_t (*get_drives_mask)(void);
    int      (*list_entry)(const char* dir_path, uint32_t index, char* name13, uint8_t* attr, uint32_t* size);
    int      (*mkdir)(const char* path);
    int      (*write_file)(const char* path, const uint8_t* data, uint32_t size);
    int      (*read_file)(const char* path, uint8_t* out_buf, uint32_t max_size, uint32_t* out_size);
    int      (*delete_file)(const char* path);
    int      (*rename_file)(const char* old_path, const char* new_name);
    int      (*rmdir)(const char* path);

    // Time and CPU
    void     (*get_time)(uint8_t* hour, uint8_t* min, uint8_t* sec);
    void     (*get_date)(uint8_t* day, uint8_t* month, uint16_t* year);
    void     (*cpu_vendor)(char* out_vendor13);
    uint32_t (*cpu_features)(void);
    // Sound
    void (*speaker_enable)(int enabled);
    void (*beep)(uint32_t freq_hz, uint32_t delay_loops);

} AkrnLibTable;

#define AKRNLIB ((AkrnLibTable*)AKRNLIB_TABLE_ADDR)

#endif
