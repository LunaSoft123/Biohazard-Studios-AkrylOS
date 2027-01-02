#include "pnteng.h"
#include "../InterfaceEngine/aieapi.h"
#include "../Akrylkernel/systable.h"

void pnteng_clear(PntEngine* eng, uint8_t bg_col);
void pnteng_redraw_all(PntEngine* eng);

static void pnt_plot(PntEngine* eng, int x, int y, uint8_t col, int radius) {
    uint8_t c = (uint8_t)(col & 0x0F);
    int x1 = x - radius;
    int y1 = y - radius;
    int x2 = x + radius;
    int y2 = y + radius;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 >= PNT_CANVAS_W) x2 = PNT_CANVAS_W - 1;
    if (y2 >= PNT_CANVAS_H) y2 = PNT_CANVAS_H - 1;
    if (x1 > x2 || y1 > y2) return;

    for (int py = y1; py <= y2; py++) {
        for (int px = x1; px <= x2; px++) {
            eng->pixels[py * PNT_CANVAS_W + px] = c;
        }
    }
    AIELIB->canvas_fill_rect(eng->win_id, eng->canvas_id, x1, y1, x2 - x1 + 1, y2 - y1 + 1, c);
}

static void pnt_line(PntEngine* eng, int x0, int y0, int x1, int y1, uint8_t col, int radius) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        pnt_plot(eng, x0, y0, col, radius);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void pnt_flood_fill(PntEngine* eng, int sx, int sy, uint8_t new_col) {
    if (sx < 0 || sy < 0 || sx >= PNT_CANVAS_W || sy >= PNT_CANVAS_H) return;
    new_col &= 0x0F;
    uint8_t target = eng->pixels[sy * PNT_CANVAS_W + sx] & 0x0F;
    if (target == new_col) return;

    int top = 0;
    eng->fill_x[top] = (int16_t)sx;
    eng->fill_y[top] = (int16_t)sy;
    top++;

    while (top > 0) {
        top--;
        int x = eng->fill_x[top];
        int y = eng->fill_y[top];
        if (x < 0 || y < 0 || x >= PNT_CANVAS_W || y >= PNT_CANVAS_H) continue;
        if ((eng->pixels[y * PNT_CANVAS_W + x] & 0x0F) != target) continue;

        eng->pixels[y * PNT_CANVAS_W + x] = new_col;
        if (top + 4 < PNT_FILL_MAX) {
            eng->fill_x[top] = (int16_t)(x + 1); eng->fill_y[top++] = (int16_t)y;
            eng->fill_x[top] = (int16_t)(x - 1); eng->fill_y[top++] = (int16_t)y;
            eng->fill_x[top] = (int16_t)x;       eng->fill_y[top++] = (int16_t)(y + 1);
            eng->fill_x[top] = (int16_t)x;       eng->fill_y[top++] = (int16_t)(y - 1);
        }
    }
    pnteng_redraw_all(eng);
}

void pnteng_init(PntEngine* eng, int win_id, int canvas_id) {
    eng->win_id    = win_id;
    eng->canvas_id = canvas_id;
    eng->color     = 0x00;
    eng->tool      = PNT_TOOL_PENCIL;
    eng->last_x    = -1;
    eng->last_y    = -1;
    eng->drawing   = 0;
    pnteng_clear(eng, 0x0F);
}

void pnteng_clear(PntEngine* eng, uint8_t bg_col) {
    bg_col &= 0x0F;
    for (int i = 0; i < PNT_CANVAS_W * PNT_CANVAS_H; i++) {
        eng->pixels[i] = bg_col;
    }
    AIELIB->canvas_fill_rect(eng->win_id, eng->canvas_id, 0, 0, PNT_CANVAS_W, PNT_CANVAS_H, bg_col);
}

