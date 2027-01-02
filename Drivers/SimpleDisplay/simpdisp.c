#include "simpdisp.h"
#include "../../Akrylkernel/systable.h"
#include "../../Akrylkernel/hal/io.h"

#define VGA_MEM_BASE  ((volatile uint8_t*)0xA0000)
#define VGA_SEQ_INDEX 0x3C4
#define VGA_SEQ_DATA  0x3C5
#define VGA_GC_INDEX  0x3CE
#define VGA_GC_DATA   0x3CF

static int graphics_active = 0;

static const uint8_t g_80x25_text[] = {
    0x67,
    0x03, 0x00, 0x03, 0x00, 0x02,
    0x5F, 0x4F, 0x50, 0x82, 0x55, 0x81, 0xBF, 0x1F,
    0x00, 0x4F, 0x0D, 0x0E, 0x00, 0x00, 0x00, 0x50,
    0x9C, 0x0E, 0x8F, 0x28, 0x1F, 0x96, 0xB9, 0xA3, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0xFF,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x0C, 0x00, 0x0F, 0x08, 0x00
};

static void vga_write_regs(const uint8_t* regs) {
    outb(0x3C2, *regs++);
    for (uint8_t i = 0; i < 5; i++)  { outb(0x3C4, i); outb(0x3C5, *regs++); }
    outb(0x3D4, 0x11); outb(0x3D5, inb(0x3D5) & ~0x80);
    for (uint8_t i = 0; i < 25; i++) { outb(0x3D4, i); outb(0x3D5, *regs++); }
    for (uint8_t i = 0; i < 9; i++)  { outb(0x3CE, i); outb(0x3CF, *regs++); }
    for (uint8_t i = 0; i < 21; i++) { (void)inb(0x3DA); outb(0x3C0, i); outb(0x3C0, *regs++); }
    (void)inb(0x3DA); outb(0x3C0, 0x20);
}

int disp_set_graphics_mode(void) {
    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 1;
        SYS_TABLE->disp_w = 640;
        SYS_TABLE->disp_h = 480;
    }
    outb(VGA_SEQ_INDEX, 0x02); outb(VGA_SEQ_DATA, 0x0F);
    outb(VGA_GC_INDEX, 0x05);  outb(VGA_GC_DATA, 0x00);
    outb(VGA_GC_INDEX, 0x03);  outb(VGA_GC_DATA, 0x00);
    outb(VGA_GC_INDEX, 0x08);  outb(VGA_GC_DATA, 0xFF);
    graphics_active = 1;
    return 1;
}

void disp_set_text_mode(void) {
    vga_write_regs(g_80x25_text);
    graphics_active = 0;
    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 0;
    }
}

void disp_put_pixel(int x, int y, uint8_t color) {
    if (!graphics_active || x < 0 || x >= DISP_WIDTH || y < 0 || y >= DISP_HEIGHT) return;
    uint32_t offset = (uint32_t)(y * 80 + (x >> 3));
    uint8_t  mask   = (uint8_t)(0x80 >> (x & 7));

    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x02); // Write Mode 2
    outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, mask);
    volatile uint8_t dummy = VGA_MEM_BASE[offset];
    (void)dummy;
    VGA_MEM_BASE[offset] = color & 0x0F;
    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x00);
    outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, 0xFF);
}

void disp_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (!graphics_active || w <= 0 || h <= 0) return;

    int x1 = (x < 0) ? 0 : x;
    int y1 = (y < 0) ? 0 : y;
    int x2 = (x + w > DISP_WIDTH)  ? DISP_WIDTH  : (x + w);
    int y2 = (y + h > DISP_HEIGHT) ? DISP_HEIGHT : (y + h);
    if (x1 >= x2 || y1 >= y2) return;

    int b1 = x1 >> 3;
    int b2 = (x2 - 1) >> 3;
    uint8_t m1 = (uint8_t)(0xFF >> (x1 & 7));
    uint8_t m2 = (uint8_t)(0xFF << (7 - ((x2 - 1) & 7)));

    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x02); // Write Mode 2
    outb(VGA_SEQ_INDEX, 0x02); outb(VGA_SEQ_DATA, 0x0F);

    if (b1 == b2) {
        outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, m1 & m2);
        for (int py = y1; py < y2; py++) {
            uint32_t off = (uint32_t)(py * 80 + b1);
            volatile uint8_t tmp = VGA_MEM_BASE[off];
            (void)tmp;
            VGA_MEM_BASE[off] = color & 0x0F;
        }
    } else {
        int mid_start = b1 + 1;
        int mid_len   = b2 - mid_start;
        uint8_t  c    = color & 0x0F;
        uint32_t c32  = (uint32_t)c * 0x01010101U;

        // 1. Leftmost column (1 outb for the whole rectangle!)
        outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, m1);
        for (int py = y1; py < y2; py++) {
            uint32_t off = (uint32_t)(py * 80 + b1);
            volatile uint8_t tmp1 = VGA_MEM_BASE[off];
            (void)tmp1;
            VGA_MEM_BASE[off] = c;
        }

        // 2. Middle part of 32 pixels (uint32_t) per cycle (1 outb for the whole rectangle!)
        if (mid_len > 0) {
            outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, 0xFF);
            for (int py = y1; py < y2; py++) {
                volatile uint8_t* dst = &VGA_MEM_BASE[py * 80 + mid_start];
                int i = 0;
                while (i + 4 <= mid_len) {
                    *(volatile uint32_t*)(dst + i) = c32;
                    i += 4;
                }
                while (i < mid_len) {
                    dst[i++] = c;
                }
            }
        }

        // 3. Rightmost column (1 outb for the whole rectangle!)
        outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, m2);
        for (int py = y1; py < y2; py++) {
            uint32_t off = (uint32_t)(py * 80 + b2);
            volatile uint8_t tmp2 = VGA_MEM_BASE[off];
            (void)tmp2;
            VGA_MEM_BASE[off] = c;
        }
    }

    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x00);
    outb(VGA_GC_INDEX, 0x08); outb(VGA_GC_DATA, 0xFF);
}

