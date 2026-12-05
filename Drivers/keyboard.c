#include <stdint.h>
#include "../Akrylkernel/systable.h"

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static uint8_t shift_pressed = 0;
static uint8_t caps_lock     = 0;

static const char kbd_us_lower[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' ', 0
};

static const char kbd_us_upper[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' ', 0
};

char drv_kbd_getchar(void) {
    while (1) {
        if (inb(0x64) & 1) {
            uint8_t sc = inb(0x60);

            if (sc == 0xE0) continue;

            if (sc & 0x80) {
                uint8_t released = sc & 0x7F;
                if (released == 0x2A || released == 0x36) {
                    shift_pressed = 0;
                }
                continue;
            }

            if (sc == 0x2A || sc == 0x36) {
                shift_pressed = 1;
                continue;
            }

            if (sc == 0x3A) {
                caps_lock = !caps_lock;
                continue;
            }

            char lower = kbd_us_lower[sc];
            if (lower == 0) continue;

            if (lower >= 'a' && lower <= 'z') {
                if (shift_pressed ^ caps_lock) {
                    return kbd_us_upper[sc];
                }
                return lower;
            }

            return shift_pressed ? kbd_us_upper[sc] : lower;
        }
        __asm__ __volatile__("pause");
    }
}


int driver_main(void) {
    shift_pressed = 0;
    caps_lock     = 0;
    SYS_TABLE->kbd_getchar = drv_kbd_getchar;
    return 1;
}
