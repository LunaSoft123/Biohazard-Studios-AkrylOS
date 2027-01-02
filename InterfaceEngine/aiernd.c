#include <stdint.h>
#include "../Akrylkernel/systable.h"

#include "aiernd.h"
#include "guifnt.h"

#define SCREEN_W ((SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640)
#define SCREEN_H ((SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480)

static int clip_x1 = 0;
static int clip_y1 = 0;
static int clip_x2 = 640;
static int clip_y2 = 480;

static void rnd_set_clip(int x, int y, int w, int h) {
    clip_x1 = (x < 0) ? 0 : x;
    clip_y1 = (y < 0) ? 0 : y;
    clip_x2 = (x + w > SCREEN_W) ? SCREEN_W : (x + w);
    clip_y2 = (y + h > SCREEN_H) ? SCREEN_H : (y + h);
}

static inline void clipped_put_pixel(int x, int y, uint8_t color) {
    if (x >= clip_x1 && x < clip_x2 && y >= clip_y1 && y < clip_y2) {
        SYS_TABLE->disp_put_pixel(x, y, color);
    }
}

static int rnd_init(void) {
    if (!SYS_TABLE || !SYS_TABLE->disp_set_graphics) return 0;
    return SYS_TABLE->disp_set_graphics();
}

static void rnd_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (!SYS_TABLE || !SYS_TABLE->disp_fill_rect || w <= 0 || h <= 0) return;

    int x2 = x + w;
    int y2 = y + h;
    if (x < clip_x1) x = clip_x1;
    if (y < clip_y1) y = clip_y1;
    if (x2 > clip_x2) x2 = clip_x2;
    if (y2 > clip_y2) y2 = clip_y2;

    int cw = x2 - x;
    int ch = y2 - y;
    if (cw <= 0 || ch <= 0) return;

    SYS_TABLE->disp_fill_rect(x, y, cw, ch, color);
}

static void rnd_clear_desktop(uint8_t color) {
    rnd_fill_rect(0, 0, SCREEN_W, SCREEN_H, color);
}

static void rnd_draw_rect(int x, int y, int w, int h, uint8_t color) {
    if (w <= 0 || h <= 0) return;
    rnd_fill_rect(x, y, w, 1, color);
    if (h > 1) rnd_fill_rect(x, y + h - 1, w, 1, color);
    if (h > 2) {
        rnd_fill_rect(x, y + 1, 1, h - 2, color);
        if (w > 1) rnd_fill_rect(x + w - 1, y + 1, 1, h - 2, color);
    }
}

static void rnd_draw_bevel(int x, int y, int w, int h, int sunken) {
    if (w < 2 || h < 2) return;
    uint8_t tl_outer = sunken ? 0x08 : 0x0F;
    uint8_t br_outer = sunken ? 0x0F : 0x00;

    rnd_fill_rect(x, y, w, 1, tl_outer);
    rnd_fill_rect(x, y + 1, 1, h - 1, tl_outer);
    rnd_fill_rect(x + 1, y + h - 1, w - 1, 1, br_outer);
    rnd_fill_rect(x + w - 1, y + 1, 1, h - 2, br_outer);

    if (w >= 4 && h >= 4) {
        uint8_t tl_inner = sunken ? 0x00 : 0x07;
        uint8_t br_inner = sunken ? 0x07 : 0x08;
        rnd_fill_rect(x + 1, y + 1, w - 2, 1, tl_inner);
        rnd_fill_rect(x + 1, y + 2, 1, h - 3, tl_inner);
        rnd_fill_rect(x + 2, y + h - 2, w - 3, 1, br_inner);
        rnd_fill_rect(x + w - 2, y + 2, 1, h - 4, br_inner);
    }
}

static void rnd_draw_sprite(int x, int y, int w, int h, const uint8_t* pixels) {
    if (!SYS_TABLE || !SYS_TABLE->disp_put_pixel || !pixels) return;
    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            uint8_t c = pixels[row * w + col];
            if (c != 0xFF) clipped_put_pixel(x + col, y + row, c & 0x0F);
        }
    }
}

static void rnd_draw_char(int x, int y, char c, uint8_t color) {
    if (!SYS_TABLE || !SYS_TABLE->disp_draw_glyph8) return;
    if (x + 8 <= clip_x1 || x >= clip_x2 || y + 16 <= clip_y1 || y >= clip_y2) return;

    uint8_t idx = (uint8_t)c;
    if (idx < 32 || idx > 127) idx = '?';
    SYS_TABLE->disp_draw_glyph8(x, y, gui_font_8x16[idx - 32], color, clip_x1, clip_y1, clip_x2, clip_y2);
}

static BgiChrFont g_bgi_font;

