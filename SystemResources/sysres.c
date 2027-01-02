#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "sysres.h"

#define EMBED_BMP(sym, path) \
    extern const uint8_t sym##_start[]; \
    extern const uint8_t sym##_end[]; \
    __asm__( \
        ".section .rodata\n" \
        ".balign 4\n" \
        "_" #sym "_start:\n" \
        ".incbin \"" path "\"\n" \
        "_" #sym "_end:\n" \
        ".text\n" \
    )

EMBED_BMP(bmp_akr,    "SystemResources/Icons/akr.bmp");
EMBED_BMP(bmp_dsk,    "SystemResources/Icons/dsk.bmp");
EMBED_BMP(bmp_file,   "SystemResources/Icons/file.bmp");
EMBED_BMP(bmp_hdd,    "SystemResources/Icons/hdd.bmp");
EMBED_BMP(bmp_lba,    "SystemResources/Icons/lba.bmp");
EMBED_BMP(bmp_lgo,    "SystemResources/Icons/lgo.bmp");
EMBED_BMP(bmp_prg,    "SystemResources/Icons/prg.bmp");
EMBED_BMP(bmp_text,   "SystemResources/Icons/text.bmp");
EMBED_BMP(bmp_uni,    "SystemResources/Icons/uni.bmp");

EMBED_BMP(bmp_stp,    "SystemResources/Dialog/stp.bmp");
EMBED_BMP(bmp_wht,    "SystemResources/Dialog/wht.bmp");
EMBED_BMP(bmp_wrn,    "SystemResources/Dialog/wrn.bmp");

EMBED_BMP(bmp_cursor, "SystemResources/Cursor/cursor.bmp");
EMBED_BMP(bmp_click,  "SystemResources/Cursor/click.bmp");
EMBED_BMP(bmp_wait,   "SystemResources/Cursor/wait.bmp");

typedef struct {
    const uint8_t* start;
    const uint8_t* end;
} EmbeddedBmp;

static const EmbeddedBmp g_embedded[SYS_RES_COUNT] = {
    [SYS_ICON_NONE] = { 0, 0 },
    [SYS_ICON_AKR]  = { bmp_akr_start,    bmp_akr_end    },
    [SYS_ICON_DSK]  = { bmp_dsk_start,    bmp_dsk_end    },
    [SYS_ICON_FILE] = { bmp_file_start,   bmp_file_end   },
    [SYS_ICON_HDD]  = { bmp_hdd_start,    bmp_hdd_end    },
    [SYS_ICON_LBA]  = { bmp_lba_start,    bmp_lba_end    },
    [SYS_ICON_LGO]  = { bmp_lgo_start,    bmp_lgo_end    },
    [SYS_ICON_PRG]  = { bmp_prg_start,    bmp_prg_end    },
    [SYS_ICON_TEXT] = { bmp_text_start,   bmp_text_end   },
    [SYS_ICON_UNI]  = { bmp_uni_start,    bmp_uni_end    },
    [SYS_DLG_STP]   = { bmp_stp_start,    bmp_stp_end    },
    [SYS_DLG_WHT]   = { bmp_wht_start,    bmp_wht_end    },
    [SYS_DLG_WRN]   = { bmp_wrn_start,    bmp_wrn_end    },
    [SYS_CUR_ARROW] = { bmp_cursor_start, bmp_cursor_end },
    [SYS_CUR_CLICK] = { bmp_click_start,  bmp_click_end  },
    [SYS_CUR_WAIT]  = { bmp_wait_start,   bmp_wait_end   }
};

static SysSprite g_cache[SYS_RES_COUNT];

static const uint8_t vga_pal[16][3] = {
    { 0x00, 0x00, 0x00 }, { 0x00, 0x00, 0xAA }, { 0x00, 0xAA, 0x00 }, { 0x00, 0xAA, 0xAA },
    { 0xAA, 0x00, 0x00 }, { 0xAA, 0x00, 0xAA }, { 0xAA, 0x55, 0x00 }, { 0xAA, 0xAA, 0xAA },
    { 0x55, 0x55, 0x55 }, { 0x55, 0x55, 0xFF }, { 0x55, 0xFF, 0x55 }, { 0x55, 0xFF, 0xFF },
    { 0xFF, 0x55, 0x55 }, { 0xFF, 0x55, 0xFF }, { 0xFF, 0xFF, 0x55 }, { 0xFF, 0xFF, 0xFF }
};

