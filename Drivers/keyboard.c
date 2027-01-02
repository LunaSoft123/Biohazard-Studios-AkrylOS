#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#define KBD_BUF_SIZE 128

static volatile char kbd_buffer[KBD_BUF_SIZE];
static volatile uint32_t kbd_head = 0;
static volatile uint32_t kbd_tail = 0;

static volatile uint8_t shift_down = 0;
static volatile uint8_t ctrl_down  = 0;
static volatile uint8_t alt_down   = 0;
static volatile uint8_t caps_lock  = 0;
static volatile uint8_t ext_prefix = 0;

static const char scancode_lower[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,   'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0,  '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0,  ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   '-', 0,   0,   0,   '+', 0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0
};

static const char scancode_upper[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,   'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,   '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0,  ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   '-', 0,   0,   0,   '+', 0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0
};

static void kbd_push(char c) {
    uint32_t next = (kbd_head + 1) % KBD_BUF_SIZE;
    if (next != kbd_tail) {
        kbd_buffer[kbd_head] = c;
        kbd_head = next;
    }
}

static void kbd_decode_scancode(uint8_t sc) {
    if (sc == 0xFA || sc == 0xFE || sc == 0xAA) return;

    if (sc == 0xE0) {
        ext_prefix = 1;
        return;
    }

    uint8_t released = (sc & 0x80) != 0;
    uint8_t code     = sc & 0x7F;

    if (ext_prefix) {
        ext_prefix = 0;
        if (!released) {
            if (code == 0x48) kbd_push((char)0x80);
            else if (code == 0x50) kbd_push((char)0x81);
            else if (code == 0x4B) kbd_push((char)0x82);
            else if (code == 0x4D) kbd_push((char)0x83);
            else if (code == 0x53 && ctrl_down && alt_down) kbd_push((char)0x84);
        }
        return;
    }

    if (code == 0x2A || code == 0x36) {
        shift_down = !released;
    } else if (code == 0x1D) {
        ctrl_down = !released;
    } else if (code == 0x38) {
        alt_down = !released;
    } else if (code == 0x3A && !released) {
        caps_lock = !caps_lock;
    } else if (!released) {
        if (ctrl_down && alt_down && code == 0x53) {
            kbd_push((char)0x84);
            return;
        }

        char ch = scancode_lower[code];
        if (ch >= 'a' && ch <= 'z') {
            if (shift_down ^ caps_lock) ch = scancode_upper[code];
        } else if (shift_down) {
            ch = scancode_upper[code];
        }

        if (ch != 0) kbd_push(ch);
    }
}

void kbd_irq_handler(void) {
    uint8_t status = inb(0x64);
    if (status & 0x01) {
        uint8_t data = inb(0x60);
        if (!(status & 0x20)) {
            kbd_decode_scancode(data);
        }
    }
    outb(0x20, 0x20);
}

__attribute__((naked)) void kbd_isr_stub(void) {
    __asm__ __volatile__(
        "pusha\n\t"
        "call _kbd_irq_handler\n\t"
        "popa\n\t"
        "iret\n\t"
    );
}

char drv_kbd_getchar(void) {
    while (1) {
        __asm__ __volatile__("cli");
        uint8_t status = inb(0x64);
        if (status & 0x01) {
            uint8_t data = inb(0x60);
            if (!(status & 0x20)) { // Filter out PS/2 mouse packages
                kbd_decode_scancode(data);
            }
        }
        if (kbd_head != kbd_tail) {
            char c = kbd_buffer[kbd_tail];
            kbd_tail = (kbd_tail + 1) % KBD_BUF_SIZE;
            __asm__ __volatile__("sti");
            return c;
        }
        __asm__ __volatile__("sti");
        __asm__ __volatile__("pause");
    }
}

char drv_kbd_poll(void) {
    __asm__ __volatile__("cli");
    uint8_t status = inb(0x64);
    if ((status & 0x01) && !(status & 0x20)) {
        uint8_t data = inb(0x60);
        kbd_decode_scancode(data);
    }
    char c = 0;
    if (kbd_head != kbd_tail) {
        c = kbd_buffer[kbd_tail];
        kbd_tail = (kbd_tail + 1) % KBD_BUF_SIZE;
    }
    __asm__ __volatile__("sti");
    return c;
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0;

    kbd_head = 0;
    kbd_tail = 0;
    shift_down = ctrl_down = alt_down = caps_lock = ext_prefix = 0;

    // Clear the 8042 controller buffer
    while (inb(0x64) & 0x01) {
        (void)inb(0x60);
    }

    // Register the IRQ1 handler (vector 0x21)
    struct {
        uint16_t limit;
        uint32_t base;
    } __attribute__((packed)) idtr;

    __asm__ __volatile__("sidt %0" : "=m"(idtr));

    struct {
        uint16_t base_lo;
        uint16_t sel;
        uint8_t  always0;
        uint8_t  flags;
        uint16_t base_hi;
    } __attribute__((packed)) *idt = (void*)idtr.base;

    uint32_t handler = (uint32_t)kbd_isr_stub;
    idt[0x21].base_lo = handler & 0xFFFF;
    idt[0x21].sel     = 0x08;
    idt[0x21].always0 = 0;
    idt[0x21].flags   = 0x8E;
    idt[0x21].base_hi = (handler >> 16) & 0xFFFF;

    // Unmask IRQ1 in PIC
    uint8_t mask = inb(0x21);
    outb(0x21, mask & ~0x02);

    SYS_TABLE->kbd_getchar = drv_kbd_getchar;
    SYS_TABLE->kbd_poll    = drv_kbd_poll;
    return 1;
}
