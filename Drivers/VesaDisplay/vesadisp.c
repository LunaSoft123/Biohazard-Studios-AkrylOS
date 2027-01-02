#include "vesadisp.h"
#include "../../Akrylkernel/systable.h"

#define VBE_DISPI_IOPORT_INDEX 0x01CE
#define VBE_DISPI_IOPORT_DATA  0x01CF

#define VBE_DISPI_INDEX_ID          0x0
#define VBE_DISPI_INDEX_XRES        0x1
#define VBE_DISPI_INDEX_YRES        0x2
#define VBE_DISPI_INDEX_BPP         0x3
#define VBE_DISPI_INDEX_ENABLE      0x4
#define VBE_DISPI_INDEX_VIRT_WIDTH  0x6
#define VBE_DISPI_INDEX_VIRT_HEIGHT 0x7
#define VBE_DISPI_INDEX_X_OFFSET    0x8
#define VBE_DISPI_INDEX_Y_OFFSET    0x9

#define VBE_DISPI_DISABLED    0x00
#define VBE_DISPI_ENABLED     0x01
#define VBE_DISPI_LFB_ENABLED 0x40

static volatile uint32_t* lfb_ptr         = 0;
static uint32_t           lfb_phys_addr   = 0;
static int                graphics_active = 0;
static int                is_bochs_vbe    = 0;
static uint32_t           cur_width       = VESA_DEF_WIDTH;
static uint32_t           cur_height      = VESA_DEF_HEIGHT;

static const uint32_t vga_palette32[16] = {
    0x00000000, // 0: Black
    0x000000AA, // 1: Blue
    0x0000AA00, // 2: Green
    0x0000AAAA, // 3: Cyan (Desktop Teal)
    0x00AA0000, // 4: Red
    0x00AA00AA, // 5: Magenta
    0x00AA5500, // 6: Brown
    0x00AAAAAA, // 7: Light Gray
    0x00555555, // 8: Dark Gray
    0x005555FF, // 9: Light Blue
    0x0055FF55, // 10: Light Green
    0x0055FFFF, // 11: Light Cyan
    0x00FF5555, // 12: Light Red
    0x00FF55FF, // 13: Light Magenta
    0x00FFFF55, // 14: Yellow
    0x00FFFFFF  // 15: White
};

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ __volatile__("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ __volatile__("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outl(uint16_t port, uint32_t val) {
    __asm__ __volatile__("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ __volatile__("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static void vbe_write(uint16_t index, uint16_t value) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    outw(VBE_DISPI_IOPORT_DATA, value);
}

static uint16_t vbe_read(uint16_t index) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    return inw(VBE_DISPI_IOPORT_DATA);
}

static uint32_t pci_read_dword(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                    ((uint32_t)func << 8) | (offset & 0xFC);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

static uint32_t detect_vbe_lfb_phys(void) {
    for (uint8_t bus = 0; bus < 8; bus++) {
        for (uint8_t dev = 0; dev < 32; dev++) {
            uint32_t id = pci_read_dword(bus, dev, 0, 0x00);
            if (id == 0xFFFFFFFF || id == 0x00000000) continue;
            uint32_t class_rev = pci_read_dword(bus, dev, 0, 0x08);
            uint8_t base_class = (uint8_t)(class_rev >> 24);
            if (base_class == 0x03) {
                for (uint8_t bar = 0; bar < 6; bar++) {
                    uint32_t bar_val = pci_read_dword(bus, dev, 0, (uint8_t)(0x10 + bar * 4));
                    if ((bar_val & 0x01) == 0 && (bar_val & 0xFFFFFFF0) >= 0x10000000) {
                        return bar_val & 0xFFFFFFF0;
                    }
                }
            }
        }
    }
    return 0xFD000000;
}

static void format_vesa_name(char* dst, uint32_t w, uint32_t h) {
    const char* pfx = "VESA ";
    int pos = 0;
    while (pfx[pos]) { dst[pos] = pfx[pos]; pos++; }

    char num[12];
    int n = 0;
    uint32_t v = w;
    do { num[n++] = (char)('0' + (v % 10)); v /= 10; } while (v > 0);
    while (n > 0) dst[pos++] = num[--n];

    dst[pos++] = 'x';

    v = h;
    do { num[n++] = (char)('0' + (v % 10)); v /= 10; } while (v > 0);
    while (n > 0) dst[pos++] = num[--n];

    const char* sfx = "x32";
    for (int i = 0; sfx[i] && pos < 31; i++) dst[pos++] = sfx[i];
    dst[pos] = '\0';
}

void vesa_set_text_mode(void) {
    if (is_bochs_vbe) {
        vbe_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
    }
    graphics_active = 0;
    lfb_ptr = 0;
    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 0;
    }
}

static inline int vesa_is_ready(void) {
    if (!graphics_active || !lfb_ptr) return 0;
    if (SYS_TABLE && SYS_TABLE->bootdisp_disabled == 0) {
        vesa_set_text_mode();
        return 0;
    }
    return 1;
}

int vesa_set_resolution(uint32_t width, uint32_t height) {
    if (width < 640 || height < 480) return 0;

    uint16_t vbe_id = vbe_read(VBE_DISPI_INDEX_ID);
    if ((vbe_id & 0xFFF0) != 0xB0C0) {
        is_bochs_vbe = 0;
        return 0; // No Bochs/QEMU VBE - pass control to simpdisp.adr
    }
    is_bochs_vbe = 1;

    cur_width  = width;
    cur_height = height;

    if (!lfb_phys_addr) {
        lfb_phys_addr = detect_vbe_lfb_phys();
    }

    uint32_t fb_bytes = cur_width * cur_height * 4;
    if (SYS_TABLE && SYS_TABLE->vmm_map_mmio) {
        SYS_TABLE->vmm_map_mmio(lfb_phys_addr, fb_bytes);
    }

    lfb_ptr = (volatile uint32_t*)lfb_phys_addr;

    vbe_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
    vbe_write(VBE_DISPI_INDEX_XRES, (uint16_t)cur_width);
    vbe_write(VBE_DISPI_INDEX_YRES, (uint16_t)cur_height);
    vbe_write(VBE_DISPI_INDEX_BPP, VESA_BPP);
    vbe_write(VBE_DISPI_INDEX_VIRT_WIDTH, (uint16_t)cur_width);
    vbe_write(VBE_DISPI_INDEX_VIRT_HEIGHT, (uint16_t)cur_height);
    vbe_write(VBE_DISPI_INDEX_X_OFFSET, 0);
    vbe_write(VBE_DISPI_INDEX_Y_OFFSET, 0);
    vbe_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_ENABLED | VBE_DISPI_LFB_ENABLED);

    if (SYS_TABLE) {
        SYS_TABLE->bootdisp_disabled = 1;
        SYS_TABLE->disp_w = cur_width;
        SYS_TABLE->disp_h = cur_height;
        format_vesa_name(SYS_TABLE->disp_name, cur_width, cur_height);
    }

    graphics_active = 1;
    vesa_clear(VESA_COL_CYAN);
    return 1;
}