static uint8_t rgb_to_vga(uint8_t r, uint8_t g, uint8_t b) {
    if (r > 220 && g < 45 && b > 220) return 0xFF;
    int best = 0, best_d = 0x7FFFFFFF;
    for (int i = 0; i < 16; i++) {
        int dr = (int)r - (int)vga_pal[i][0];
        int dg = (int)g - (int)vga_pal[i][1];
        int db = (int)b - (int)vga_pal[i][2];
        int d = dr * dr + dg * dg + db * db;
        if (d < best_d) { best_d = d; best = i; }
    }
    return (uint8_t)best;
}

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int parse_embedded_bmp(const uint8_t* data, uint32_t sz, SysSprite* sp) {
    if (!data || sz < 54 || data[0] != 'B' || data[1] != 'M') return 0;

    uint32_t data_off = rd32(&data[10]);
    uint32_t hdr_size = rd32(&data[14]);
    int32_t  w        = (int32_t)rd32(&data[18]);
    int32_t  h_raw    = (int32_t)rd32(&data[22]);
    uint16_t bpp      = rd16(&data[28]);

    int top_down = (h_raw < 0);
    int h = top_down ? -h_raw : h_raw;
    if (w <= 0 || h <= 0 || w > 32 || h > 32) return 0;

    const uint8_t* pal = &data[14 + hdr_size];
    int row_stride = ((w * bpp + 31) / 32) * 4;
    if (data_off + (uint32_t)(row_stride * h) > sz) return 0;

    const uint8_t* raw = &data[data_off];
    for (int y = 0; y < h; y++) {
        int src_y = top_down ? y : (h - 1 - y);
        const uint8_t* row = raw + src_y * row_stride;
        for (int x = 0; x < w; x++) {
            uint8_t r = 0, g = 0, b = 0;
            if (bpp == 24) {
                b = row[x * 3 + 0]; g = row[x * 3 + 1]; r = row[x * 3 + 2];
            } else if (bpp == 32) {
                b = row[x * 4 + 0]; g = row[x * 4 + 1]; r = row[x * 4 + 2];
            } else if (bpp == 8) {
                uint8_t idx = row[x];
                b = pal[idx * 4 + 0]; g = pal[idx * 4 + 1]; r = pal[idx * 4 + 2];
            } else if (bpp == 4) {
                uint8_t idx = (x & 1) ? (row[x >> 1] & 0x0F) : (row[x >> 1] >> 4);
                b = pal[idx * 4 + 0]; g = pal[idx * 4 + 1]; r = pal[idx * 4 + 2];
            }
            sp->pixels[y * w + x] = rgb_to_vga(r, g, b);
        }
    }

    sp->width  = w;
    sp->height = h;
    sp->loaded = 1;
    return 1;
}

static const SysSprite* res_get_sprite(int res_id) {
    if (res_id <= 0 || res_id >= SYS_RES_COUNT) return 0;
    SysSprite* sp = &g_cache[res_id];
    if (sp->loaded == 1) return sp;
    if (sp->loaded == -1) return 0;

    const EmbeddedBmp* eb = &g_embedded[res_id];
    uint32_t sz = (uint32_t)(eb->end - eb->start);
    if (!parse_embedded_bmp(eb->start, sz, sp)) {
        sp->loaded = -1;
        return 0;
    }
    return sp;
}

static void res_draw_sprite(int res_id, int x, int y, int clip_x1, int clip_y1, int clip_x2, int clip_y2) {
    if (!SYS_TABLE || !SYS_TABLE->disp_put_pixel) return;
    const SysSprite* sp = res_get_sprite(res_id);
    if (!sp) return;

    for (int py = 0; py < sp->height; py++) {
        int dy = y + py;
        if (dy < clip_y1 || dy >= clip_y2) continue;
        const uint8_t* row = &sp->pixels[py * sp->width];
        for (int px = 0; px < sp->width; px++) {
            int dx = x + px;
            if (dx < clip_x1 || dx >= clip_x2) continue;
            uint8_t c = row[px];
            if (c != 0xFF) {
                SYS_TABLE->disp_put_pixel(dx, dy, c);
            }
        }
    }
}

int lib_init(void) {
    for (int i = 0; i < SYS_RES_COUNT; i++) g_cache[i].loaded = 0;
    SYSRES->magic       = SYSRES_MAGIC;
    SYSRES->get_sprite  = res_get_sprite;
    SYSRES->draw_sprite = res_draw_sprite;
    return 1;
}