void disp_clear(uint8_t color) {
    disp_fill_rect(0, 0, DISP_WIDTH, DISP_HEIGHT, color);
}

void disp_draw_rect(int x, int y, int w, int h, uint8_t color) {
    if (!graphics_active || w <= 0 || h <= 0) return;
    disp_fill_rect(x, y, w, 1, color);
    if (h > 1) disp_fill_rect(x, y + h - 1, w, 1, color);
    if (h > 2) {
        disp_fill_rect(x, y + 1, 1, h - 2, color);
        if (w > 1) disp_fill_rect(x + w - 1, y + 1, 1, h - 2, color);
    }
}

void disp_draw_glyph8(int x, int y, const uint8_t* glyph16, uint8_t color,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!graphics_active || !glyph16) return;
    if (clip_x1 < 0) clip_x1 = 0;
    if (clip_y1 < 0) clip_y1 = 0;
    if (clip_x2 > DISP_WIDTH)  clip_x2 = DISP_WIDTH;
    if (clip_y2 > DISP_HEIGHT) clip_y2 = DISP_HEIGHT;

    int x1 = (x < clip_x1) ? clip_x1 : x;
    int y1 = (y < clip_y1) ? clip_y1 : y;
    int x2 = (x + 8 > clip_x2) ? clip_x2 : (x + 8);
    int y2 = (y + 16 > clip_y2) ? clip_y2 : (y + 16);
    if (x1 >= x2 || y1 >= y2) return;

    int shift = x & 7;
    uint8_t clip_mask = (uint8_t)((0xFF >> (x1 - x)) & (0xFF << (8 - (x2 - x))));

    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x03); // Write Mode 3
    outb(VGA_GC_INDEX, 0x00); outb(VGA_GC_DATA, color & 0x0F);
    outb(VGA_GC_INDEX, 0x01); outb(VGA_GC_DATA, 0x0F);

    for (int py = y1; py < y2; py++) {
        uint8_t bits = glyph16[py - y] & clip_mask;
        if (!bits) continue;

        uint32_t off = (uint32_t)(py * 80 + (x >> 3));
        if (shift == 0) {
            volatile uint8_t tmp = VGA_MEM_BASE[off];
            (void)tmp;
            VGA_MEM_BASE[off] = bits;
        } else {
            uint8_t b_left  = (uint8_t)(bits >> shift);
            uint8_t b_right = (uint8_t)(bits << (8 - shift));
            if (b_left) {
                volatile uint8_t tmp1 = VGA_MEM_BASE[off];
                (void)tmp1;
                VGA_MEM_BASE[off] = b_left;
            }
            if (b_right) {
                volatile uint8_t tmp2 = VGA_MEM_BASE[off + 1];
                (void)tmp2;
                VGA_MEM_BASE[off + 1] = b_right;
            }
        }
    }

    outb(VGA_GC_INDEX, 0x05); outb(VGA_GC_DATA, 0x00);
    outb(VGA_GC_INDEX, 0x01); outb(VGA_GC_DATA, 0x00);
}

void disp_draw_bitmap16(int x, int y, const uint16_t* black_mask, const uint16_t* white_mask,
                        int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!graphics_active || !black_mask || !white_mask) return;
    if (clip_x1 < 0) clip_x1 = 0;
    if (clip_y1 < 0) clip_y1 = 0;
    if (clip_x2 > DISP_WIDTH)  clip_x2 = DISP_WIDTH;
    if (clip_y2 > DISP_HEIGHT) clip_y2 = DISP_HEIGHT;

    int x1 = (x < clip_x1) ? clip_x1 : x;
    int y1 = (y < clip_y1) ? clip_y1 : y;
    int x2 = (x + 16 > clip_x2) ? clip_x2 : (x + 16);
    int y2 = (y + 16 > clip_y2) ? clip_y2 : (y + 16);
    if (x1 >= x2 || y1 >= y2) return;

    for (int py = y1; py < y2; py++) {
        int r = py - y;
        uint16_t bm = black_mask[r];
        uint16_t wm = white_mask[r];
        if (!bm && !wm) continue;

        for (int px = x1; px < x2; px++) {
            uint16_t bit = (uint16_t)(0x8000 >> (px - x));
            if (wm & bit)      disp_put_pixel(px, py, 0x0F);
            else if (bm & bit) disp_put_pixel(px, py, 0x00);
        }
    }
}

int driver_main(void) {
    const char* name = "AkrylOS Simple Display Driver";
    int i = 0;
    while (name[i] && i < 31) {
        SYS_TABLE->disp_name[i] = name[i];
        i++;
    }
    SYS_TABLE->disp_name[i] = '\0';

    graphics_active = 0;
    SYS_TABLE->disp_set_graphics  = disp_set_graphics_mode;
    SYS_TABLE->disp_set_text      = disp_set_text_mode;
    SYS_TABLE->disp_clear         = disp_clear;
    SYS_TABLE->disp_put_pixel     = disp_put_pixel;
    SYS_TABLE->disp_fill_rect     = disp_fill_rect;
    SYS_TABLE->disp_draw_rect     = disp_draw_rect;
    SYS_TABLE->disp_draw_glyph8   = disp_draw_glyph8;
    SYS_TABLE->disp_draw_bitmap16 = disp_draw_bitmap16;
    SYS_TABLE->disp_w = 640;
    SYS_TABLE->disp_h = 480;
    return 1;
}
