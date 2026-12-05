#include <stdint.h>

static inline void sys_clear(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(4) : "memory");
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static uint32_t seed = 0x1337BEEF;
static uint32_t next_rand(void) {
    seed = seed * 1664525 + 1013904223;
    return seed;
}

void prog_main(void) {
    volatile uint16_t* vga = (uint16_t*)0xB8000;
    uint8_t drops[80];

    for (int i = 0; i < 80; i++) {
        vga[i] = (' ' | (0x0A << 8));
        drops[i] = (uint8_t)(next_rand() % 25);
    }
    for (int i = 80; i < 80 * 25; i++) {
        vga[i] = (' ' | (0x0A << 8));
    }

    const char* banner = " [ AkrylOS Matrix - Press any key to exit ] ";
    for (int i = 0; banner[i]; i++) {
        vga[18 + i] = ((uint8_t)banner[i] | (0x2F << 8));
    }

    while (1) {
        if (inb(0x64) & 1) {
            uint8_t sc = inb(0x60);
            if (!(sc & 0x80)) {
                sys_clear();
                return;
            }
        }

        for (int x = 0; x < 80; x++) {
            uint8_t y = drops[x];
            if (y >= 1 && y < 25) {
                char ch = (char)('!' + (next_rand() % 93));
                vga[y * 80 + x] = ((uint8_t)ch | (0x0F << 8));
                if (y > 1) {
                    uint16_t prev = vga[(y - 1) * 80 + x];
                    vga[(y - 1) * 80 + x] = (prev & 0x00FF) | (0x0A << 8);
                }
                if (y > 6) {
                    uint16_t tail = vga[(y - 6) * 80 + x];
                    vga[(y - 6) * 80 + x] = (tail & 0x00FF) | (0x02 << 8);
                }
                if (y > 12) {
                    vga[(y - 12) * 80 + x] = (' ' | (0x00 << 8));
                }
            }
            drops[x] = (uint8_t)((y + 1) % 38);
        }

        for (volatile uint32_t d = 0; d < 1800000; d++) {
            __asm__ __volatile__("pause");
        }
    }
}