static void bgi_draw_line(int x0, int y0, int x1, int y1, uint8_t color) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    while (1) {
        clipped_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int rnd_load_chr_font(const uint8_t* data, uint32_t size) {
    g_bgi_font.loaded = 0;
    if (!data || size < 160) return 0;

    if (data[0] != 'P' || data[1] != 'K' || data[2] != 0x08 || data[3] != 0x08) {
        return 0;
    }

    uint32_t pos = 4;
    while (pos < size && data[pos] != 0x1A) pos++;
    pos++;
    if (pos + 2 > size) return 0;

    uint16_t hdr_off = (uint16_t)(data[pos] | (data[pos + 1] << 8));
    if ((uint32_t)hdr_off + 16 > size) return 0;

    const uint8_t* fh = data + hdr_off;
    if (fh[0] != '+') return 0;

    uint16_t count      = (uint16_t)(fh[1] | (fh[2] << 8));
    uint8_t  first_ch   = fh[4];
    uint16_t data_off   = (uint16_t)(fh[5] | (fh[6] << 8));
    int8_t   org_to_cap = (int8_t)fh[8];
    int8_t   org_to_dec = (int8_t)fh[10];

    if (count == 0 || count > BGI_MAX_CHARS) return 0;
    if ((uint32_t)hdr_off + 16 + count * 3 > size) return 0;
    if ((uint32_t)hdr_off + data_off >= size) return 0;

    const uint8_t* off_tbl = fh + 16;
    const uint8_t* wid_tbl = fh + 16 + count * 2;

    for (uint16_t i = 0; i < count; i++) {
        g_bgi_font.offsets[i] = (uint16_t)(off_tbl[i * 2] | (off_tbl[i * 2 + 1] << 8));
        g_bgi_font.widths[i]  = wid_tbl[i];
    }

    g_bgi_font.first_char   = first_ch;
    g_bgi_font.char_count   = count;
    g_bgi_font.org_to_cap   = (org_to_cap > 0) ? org_to_cap : 10;
    g_bgi_font.org_to_dec   = org_to_dec;
    g_bgi_font.strokes      = fh + data_off;
    g_bgi_font.strokes_size = size - ((uint32_t)hdr_off + data_off);
    g_bgi_font.loaded       = 1;
    return 1;
}

static int bgi_draw_char(int x, int y, char c, uint8_t color, int target_h) {
    uint8_t uc = (uint8_t)c;
    if (uc < g_bgi_font.first_char) return 6;
    uint16_t idx = (uint16_t)(uc - g_bgi_font.first_char);
    if (idx >= g_bgi_font.char_count) return 6;

    int cap = (int)g_bgi_font.org_to_cap;
    int dec = (int)g_bgi_font.org_to_dec;
    int total_units = cap - dec;
    if (total_units <= 0) total_units = 12;

    int base_y = y + (cap * target_h) / total_units;

    uint32_t p = g_bgi_font.offsets[idx];
    int cx = x;
    int cy = base_y;

    while (p + 1 < g_bgi_font.strokes_size) {
        uint8_t b0 = g_bgi_font.strokes[p];
        uint8_t b1 = g_bgi_font.strokes[p + 1];
        p += 2;

        int op1 = (b0 >> 7) & 1;
        int op2 = (b1 >> 7) & 1;
        if (op1 == 0 && op2 == 0) break;

        int dx = (int)(b0 & 0x7F);
        if (dx & 0x40) dx -= 128;
        int dy = (int)(b1 & 0x7F);
        if (dy & 0x40) dy -= 128;

        int nx = x + (dx * target_h) / total_units;
        int ny = base_y - (dy * target_h) / total_units;

        if (op1 == 1 && op2 == 1) {
            bgi_draw_line(cx, cy, nx, ny, color);
        }
        cx = nx;
        cy = ny;
    }

    int adv = ((int)g_bgi_font.widths[idx] * target_h) / total_units;
    return (adv > 0) ? adv : 4;
}

static void rnd_draw_text(int x, int y, const char* str, uint8_t color) {
    if (!str || y + 16 <= clip_y1 || y >= clip_y2) return;

    if (g_bgi_font.loaded) {
        while (*str) {
            if (x >= clip_x2) break;
            int adv = bgi_draw_char(x, y + 1, *str, color, 14);
            str++;
            x += adv;
        }
        return;
    }

    while (*str) {
        if (x >= clip_x2) break;
        if (x + 8 > clip_x1) rnd_draw_char(x, y, *str, color);
        str++;
        x += 8;
    }
}

static void rnd_draw_text_centered(int y, const char* str, uint8_t color) {
    if (!str || y + 16 <= clip_y1 || y >= clip_y2) return;
    int len = 0;
    while (str[len]) len++;
    rnd_draw_text((SCREEN_W - len * 8) / 2, y, str, color);
}

static void draw_caption_buttons(const AieWindow* win) {
    int btn_y = win->y + 6;
    int btn_h = 14;
    int btn_w = 16;
    int cur_x = win->x + win->w - 6 - btn_w;

    if (btn_y + btn_h <= clip_y1 || btn_y >= clip_y2) return;

    // 1. Close button [X]
    if (win->btn_flags & AIE_WIN_CLOSE) {
        int p = (win->pressed_cap_btn == 3) ? 1 : 0;
        if (cur_x + btn_w > clip_x1 && cur_x < clip_x2) {
            rnd_fill_rect(cur_x, btn_y, btn_w, btn_h, 0x07);
            rnd_draw_bevel(cur_x, btn_y, btn_w, btn_h, p);
            for (int i = 0; i < 6; i++) {
                rnd_fill_rect(cur_x + 4 + i + p, btn_y + 4 + i + p, 2, 1, 0x00);
                rnd_fill_rect(cur_x + 9 - i + p, btn_y + 4 + i + p, 2, 1, 0x00);
            }
        }
        cur_x -= (btn_w + 2);
    }

    // 2. Maximize / Restore button
    if (!win->maximized && (win->btn_flags & AIE_WIN_MAXIMIZE)) {
        int p = (win->pressed_cap_btn == 2) ? 1 : 0;
        if (cur_x + btn_w > clip_x1 && cur_x < clip_x2) {
            rnd_fill_rect(cur_x, btn_y, btn_w, btn_h, 0x07);
            rnd_draw_bevel(cur_x, btn_y, btn_w, btn_h, p);
            rnd_draw_rect(cur_x + 3 + p, btn_y + 2 + p, 9, 9, 0x00);
            rnd_fill_rect(cur_x + 3 + p, btn_y + 2 + p, 9, 2, 0x00);
        }
        cur_x -= (btn_w + 2);
    } else if (win->maximized && (win->btn_flags & AIE_WIN_RESTORE)) {
        int p = (win->pressed_cap_btn == 2) ? 1 : 0;
        if (cur_x + btn_w > clip_x1 && cur_x < clip_x2) {
            rnd_fill_rect(cur_x, btn_y, btn_w, btn_h, 0x07);
            rnd_draw_bevel(cur_x, btn_y, btn_w, btn_h, p);
            rnd_draw_rect(cur_x + 5 + p, btn_y + 2 + p, 7, 7, 0x00);
            rnd_fill_rect(cur_x + 5 + p, btn_y + 2 + p, 7, 2, 0x00);
            rnd_fill_rect(cur_x + 3 + p, btn_y + 5 + p, 7, 7, 0x07);
            rnd_draw_rect(cur_x + 3 + p, btn_y + 5 + p, 7, 7, 0x00);
            rnd_fill_rect(cur_x + 3 + p, btn_y + 5 + p, 7, 2, 0x00);
        }
        cur_x -= (btn_w + 2);
    }

    // 3. Minimize button [_]
    if (win->btn_flags & AIE_WIN_MINIMIZE) {
        int p = (win->pressed_cap_btn == 1) ? 1 : 0;
        if (cur_x + btn_w > clip_x1 && cur_x < clip_x2) {
            rnd_fill_rect(cur_x, btn_y, btn_w, btn_h, 0x07);
            rnd_draw_bevel(cur_x, btn_y, btn_w, btn_h, p);
            rnd_fill_rect(cur_x + 4 + p, btn_y + 10 + p, 6, 2, 0x00);
        }
    }
}

static void rnd_draw_control(int client_x, int client_y, const AieControl* ctrl) {
    if (!ctrl || !ctrl->active) return;
    int x = client_x + ctrl->x;
    int y = client_y + ctrl->y;

    if (ctrl->type == AIE_CTRL_LABEL) {
        rnd_draw_text(x, y, ctrl->text, 0x00);
        return;
    }

    if (x + ctrl->w <= clip_x1 || x >= clip_x2 ||
        y + ctrl->h <= clip_y1 || y >= clip_y2) return;

    if (ctrl->type == AIE_CTRL_BUTTON) {
        int disabled = (ctrl->state & 0x80) ? 1 : 0;
        int pressed  = (!disabled && (ctrl->state & 0x01)) ? 1 : 0;

        rnd_fill_rect(x, y, ctrl->w, ctrl->h, 0x07);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, pressed);

        int len = 0;
        while (ctrl->text[len]) len++;
        int tx = x + (ctrl->w - len * 8) / 2 + pressed;
        int ty = y + (ctrl->h - 16) / 2 + pressed;

        if (disabled) {
            rnd_draw_text(tx + 1, ty + 1, ctrl->text, 0x0F);
            rnd_draw_text(tx, ty, ctrl->text, 0x08);
        } else {
            rnd_draw_text(tx, ty, ctrl->text, 0x00);
        }
    } else if (ctrl->type == AIE_CTRL_PANEL) {
        rnd_fill_rect(x, y, ctrl->w, ctrl->h, 0x07);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, ctrl->val ? 1 : 0);
    } else if (ctrl->type == AIE_CTRL_TABS) {
        int tab_h = 22;
        if (ctrl->h > tab_h) {
            rnd_fill_rect(x, y + tab_h - 1, ctrl->w, ctrl->h - tab_h + 1, 0x07);
            rnd_draw_bevel(x, y + tab_h - 1, ctrl->w, ctrl->h - tab_h + 1, 0);
        }

        int cur_x = x + 2;
        for (int i = 0; i < ctrl->count; i++) {
            int len = 0;
            while (ctrl->list_items[i][len]) len++;
            int tw = len * 8 + 16;
            if (cur_x + tw > x + ctrl->w) break;

            int active = (i == ctrl->val) ? 1 : 0;
            int ty = active ? y : (y + 2);
            int th = active ? tab_h : (tab_h - 2);

            rnd_fill_rect(cur_x, ty, tw, th, 0x07);
            rnd_draw_bevel(cur_x, ty, tw, th, 0);

            if (active && ctrl->h > tab_h) {
                rnd_fill_rect(cur_x + 1, y + tab_h - 1, tw - 2, 2, 0x07);
            }

            rnd_draw_text(cur_x + 8, ty + (th - 16) / 2, ctrl->list_items[i], 0x00);
            cur_x += tw + 1;
        }
    } else if (ctrl->type == AIE_CTRL_EDIT) {
        rnd_fill_rect(x, y, ctrl->w, ctrl->h, 0x0F);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, 1);
        rnd_draw_text(x + 4, y + (ctrl->h - 16) / 2, ctrl->text, 0x00);
    } else if (ctrl->type == AIE_CTRL_CANVAS && ctrl->canvas_buf) {
        int col_start = (x < clip_x1) ? (clip_x1 - x) : 0;
        int col_end   = (x + ctrl->w > clip_x2) ? (clip_x2 - x) : ctrl->w;
        int row_start = (y < clip_y1) ? (clip_y1 - y) : 0;
        int row_end   = (y + ctrl->h > clip_y2) ? (clip_y2 - y) : ctrl->h;
        if (col_start >= col_end || row_start >= row_end) return;

        rnd_fill_rect(x + col_start, y + row_start, col_end - col_start, row_end - row_start, 0x00);

        int stride = (ctrl->val > 0) ? ctrl->val : ctrl->w;
        for (int row = row_start; row < row_end; row++) {
            int py = y + row;
            const uint8_t* line = &ctrl->canvas_buf[row * stride];
            int col = col_start;
            while (col < col_end) {
                uint8_t c = line[col];
                if (c == 0) { col++; continue; }
                int start = col;
                while (col < col_end && line[col] == c) col++;
                rnd_fill_rect(x + start, py, col - start, 1, c);
            }
        }
    } else if (ctrl->type == AIE_CTRL_PROGRESSBAR) {
        rnd_fill_rect(x, y, ctrl->w, ctrl->h, 0x07);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, 1);

        int inner_w = ctrl->w - 4;
        int inner_h = ctrl->h - 4;
        int fill_w  = (inner_w * ctrl->val) / 100;
        int bx = 0;

        while (bx < fill_w && inner_h > 0) {
            int bw = (bx + 8 > fill_w) ? (fill_w - bx) : 8;
            if (bw > 0) {
                rnd_fill_rect(x + 2 + bx, y + 2, bw, inner_h, 0x01);
            }
            bx += 10;
        }
       } else if (ctrl->type == AIE_CTRL_LISTVIEW) {
        rnd_fill_rect(x, y, ctrl->w, ctrl->h, 0x0F);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, 1);

        int sb_w = 14;
        int inner_x = x + 3;
        int inner_y = y + 3;
        int inner_w = ctrl->w - 6 - sb_w;
        int inner_h = ctrl->h - 6;
        if (inner_w < 10) inner_w = 10;

        int row_h = 20;
        int vis_rows = inner_h / row_h;
        if (vis_rows < 1) vis_rows = 1;

        int max_scroll = ctrl->count - vis_rows;
        if (max_scroll < 0) max_scroll = 0;

        int start = ctrl->scroll;
        if (start < 0) start = 0;
        if (start > max_scroll) start = max_scroll;

        if (ctrl->count > 0) {
            int old_x1 = clip_x1, old_y1 = clip_y1, old_x2 = clip_x2, old_y2 = clip_y2;
            if (inner_x > clip_x1) clip_x1 = inner_x;
            if (inner_y > clip_y1) clip_y1 = inner_y;
            if (inner_x + inner_w < clip_x2) clip_x2 = inner_x + inner_w;
            if (inner_y + inner_h < clip_y2) clip_y2 = inner_y + inner_h;

            for (int r = 0; r < vis_rows; r++) {
                int idx = start + r;
                if (idx >= ctrl->count) break;

                int ry = inner_y + r * row_h;
                int is_sel = (idx == ctrl->val);

                if (is_sel) {
                    rnd_fill_rect(inner_x, ry, inner_w, row_h, 0x01);
                }

                const uint8_t* icon_pix = ctrl->list_icons[idx];
                if (icon_pix) {
                    rnd_draw_sprite(inner_x + 2, ry + 2, 16, 16, icon_pix);
                    rnd_draw_text(inner_x + 21, ry + 2, ctrl->list_items[idx], is_sel ? 0x0F : 0x00);
                } else {
                    rnd_draw_text(inner_x + 3, ry + 2, ctrl->list_items[idx], is_sel ? 0x0F : 0x00);
                }
            }

            clip_x1 = old_x1; clip_y1 = old_y1;
            clip_x2 = old_x2; clip_y2 = old_y2;
        }

        int sb_x = x + ctrl->w - 3 - sb_w;
        int sb_y = inner_y;
        int btn_h = 14;
        if (inner_h >= btn_h * 2 + 8) {
            // Up button [▲]
            rnd_fill_rect(sb_x, sb_y, sb_w, btn_h, 0x07);
            rnd_draw_bevel(sb_x, sb_y, sb_w, btn_h, 0);
            rnd_fill_rect(sb_x + 6, sb_y + 5, 2, 1, 0x00);
            rnd_fill_rect(sb_x + 5, sb_y + 6, 4, 1, 0x00);
            rnd_fill_rect(sb_x + 4, sb_y + 7, 6, 1, 0x00);

            // Down button [▼]
            int dn_y = sb_y + inner_h - btn_h;
            rnd_fill_rect(sb_x, dn_y, sb_w, btn_h, 0x07);
            rnd_draw_bevel(sb_x, dn_y, sb_w, btn_h, 0);
            rnd_fill_rect(sb_x + 4, dn_y + 5, 6, 1, 0x00);
            rnd_fill_rect(sb_x + 5, dn_y + 6, 4, 1, 0x00);
            rnd_fill_rect(sb_x + 6, dn_y + 7, 2, 1, 0x00);

            // Scrollbar track
            int track_y = sb_y + btn_h;
            int track_h = inner_h - btn_h * 2;
            rnd_fill_rect(sb_x, track_y, sb_w, track_h, 0x08);

            // Slider (thumb)
            int thumb_h = track_h;
            int thumb_y = track_y;
            if (ctrl->count > vis_rows && max_scroll > 0) {
                thumb_h = (track_h * vis_rows) / ctrl->count;
                if (thumb_h < 10) thumb_h = 10;
                if (thumb_h > track_h) thumb_h = track_h;
                int travel = track_h - thumb_h;
                thumb_y = track_y + (travel * start) / max_scroll;
            }
            rnd_fill_rect(sb_x, thumb_y, sb_w, thumb_h, 0x07);
            rnd_draw_bevel(sb_x, thumb_y, sb_w, thumb_h, 0);
        }
    } else if (ctrl->type == AIE_CTRL_IMAGE) {
        int iw = (ctrl->val > 0) ? ctrl->val : ctrl->w;
        int ih = (ctrl->scroll > 0) ? ctrl->scroll : ctrl->h;
        if (ctrl->canvas_buf && iw > 0 && ih > 0) {
            int dx = x + (ctrl->w - iw) / 2;
            int dy = y + (ctrl->h - ih) / 2;
            rnd_draw_sprite(dx, dy, iw, ih, ctrl->canvas_buf);
        }
    } else if (ctrl->type == AIE_CTRL_CHECKBOX) {
        int by = y + (ctrl->h - 13) / 2;
        rnd_fill_rect(x, by, 13, 13, 0x0F);
        rnd_draw_bevel(x, by, 13, 13, 1);
        if (ctrl->val) {
            for (int i = 0; i < 3; i++) {
                rnd_fill_rect(x + 3 + i, by + 6 + i, 1, 2, 0x00);
            }
            for (int i = 0; i < 5; i++) {
                rnd_fill_rect(x + 5 + i, by + 8 - i, 1, 2, 0x00);
            }
        }
        rnd_draw_text(x + 18, y + (ctrl->h - 16) / 2, ctrl->text, 0x00);
    } else if (ctrl->type == AIE_CTRL_RADIO) {
        int by = y + (ctrl->h - 12) / 2;
        rnd_fill_rect(x + 3, by + 1, 6, 10, 0x0F);
        rnd_fill_rect(x + 1, by + 3, 10, 6, 0x0F);
        rnd_fill_rect(x + 2, by + 2, 8, 8, 0x0F);

        rnd_fill_rect(x + 4, by, 4, 1, 0x08);
        rnd_fill_rect(x + 2, by + 1, 2, 1, 0x08);
        rnd_fill_rect(x + 1, by + 2, 1, 2, 0x08);
        rnd_fill_rect(x, by + 4, 1, 4, 0x08);
        rnd_fill_rect(x + 1, by + 8, 1, 2, 0x08);

        rnd_fill_rect(x + 4, by + 11, 4, 1, 0x0F);
        rnd_fill_rect(x + 8, by + 10, 2, 1, 0x0F);
        rnd_fill_rect(x + 10, by + 8, 1, 2, 0x0F);
        rnd_fill_rect(x + 11, by + 4, 1, 4, 0x0F);
        rnd_fill_rect(x + 10, by + 2, 1, 2, 0x0F);

        if (ctrl->val) {
            rnd_fill_rect(x + 4, by + 5, 4, 2, 0x00);
            rnd_fill_rect(x + 5, by + 4, 2, 4, 0x00);
        }
        rnd_draw_text(x + 18, y + (ctrl->h - 16) / 2, ctrl->text, 0x00);
    } else if (ctrl->type == AIE_CTRL_SLIDER) {
        int max_v = (ctrl->count > 0) ? ctrl->count : 100;
        int cur_v = ctrl->val;
        if (cur_v < 0) cur_v = 0;
        if (cur_v > max_v) cur_v = max_v;

        if (ctrl->w >= ctrl->h) {
            // Horizontal slider
            int track_y = y + ctrl->h / 2 - 2;
            int track_x = x + 4;
            int track_w = ctrl->w - 8;
            if (track_w < 8) track_w = 8;

            rnd_fill_rect(track_x, track_y, track_w, 4, 0x07);
            rnd_draw_bevel(track_x, track_y, track_w, 4, 1);

            int fill_w = (track_w - 2) * cur_v / max_v;
            if (fill_w > 0) {
                rnd_fill_rect(track_x + 1, track_y + 1, fill_w, 2, 0x02);
            }

            int knob_w = 10;
            int knob_h = (ctrl->h >= 16) ? 16 : ctrl->h;
            int travel = track_w - knob_w;
            if (travel < 0) travel = 0;
            int knob_x = track_x + (travel * cur_v) / max_v;
            int knob_y = y + (ctrl->h - knob_h) / 2;

            rnd_fill_rect(knob_x, knob_y, knob_w, knob_h, 0x07);
            rnd_draw_bevel(knob_x, knob_y, knob_w, knob_h, ctrl->state ? 1 : 0);
        } else {
            // Vertical slider (bottom to top)
            int track_x = x + ctrl->w / 2 - 2;
            int track_y = y + 4;
            int track_h = ctrl->h - 8;
            if (track_h < 8) track_h = 8;

            rnd_fill_rect(track_x, track_y, 4, track_h, 0x07);
            rnd_draw_bevel(track_x, track_y, 4, track_h, 1);

            int fill_h = (track_h - 2) * cur_v / max_v;
            if (fill_h > 0) {
                rnd_fill_rect(track_x + 1, track_y + track_h - 1 - fill_h, 2, fill_h, 0x02);
            }

            int knob_w = (ctrl->w >= 16) ? 16 : ctrl->w;
            int knob_h = 10;
            int travel = track_h - knob_h;
            if (travel < 0) travel = 0;
            int knob_x = x + (ctrl->w - knob_w) / 2;
            int knob_y = track_y + travel - (travel * cur_v) / max_v;

            rnd_fill_rect(knob_x, knob_y, knob_w, knob_h, 0x07);
            rnd_draw_bevel(knob_x, knob_y, knob_w, knob_h, ctrl->state ? 1 : 0);
        }
    } else if (ctrl->type == AIE_CTRL_TEXTBOX) {
        int readonly = (ctrl->state & 2) ? 1 : 0;
        int focused  = (ctrl->state & 1) ? 1 : 0;

        rnd_fill_rect(x, y, ctrl->w, ctrl->h, readonly ? 0x07 : 0x0F);
        rnd_draw_bevel(x, y, ctrl->w, ctrl->h, 1);

        int sb_w = 14;
        int inner_x = x + 4;
        int inner_y = y + 4;
        int inner_w = ctrl->w - 8 - sb_w;
        int inner_h = ctrl->h - 8;
        if (inner_w < 8) inner_w = 8;

        int cols = inner_w / 8;
        if (cols < 1) cols = 1;
        int vis_rows = inner_h / 16;
        if (vis_rows < 1) vis_rows = 1;

        const char* buf = (const char*)ctrl->canvas_buf;
        int cur_pos = ctrl->val;
        int total_lines = 1;

        /* Count the total number of rows and determine the cursor row */
        if (buf) {
            int col = 0;
            for (int i = 0; buf[i]; i++) {
                if (buf[i] == '\n') {
                    total_lines++;
                    col = 0;
                } else {
                    if (col >= cols) {
                        total_lines++;
                        col = 0;
                    }
                    col++;
                }
            }
        }

        int max_scroll = total_lines - vis_rows;
        if (max_scroll < 0) max_scroll = 0;
        int start = ctrl->scroll;
        if (start < 0) start = 0;
        if (start > max_scroll) start = max_scroll;

        /* Clipping the text area */
        int old_x1 = clip_x1, old_y1 = clip_y1, old_x2 = clip_x2, old_y2 = clip_y2;
        if (inner_x > clip_x1) clip_x1 = inner_x;
        if (inner_y > clip_y1) clip_y1 = inner_y;
        if (inner_x + inner_w < clip_x2) clip_x2 = inner_x + inner_w;
        if (inner_y + inner_h < clip_y2) clip_y2 = inner_y + inner_h;

        if (buf) {
            int line = 0, col = 0, i = 0;
            while (1) {
                if (line >= start && line < start + vis_rows) {
                    int ry = inner_y + (line - start) * 16;
                    int rx = inner_x + col * 8;
                    if (i == cur_pos && focused && !readonly) {
                        rnd_fill_rect(rx, ry + 13, 8, 2, 0x00);
                    }
                }
                char ch = buf[i];
                if (ch == '\0') break;
                if (ch == '\n') {
                    line++;
                    col = 0;
                } else {
                    if (col >= cols) {
                        line++;
                        col = 0;
                    }
                    if (line >= start && line < start + vis_rows) {
                        int ry = inner_y + (line - start) * 16;
                        int rx = inner_x + col * 8;
                        rnd_draw_char(rx, ry, ch, 0x00);
                    }
                    col++;
                }
                i++;
            }
        }

        clip_x1 = old_x1; clip_y1 = old_y1;
        clip_x2 = old_x2; clip_y2 = old_y2;

        /* Right scrollbar */
        int sb_x = x + ctrl->w - 3 - sb_w;
        int sb_y = inner_y;
        int btn_h = 14;
        if (inner_h >= btn_h * 2 + 8) {
            rnd_fill_rect(sb_x, sb_y, sb_w, btn_h, 0x07);
            rnd_draw_bevel(sb_x, sb_y, sb_w, btn_h, 0);
            rnd_fill_rect(sb_x + 6, sb_y + 5, 2, 1, 0x00);
            rnd_fill_rect(sb_x + 5, sb_y + 6, 4, 1, 0x00);
            rnd_fill_rect(sb_x + 4, sb_y + 7, 6, 1, 0x00);

            int dn_y = sb_y + inner_h - btn_h;
            rnd_fill_rect(sb_x, dn_y, sb_w, btn_h, 0x07);
            rnd_draw_bevel(sb_x, dn_y, sb_w, btn_h, 0);
            rnd_fill_rect(sb_x + 4, dn_y + 5, 6, 1, 0x00);
            rnd_fill_rect(sb_x + 5, dn_y + 6, 4, 1, 0x00);
            rnd_fill_rect(sb_x + 6, dn_y + 7, 2, 1, 0x00);

            int track_y = sb_y + btn_h;
            int track_h = inner_h - btn_h * 2;
            rnd_fill_rect(sb_x, track_y, sb_w, track_h, 0x08);

            int thumb_h = track_h;
            int thumb_y = track_y;
            if (total_lines > vis_rows && max_scroll > 0) {
                thumb_h = (track_h * vis_rows) / total_lines;
                if (thumb_h < 10) thumb_h = 10;
                if (thumb_h > track_h) thumb_h = track_h;
                int travel = track_h - thumb_h;
                thumb_y = track_y + (travel * start) / max_scroll;
            }
            rnd_fill_rect(sb_x, thumb_y, sb_w, thumb_h, 0x07);
            rnd_draw_bevel(sb_x, thumb_y, sb_w, thumb_h, 0);
        }
    }
}


