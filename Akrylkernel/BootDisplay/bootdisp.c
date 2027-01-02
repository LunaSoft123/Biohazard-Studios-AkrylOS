#include <stdint.h>
#include "../systable.h"
#include "bootfont.h"
#include "bootdisp.h"

#define VGA_MEM ((volatile uint8_t*)0xA0000)
#define COLS 80
#define ROWS 30

static int cur_col = 0;
static int cur_row = 0;
static uint8_t current_bg = 0x01;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static const uint8_t vga_mode12_regs[] = {
    0xE3,
    0x03, 0x01, 0x0F, 0x00, 0x06,
    0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0x0B, 0x3E,
    0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xEA, 0x0C, 0xDF, 0x28, 0x00, 0xE7, 0x04, 0xE3, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x01, 0x00, 0x0F, 0x00, 0x00
};

static void vga_set_mode12(void) {
    const uint8_t* p = vga_mode12_regs;
    outb(0x3C2, *p++);

    for (uint8_t i = 0; i < 5; i++) {
        outb(0x3C4, i);
        outb(0x3C5, *p++);
    }

    outb(0x3D4, 0x03); outb(0x3D5, inb(0x3D5) | 0x80);
    outb(0x3D4, 0x11); outb(0x3D5, inb(0x3D5) & ~0x80);
    for (uint8_t i = 0; i < 25; i++) {
        outb(0x3D4, i);
        outb(0x3D5, *p++);
    }

    for (uint8_t i = 0; i < 9; i++) {
        outb(0x3CE, i);
        outb(0x3CF, *p++);
    }

    for (uint8_t i = 0; i < 21; i++) {
        (void)inb(0x3DA);
        outb(0x3C0, i);
        outb(0x3C0, *p++);
    }
    (void)inb(0x3DA);
    outb(0x3C0, 0x20);
}

static void put_pixel(int x, int y, uint8_t color) {
    if ((uint32_t)x >= 640 || (uint32_t)y >= 480) return;
    uint32_t offset = (uint32_t)y * 80 + ((uint32_t)x >> 3);
    uint8_t mask = 0x80 >> (x & 7);

    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);
    outb(0x3CE, 0x08); outb(0x3CF, mask);
    outb(0x3CE, 0x05); outb(0x3CF, 0x02);

    volatile uint8_t dummy = VGA_MEM[offset];
    (void)dummy;
    VGA_MEM[offset] = color;

    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
}

static void draw_char_cell(int col, int row, char c, uint8_t fg, uint8_t bg) {
    uint8_t idx = (uint8_t)c;
    if (idx < 32 || idx > 127) idx = '?';
    const uint8_t* glyph = boot_font_8x16[idx - 32];

    int px = col * 8;
    int py = row * 16;
    for (int y = 0; y < 16; y++) {
        uint8_t bits = glyph[y];
        for (int x = 0; x < 8; x++) {
            put_pixel(px + x, py + y, (bits & (0x80 >> x)) ? fg : bg);
        }
    }
}

static void scroll_up(void) {
    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
    outb(0x3CE, 0x05); outb(0x3CF, 0x01);

    for (uint32_t i = 0; i < 80 * 464; i++) {
        VGA_MEM[i] = VGA_MEM[i + 80 * 16];
    }

    outb(0x3CE, 0x05); outb(0x3CF, 0x02);
    for (uint32_t i = 80 * 464; i < 80 * 480; i++) {
        volatile uint8_t dummy = VGA_MEM[i];
        (void)dummy;
        VGA_MEM[i] = current_bg;
    }

    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
    cur_row = ROWS - 1;
}

void bootdisp_clear(uint8_t bg_color) {
    if (SYS_TABLE && SYS_TABLE->bootdisp_disabled) return;
    current_bg = bg_color & 0x0F;

    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
    outb(0x3CE, 0x05); outb(0x3CF, 0x02);

    for (uint32_t i = 0; i < 80 * 480; i++) {
        volatile uint8_t dummy = VGA_MEM[i];
        (void)dummy;
        VGA_MEM[i] = current_bg;
    }

    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
    cur_col = 0;
    cur_row = 0;
}

void bootdisp_init(uint8_t bg_color) {
    if (SYS_TABLE) SYS_TABLE->bootdisp_disabled = 0;
    vga_set_mode12();
    bootdisp_clear(bg_color);
}

void bootdisp_set_cursor(int col, int row) {
    cur_col = col;
    cur_row = row;
}