void pnteng_redraw_all(PntEngine* eng) {
    // –исуем горизонтальными отрезками одинакового цвета Ч работает мгновенно и на весь холст
    for (int y = 0; y < PNT_CANVAS_H; y++) {
        int x = 0;
        while (x < PNT_CANVAS_W) {
            uint8_t c = eng->pixels[y * PNT_CANVAS_W + x] & 0x0F;
            int run = 1;
            while (x + run < PNT_CANVAS_W && (eng->pixels[y * PNT_CANVAS_W + x + run] & 0x0F) == c) {
                run++;
            }
            AIELIB->canvas_fill_rect(eng->win_id, eng->canvas_id, x, y, run, 1, c);
            x += run;
        }
    }
}

void pnteng_begin_stroke(PntEngine* eng, int x, int y) {
    if (x < 0 || y < 0 || x >= PNT_CANVAS_W || y >= PNT_CANVAS_H) return;

    if (eng->tool == PNT_TOOL_FILL) {
        pnt_flood_fill(eng, x, y, eng->color);
        return;
    }

    eng->drawing = 1;
    eng->last_x  = x;
    eng->last_y  = y;

    if (eng->tool == PNT_TOOL_PENCIL) {
        pnt_plot(eng, x, y, eng->color, 0);
    } else if (eng->tool == PNT_TOOL_BRUSH) {
        pnt_plot(eng, x, y, eng->color, 1);
    } else if (eng->tool == PNT_TOOL_ERASER) {
        pnt_plot(eng, x, y, 0x0F, 2);
    }
}

void pnteng_move_stroke(PntEngine* eng, int x, int y) {
    if (!eng->drawing) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= PNT_CANVAS_W) x = PNT_CANVAS_W - 1;
    if (y >= PNT_CANVAS_H) y = PNT_CANVAS_H - 1;

    if (eng->tool == PNT_TOOL_PENCIL) {
        pnt_line(eng, eng->last_x, eng->last_y, x, y, eng->color, 0);
    } else if (eng->tool == PNT_TOOL_BRUSH) {
        pnt_line(eng, eng->last_x, eng->last_y, x, y, eng->color, 1);
    } else if (eng->tool == PNT_TOOL_ERASER) {
        pnt_line(eng, eng->last_x, eng->last_y, x, y, 0x0F, 2);
    }

    eng->last_x = x;
    eng->last_y = y;
}

void pnteng_end_stroke(PntEngine* eng) {
    eng->drawing = 0;
}

int pnteng_save_file(PntEngine* eng, const char* path) {
    if (!SYS_TABLE || !SYS_TABLE->fs_write_file || !path) return 0;
    return SYS_TABLE->fs_write_file(path, eng->pixels, PNT_CANVAS_W * PNT_CANVAS_H);
}

int pnteng_load_file(PntEngine* eng, const char* path) {
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file || !path) return 0;
    uint32_t out_sz = 0;
    if (!SYS_TABLE->fs_read_file(path, eng->pixels, PNT_CANVAS_W * PNT_CANVAS_H, &out_sz)) return 0;
    if (out_sz < PNT_CANVAS_W * PNT_CANVAS_H) return 0;
    pnteng_redraw_all(eng);
    return 1;
}

int lib_init(uint32_t load_base) {
    uint32_t link_base = 0x30300000;
    uint32_t delta = load_base - link_base;

    PNTENG->init         = (void (*)(PntEngine*, int, int))((uint32_t)pnteng_init + delta);
    PNTENG->clear        = (void (*)(PntEngine*, uint8_t))((uint32_t)pnteng_clear + delta);
    PNTENG->redraw_all   = (void (*)(PntEngine*))((uint32_t)pnteng_redraw_all + delta);
    PNTENG->begin_stroke = (void (*)(PntEngine*, int, int))((uint32_t)pnteng_begin_stroke + delta);
    PNTENG->move_stroke  = (void (*)(PntEngine*, int, int))((uint32_t)pnteng_move_stroke + delta);
    PNTENG->end_stroke   = (void (*)(PntEngine*))((uint32_t)pnteng_end_stroke + delta);
    PNTENG->save_file    = (int  (*)(PntEngine*, const char*))((uint32_t)pnteng_save_file + delta);
    PNTENG->load_file    = (int  (*)(PntEngine*, const char*))((uint32_t)pnteng_load_file + delta);
    PNTENG->magic        = PNTENG_MAGIC;
    return 1;
}