static void draw_menubar(const AieWindow* win) {
    if (!win || !win->menubar.active || win->menubar.count <= 0) return;

    int bar_x = win->x + 4;
    int bar_y = win->y + 22;
    int bar_w = win->w - 8;
    int bar_h = 18;

    if (bar_y + bar_h <= clip_y1 || bar_y >= clip_y2) return;

    // Light menu bar background and bottom separator line
    rnd_fill_rect(bar_x, bar_y, bar_w, bar_h - 1, 0x07);
    rnd_fill_rect(bar_x, bar_y + bar_h - 1, bar_w, 1, 0x08);

    int px = bar_x + 6;
    for (int i = 0; i < win->menubar.count; i++) {
        int len = 0;
        while (win->menubar.titles[i][len]) len++;
        int item_w = len * 8 + 12;

        if (px + item_w > bar_x + bar_w) break;

        rnd_draw_text(px + 6, bar_y + 1, win->menubar.titles[i], 0x00);
        px += item_w;
    }
}

static void rnd_draw_window(const AieWindow* win, int is_active) {
    if (!win || !win->active || !win->visible || win->minimized) return;
    if (win->x + win->w <= clip_x1 || win->x >= clip_x2 ||
        win->y + win->h <= clip_y1 || win->y >= clip_y2) return;

    int client_x = win->x;
    int client_y = win->y;

    if (win->noframe) {
        rnd_fill_rect(win->x, win->y, win->w, win->h, win->bg_color);
        if (win->btn_flags & AIE_WIN_TASKBAR) {
            rnd_draw_bevel(win->x, win->y, win->w, win->h, 0);
        }
    } else {
        if (clip_y1 < win->y + 4) {
            rnd_fill_rect(win->x, win->y, win->w, 4, win->bg_color);
        }
        if (clip_y2 > win->y + 22) {
            rnd_fill_rect(win->x, win->y + 22, win->w, win->h - 22, win->bg_color);
        }
        if (clip_y1 < win->y + 22 && clip_y2 > win->y + 4) {
            rnd_fill_rect(win->x, win->y + 4, 4, 18, win->bg_color);
            rnd_fill_rect(win->x + win->w - 4, win->y + 4, 4, 18, win->bg_color);
        }
        rnd_draw_bevel(win->x, win->y, win->w, win->h, 0);

        if (clip_y1 < win->y + 22 && clip_y2 > win->y + 4) {
            uint8_t title_bg = is_active ? 0x01 : 0x08;
            rnd_fill_rect(win->x + 4, win->y + 4, win->w - 8, 18, title_bg);
            rnd_draw_text(win->x + 7, win->y + 5, win->title, 0x0F);
            draw_caption_buttons(win);
        }

        if (win->menubar.active) {
            draw_menubar(win);
        }

        client_x = win->x + 4;
        client_y = win->y + 25 + (win->menubar.active ? 18 : 0);
    }

    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        const AieControl* ctrl = &win->controls[i];
        if (!ctrl->active) continue;

        int cx = client_x + ctrl->x;
        int cy = client_y + ctrl->y;
        int cw = (ctrl->w > 0) ? ctrl->w : 256;
        int ch = (ctrl->h > 0) ? ctrl->h : 18;

        if (cx + cw <= clip_x1 || cx >= clip_x2 ||
            cy + ch <= clip_y1 || cy >= clip_y2) {
            continue;
        }

        rnd_draw_control(client_x, client_y, ctrl);
    }

    if (win->btn_flags & AIE_WIN_TASKBAR) {
        const AieDesktopState* d = (const AieDesktopState*)AIELIB->get_desktop();
        if (d) {
            int btn_x = win->x + 64;
            for (int c = 0; c < AIE_MAX_CONTROLS; c++) {
                if (win->controls[c].active) {
                    int right_edge = win->x + win->controls[c].x + win->controls[c].w + 6;
                    if (right_edge > btn_x) btn_x = right_edge;
                }
            }

            int btn_y = win->y + 3;
            int btn_h = win->h - 6;
            int btn_w = 112;

            for (int w_idx = 0; w_idx < AIE_MAX_WINDOWS; w_idx++) {
                const AieWindow* app = &d->windows[w_idx];
                if (!app->active || !app->visible || app->noframe) continue;
                if (app->btn_flags & AIE_WIN_TASKBAR) continue;
                if (btn_x + 24 >= win->x + win->w - 4) break;

                int draw_w = btn_w;
                if (btn_x + draw_w > win->x + win->w - 4) {
                    draw_w = (win->x + win->w - 4) - btn_x;
                }

                int is_front = (d->active_win_id == w_idx && !app->minimized) ? 1 : 0;
                rnd_fill_rect(btn_x, btn_y, draw_w, btn_h, is_front ? 0x0F : 0x07);
                rnd_draw_bevel(btn_x, btn_y, draw_w, btn_h, is_front);

                char short_title[16];
                int max_chars = (draw_w - 8) / 8;
                if (max_chars > 15) max_chars = 15;
                int k = 0;
                while (app->title[k] && k < max_chars) {
                    short_title[k] = app->title[k];
                    k++;
                }
                short_title[k] = '\0';

                rnd_draw_text(btn_x + 4 + is_front, btn_y + (btn_h - 16) / 2 + is_front, short_title, 0x00);
                btn_x += draw_w + 3;
            }
        }
    }
}