static void bootdisp_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (w <= 0 || h <= 0) return;
    int x2 = x + w;
    int y2 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > 640) x2 = 640;
    if (y2 > 480) y2 = 480;
    if (x >= x2 || y >= y2) return;

    uint8_t c = color & 0x0F;
    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);
    outb(0x3CE, 0x05); outb(0x3CF, 0x02);

    for (int py = y; py < y2; py++) {
        int b1 = x >> 3;
        int b2 = (x2 - 1) >> 3;
        uint32_t row_off = (uint32_t)py * 80;

        if (b1 == b2) {
            uint8_t mask = (uint8_t)((0xFF >> (x & 7)) & (0xFF << (7 - ((x2 - 1) & 7))));
            outb(0x3CE, 0x08); outb(0x3CF, mask);
            volatile uint8_t dummy = VGA_MEM[row_off + b1];
            (void)dummy;
            VGA_MEM[row_off + b1] = c;
        } else {
            uint8_t m_left = (uint8_t)(0xFF >> (x & 7));
            outb(0x3CE, 0x08); outb(0x3CF, m_left);
            volatile uint8_t dummy = VGA_MEM[row_off + b1];
            (void)dummy;
            VGA_MEM[row_off + b1] = c;

            if (b2 - b1 > 1) {
                outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
                for (int b = b1 + 1; b < b2; b++) {
                    VGA_MEM[row_off + b] = c;
                }
            }

            uint8_t m_right = (uint8_t)(0xFF << (7 - ((x2 - 1) & 7)));
            outb(0x3CE, 0x08); outb(0x3CF, m_right);
            dummy = VGA_MEM[row_off + b2];
            (void)dummy;
            VGA_MEM[row_off + b2] = c;
        }
    }

    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
}

void bootdisp_print(const char* str, uint8_t color) {
    if (SYS_TABLE && SYS_TABLE->bootdisp_disabled) return;
    if (!str) return;
    uint8_t fg = color & 0x0F;
    if (fg == current_bg) fg = 0x0F;

    if (cur_col < 0 || cur_col >= COLS) cur_col = 0;
    if (cur_row < 0 || cur_row >= ROWS) cur_row = 0;

    while (*str) {
        char c = *str++;

        if (c == '\n') {
            cur_col = 0;
            cur_row++;
        } else if (c == '\r') {
            cur_col = 0;
        } else if (c == '\b') {
            if (cur_col > 0) {
                cur_col--;
            } else if (cur_row > 0) {
                cur_row--;
                cur_col = COLS - 1;
            }
            draw_char_cell(cur_col, cur_row, ' ', fg, current_bg);
        } else if (c == '\t') {
            int spaces = 4 - (cur_col & 3);
            for (int s = 0; s < spaces; s++) {
                draw_char_cell(cur_col, cur_row, ' ', fg, current_bg);
                cur_col++;
                if (cur_col >= COLS) {
                    cur_col = 0;
                    cur_row++;
                    break;
                }
            }
        } else {
            draw_char_cell(cur_col, cur_row, c, fg, current_bg);
            cur_col++;
            if (cur_col >= COLS) {
                cur_col = 0;
                cur_row++;
            }
        }

        if (cur_row >= ROWS) {
            scroll_up();
        }
    }
}

static void bootdisp_reset_vga_planes(void) {
    outb(0x3C4, 0x02); outb(0x3C5, 0x0F); // All 4 planes for writing
    outb(0x3CE, 0x05); outb(0x3CF, 0x00); // Write Mode 0
    outb(0x3CE, 0x03); outb(0x3CF, 0x00); // No logical operations
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF); // Full bit mask
}

void bootdisp_text_init(void) {
    if (SYS_TABLE) SYS_TABLE->bootdisp_disabled = 0;
    bootdisp_reset_vga_planes();
    bootdisp_clear(0x00);
}

static void bd_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 640) w = 640 - x;
    if (y + h > 480) h = 480 - y;
    if (w <= 0 || h <= 0) return;

    volatile uint8_t* vga = (volatile uint8_t*)0xA0000;
    int b1 = x >> 3;
    int b2 = (x + w - 1) >> 3;
    uint8_t m1 = (uint8_t)(0xFF >> (x & 7));
    uint8_t m2 = (uint8_t)(0xFF << (7 - ((x + w - 1) & 7)));
    uint8_t c  = color & 0x0F;

    outb(0x3CE, 0x05); outb(0x3CF, 0x02);
    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);

    if (b1 == b2) {
        outb(0x3CE, 0x08); outb(0x3CF, m1 & m2);
        for (int py = y; py < y + h; py++) {
            uint32_t off = (uint32_t)(py * 80 + b1);
            volatile uint8_t t = vga[off]; (void)t;
            vga[off] = c;
        }
    } else {
        for (int py = y; py < y + h; py++) {
            uint32_t row = (uint32_t)(py * 80);
            outb(0x3CE, 0x08); outb(0x3CF, m1);
            volatile uint8_t t1 = vga[row + b1]; (void)t1;
            vga[row + b1] = c;

            outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
            for (int bx = b1 + 1; bx < b2; bx++) vga[row + bx] = c;

            outb(0x3CE, 0x08); outb(0x3CF, m2);
            volatile uint8_t t2 = vga[row + b2]; (void)t2;
            vga[row + b2] = c;
        }
    }

    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
}