int vesa_set_graphics_mode(void) {
    uint32_t target_w = cur_width;
    uint32_t target_h = cur_height;
    if (SYS_TABLE && SYS_TABLE->disp_w >= 640 && SYS_TABLE->disp_h >= 480) {
        target_w = SYS_TABLE->disp_w;
        target_h = SYS_TABLE->disp_h;
    }
    return vesa_set_resolution(target_w, target_h);
}

void vesa_clear(uint8_t color) {
    if (!vesa_is_ready()) return;
    uint32_t rgb = vga_palette32[color & 0x0F];
    uint32_t total = cur_width * cur_height;
    for (uint32_t i = 0; i < total; i++) {
        lfb_ptr[i] = rgb;
    }
}

void vesa_put_pixel(int x, int y, uint8_t color) {
    if (!vesa_is_ready()) return;
    if ((uint32_t)x >= cur_width || (uint32_t)y >= cur_height) return;
    lfb_ptr[(uint32_t)y * cur_width + (uint32_t)x] = vga_palette32[color & 0x0F];
}

void vesa_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (!vesa_is_ready()) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)cur_width)  w = (int)cur_width  - x;
    if (y + h > (int)cur_height) h = (int)cur_height - y;
    if (w <= 0 || h <= 0) return;

    uint32_t rgb = vga_palette32[color & 0x0F];
    for (int py = y; py < y + h; py++) {
        volatile uint32_t* row = &lfb_ptr[(uint32_t)py * cur_width + (uint32_t)x];
        for (int px = 0; px < w; px++) {
            row[px] = rgb;
        }
    }
}