static void rnd_draw_popup_menu(const AiePopupMenu* menu) {
    if (!menu || !menu->active || menu->count <= 0) return;
    if (menu->x + menu->w <= clip_x1 || menu->x >= clip_x2 ||
        menu->y + menu->h <= clip_y1 || menu->y >= clip_y2) return;

    // Menu background and outer 3D frame (as in the classic interface)
    rnd_fill_rect(menu->x, menu->y, menu->w, menu->h, 0x07);
    rnd_draw_bevel(menu->x, menu->y, menu->w, menu->h, 0);

    int py = menu->y + 3;
    int inner_x = menu->x + 3;
    int inner_w = menu->w - 6;

    for (int i = 0; i < menu->count; i++) {
        if (menu->items[i][0] == '-' && menu->items[i][1] == '\0') {
            // Horizontal divider (dark + light stripe)
            rnd_fill_rect(inner_x + 2, py + 2, inner_w - 4, 1, 0x08);
            rnd_fill_rect(inner_x + 2, py + 3, inner_w - 4, 1, 0x0F);
            py += 6;
        } else {
            int hovered = (i == menu->hover_idx);
            if (hovered) {
                rnd_fill_rect(inner_x, py, inner_w, 18, 0x01);
            }
            rnd_draw_text(inner_x + 8, py + 1, menu->items[i], hovered ? 0x0F : 0x00);
            py += 18;
        }
    }
}