static void bd_draw_bevel(int x, int y, int w, int h, int sunken) {
    uint8_t tl = sunken ? 0x08 : 0x0F;
    uint8_t br = sunken ? 0x0F : 0x08;
    bd_fill_rect(x, y, w, 1, tl);
    bd_fill_rect(x, y, 1, h, tl);
    bd_fill_rect(x, y + h - 1, w, 1, br);
    bd_fill_rect(x + w - 1, y, 1, h, br);
}

static void bd_draw_str(int x, int y, const char* s, uint8_t color) {
    if (!s) return;
    int cx = x;
    while (*s) {
        uint8_t ch = (uint8_t)(*s++);
        if (ch < 32 || ch > 127) ch = '?';
        const uint8_t* glyph = boot_font_8x16[ch - 32];
        for (int py = 0; py < 16; py++) {
            uint8_t bits = glyph[py];
            if (!bits) continue;
            for (int px = 0; px < 8; px++) {
                if (bits & (0x80 >> px)) {
                    bd_fill_rect(cx + px, y + py, 1, 1, color);
                }
            }
        }
        cx += 8;
    }
}

void bootdisp_loadscr_init(void) {
    if (SYS_TABLE) SYS_TABLE->bootdisp_disabled = 0;
    bootdisp_reset_vga_planes();

    bd_fill_rect(0, 0, 640, 480, 0x00);

    int wx = 130, wy = 172, ww = 380, wh = 136;
    bd_fill_rect(wx, wy, ww, wh, 0x07);
    bd_draw_bevel(wx, wy, ww, wh, 0);

    bd_fill_rect(wx + 3, wy + 3, ww - 6, 20, 0x01);
    bd_draw_str(wx + 10, wy + 5, "AkrylOS Startup", 0x0F);

    bd_draw_str(wx + 102, wy + 44, "AkrylOS is starting...", 0x00);

    int px = wx + 30, py = wy + 78, pw = 320, ph = 24;
    bd_fill_rect(px, py, pw, ph, 0x07);
    bd_draw_bevel(px, py, pw, ph, 1);
    bd_fill_rect(px + 1, py + 1, pw - 2, 1, 0x00);
    bd_fill_rect(px + 1, py + 1, 1, ph - 2, 0x00);
}

void bootdisp_loadscr_progress(int percent, const char* status) {
    (void)status;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    if (SYS_TABLE) SYS_TABLE->bootdisp_disabled = 0;

    int inner_x = 163, inner_y = 253, inner_w = 314, inner_h = 19;
    int fill_w = (inner_w * percent) / 100;

    bd_fill_rect(inner_x, inner_y, inner_w, inner_h, 0x07);

    const int block_w = 8;
    const int block_step = 10;

    for (int offset = 0; offset < fill_w; offset += block_step) {
        int seg_w = block_w;
        if (offset + seg_w > fill_w) {
            seg_w = fill_w - offset;
        }
        if (seg_w > 0) {
            bd_fill_rect(inner_x + offset, inner_y, seg_w, inner_h, 0x01);
        }
    }

    if (SYS_TABLE) SYS_TABLE->bootdisp_disabled = 1;
}

static void bootdisp_init_screen(uint8_t bg_color) {
    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 0;
    }

    outb(0x3C4, 0x02); outb(0x3C5, 0x0F);
    outb(0x3CE, 0x05); outb(0x3CF, 0x00);
    outb(0x3CE, 0x03); outb(0x3CF, 0x00);
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);

    bootdisp_clear(bg_color);
}

void bootdisp_bugcheck_init(void) {
    bootdisp_init_screen(0x01);
}

int bootdisp_main(void) {
    bootdisp_init(0x01);
    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 0;
        SYS_TABLE->bootdisp_clear    = bootdisp_clear;
        SYS_TABLE->bootdisp_print    = bootdisp_print;

        SYS_TABLE->bootdisp_text_init     = bootdisp_text_init;
        SYS_TABLE->bootdisp_loadscr_init  = bootdisp_loadscr_init;
        SYS_TABLE->bootdisp_bugcheck_init = bootdisp_bugcheck_init;
        SYS_TABLE->bootdisp_loadscr_progress = bootdisp_loadscr_progress;
    }
    return 1;
}