void vesa_draw_rect(int x, int y, int w, int h, uint8_t color) {
    if (w <= 0 || h <= 0) return;
    vesa_fill_rect(x, y, w, 1, color);
    vesa_fill_rect(x, y + h - 1, w, 1, color);
    vesa_fill_rect(x, y, 1, h, color);
    vesa_fill_rect(x + w - 1, y, 1, h, color);
}

void vesa_draw_glyph8(int x, int y, const uint8_t* glyph16, uint8_t color,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!vesa_is_ready() || !glyph16) return;
    uint32_t rgb = vga_palette32[color & 0x0F];

    for (int py = 0; py < 16; py++) {
        int dy = y + py;
        if (dy < clip_y1 || dy >= clip_y2 || dy < 0 || dy >= (int)cur_height) continue;
        uint8_t bits = glyph16[py];
        if (!bits) continue;

        volatile uint32_t* row = &lfb_ptr[(uint32_t)dy * cur_width];
        for (int px = 0; px < 8; px++) {
            if (bits & (0x80 >> px)) {
                int dx = x + px;
                if (dx >= clip_x1 && dx < clip_x2 && dx >= 0 && dx < (int)cur_width) {
                    row[dx] = rgb;
                }
            }
        }
    }
}

void vesa_draw_bitmap16(int x, int y, const uint16_t* black_mask, const uint16_t* white_mask,
                        int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!vesa_is_ready()) return;
    uint32_t c_black = vga_palette32[VESA_COL_BLACK];
    uint32_t c_white = vga_palette32[VESA_COL_WHITE];

    for (int py = 0; py < 16; py++) {
        int dy = y + py;
        if (dy < clip_y1 || dy >= clip_y2 || dy < 0 || dy >= (int)cur_height) continue;
        uint16_t bm = black_mask ? black_mask[py] : 0;
        uint16_t wm = white_mask ? white_mask[py] : 0;
        if (!bm && !wm) continue;

        volatile uint32_t* row = &lfb_ptr[(uint32_t)dy * cur_width];
        for (int px = 0; px < 16; px++) {
            int dx = x + px;
            if (dx < clip_x1 || dx >= clip_x2 || dx < 0 || dx >= (int)cur_width) continue;
            uint16_t bit = (uint16_t)(0x8000 >> px);
            if (wm & bit) {
                row[dx] = c_white;
            } else if (bm & bit) {
                row[dx] = c_black;
            }
        }
    }
}

void vesa_blit_canvas(int dst_x, int dst_y, int w, int h, const uint8_t* src,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!vesa_is_ready() || !src || w <= 0 || h <= 0) return;

    for (int sy = 0; sy < h; sy++) {
        int dy = dst_y + sy;
        if (dy < clip_y1 || dy >= clip_y2 || dy < 0 || dy >= (int)cur_height) continue;
        const uint8_t* srow = &src[sy * w];
        volatile uint32_t* drow = &lfb_ptr[(uint32_t)dy * cur_width];
        for (int sx = 0; sx < w; sx++) {
int dx = dst_x + sx;
if (dx >= clip_x1 && dx < clip_x2 && dx >= 0 && dx < (int)cur_width) {
drow[dx] = vga_palette32[srow[sx] & 0x0F];
}
}
}
}
int driver_main(void) {
graphics_active = 0;
lfb_ptr         = 0;
lfb_phys_addr   = 0;
is_bochs_vbe    = 0;
SYS_TABLE->disp_set_graphics = vesa_set_graphics_mode;
SYS_TABLE->disp_set_text     = vesa_set_text_mode;
SYS_TABLE->disp_clear        = vesa_clear;
SYS_TABLE->disp_put_pixel    = vesa_put_pixel;
SYS_TABLE->disp_fill_rect    = vesa_fill_rect;
SYS_TABLE->disp_draw_rect    = vesa_draw_rect;
SYS_TABLE->disp_draw_glyph8  = vesa_draw_glyph8;
SYS_TABLE->disp_draw_bitmap16 = vesa_draw_bitmap16;
SYS_TABLE->disp_blit_canvas  = vesa_blit_canvas;
SYS_TABLE->disp_w            = cur_width;
SYS_TABLE->disp_h            = cur_height;
return 1;
}