static const uint16_t g_cursor_black[16] = {
    0x8000, 0xC000, 0xA000, 0x9000, 0x8800, 0x8400, 0x8200, 0x8100,
    0x8080, 0x8040, 0x83E0, 0x9200, 0xA900, 0xC900, 0x8480, 0x0300
};

static const uint16_t g_cursor_white[16] = {
    0x0000, 0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00,
    0x7F00, 0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0000
};

static void rnd_draw_cursor(int x, int y) {
    if (SYS_TABLE && SYS_TABLE->disp_draw_bitmap16) {
        SYS_TABLE->disp_draw_bitmap16(x, y, g_cursor_black, g_cursor_white,
                                      clip_x1, clip_y1, clip_x2, clip_y2);
    }
}

void aiernd_bind(AieRndTable* tbl) {
    if (!tbl) return;
    tbl->init               = rnd_init;
    tbl->set_clip           = rnd_set_clip;
    tbl->clear_desktop      = rnd_clear_desktop;
    tbl->fill_rect          = rnd_fill_rect;
    tbl->draw_text          = rnd_draw_text;
    tbl->draw_text_centered = rnd_draw_text_centered;
    tbl->draw_window        = rnd_draw_window;
    tbl->draw_cursor        = rnd_draw_cursor;
    tbl->draw_popup_menu    = rnd_draw_popup_menu;
}
