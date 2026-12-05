#include <stdint.h>

static inline int sys_exec(const char* path, uint32_t load_addr) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(7), "b"(path), "c"(load_addr) : "memory");
    return (int)ret;
}

static inline void sys_panic(const char* stop_code, uint32_t err_addr) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(8), "b"(stop_code), "c"(err_addr) : "memory");
}

void sesmgr_main(void) {
    // Без sys_clear() — сохраняем вывод ядра и счётчик загруженных драйверов
    int status = sys_exec("C:\\AKRYLOS\\SHELL.PRG", 0x00060000);

    if (status == 0) {
        sys_panic("SESMGR_SHELL_NOT_FOUND", 0x00060000);
    } else {
        sys_panic("SESMGR_SHELL_TERMINATED", 0x00060000);
    }
}
