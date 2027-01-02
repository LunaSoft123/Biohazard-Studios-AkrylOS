#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "aieapi.h"
#include "aiernd.h"
#include "aievnt.h"
#include "aieinp.h"

#define SCREEN_W ((SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640)
#define SCREEN_H ((SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480)


static int rect_contains(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
    return (bx >= ax) && (by >= ay) && (bx + bw <= ax + aw) && (by + bh <= ay + ah);
}

static int rects_intersect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
    return (ax < bx + bw) && (ax + aw > bx) && (ay < by + bh) && (ay + ah > by);
}

static void redraw_scene_clipped(AieRndTable* rnd, AieDesktopState* desk,
                                 int cx, int cy, int cw, int ch) {
    if (cw <= 0 || ch <= 0) return;

    AieWindow* aw = 0;
    if (desk->active_win_id >= 0 && desk->active_win_id < AIE_MAX_WINDOWS) {
        AieWindow* cand = &desk->windows[desk->active_win_id];
        if (cand->active && cand->visible && !cand->minimized) aw = cand;
    }

    rnd->clear_desktop(0x03);

    for (int i = 0; i < AIE_MAX_WINDOWS; i++) {
        AieWindow* w = &desk->windows[i];
        if (!w->active || !w->visible || w->minimized || w == aw) continue;
        if (w->btn_flags & AIE_WIN_TASKBAR) continue;
        if (!rects_intersect(cx, cy, cw, ch, w->x, w->y, w->w, w->h)) continue;
        rnd->draw_window(w, 0);
    }

    if (aw && !(aw->btn_flags & AIE_WIN_TASKBAR)) {
        if (rects_intersect(cx, cy, cw, ch, aw->x, aw->y, aw->w, aw->h)) {
            rnd->draw_window(aw, 1);
        }
    }

    for (int i = 0; i < AIE_MAX_WINDOWS; i++) {
        const AieWindow* tw = &desk->windows[i];
        if (tw->active && tw->visible && (tw->btn_flags & AIE_WIN_TASKBAR)) {
            if (rects_intersect(cx, cy, cw, ch, tw->x, tw->y, tw->w, tw->h)) {
                rnd->draw_window(tw, 0);
            }
        }
    }

    if (desk->menu.active && rnd->draw_popup_menu) {
        rnd->draw_popup_menu(&desk->menu);
    }
}

static void redraw_dragged_window(AieRndTable* rnd, AieDesktopState* desk, AieWindow* w,
                                  int old_x, int old_y, int prev_mx, int prev_my, int mx, int my) {
    // 1. Free horizontal strip (top or bottom)
    if (w->y > old_y) {
        int h = w->y - old_y;
        if (h > w->h) h = w->h;
        rnd->set_clip(old_x, old_y, w->w, h);
        redraw_scene_clipped(rnd, desk, old_x, old_y, w->w, h);
    } else if (w->y < old_y) {
        int h = old_y - w->y;
        if (h > w->h) h = w->h;
        rnd->set_clip(old_x, old_y + w->h - h, w->w, h);
        redraw_scene_clipped(rnd, desk, old_x, old_y + w->h - h, w->w, h);
    }

    // 2. Freed vertical strip (without re-drawing the corner)
    int vy = (w->y > old_y) ? w->y : old_y;
    int vh = w->h - ((w->y > old_y) ? (w->y - old_y) : (old_y - w->y));
    if (vh > 0) {
        if (w->x > old_x) {
            int lw = w->x - old_x;
            if (lw > w->w) lw = w->w;
            rnd->set_clip(old_x, vy, lw, vh);
            redraw_scene_clipped(rnd, desk, old_x, vy, lw, vh);
        } else if (w->x < old_x) {
            int rw = old_x - w->x;
            if (rw > w->w) rw = w->w;
            rnd->set_clip(old_x + w->w - rw, vy, rw, vh);
            redraw_scene_clipped(rnd, desk, old_x + w->w - rw, vy, rw, vh);
        }
    }

    // 3. Draw a window in a new location and place the cursor on top
    rnd->set_clip(w->x, w->y, w->w, w->h);
    rnd->draw_window(w, 1);
    rnd->set_clip(0, 0, SCREEN_W, SCREEN_H);
    if (rnd->draw_cursor) rnd->draw_cursor(mx, my);
    (void)prev_mx;
    (void)prev_my;
}

static void process_launch_request(AieDesktopState* desk) {
    if (!desk->launch_path[0]) return;

    char path[64];
    int i = 0;
    while (desk->launch_path[i] && i < 63) {
        path[i] = desk->launch_path[i];
        i++;
    }
    path[i] = '\0';
    desk->launch_path[0] = '\0';

    if (SYS_TABLE) {
        if (SYS_TABLE->spawn_prog)         SYS_TABLE->spawn_prog(path);
        else if (SYS_TABLE->mod_load_exec) SYS_TABLE->mod_load_exec(path);
    }
}

static uint8_t g_chr_buf[32768];

int aiesrv_run(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->get_desktop) {
        __asm__ __volatile__("pause");
    }

    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
    if (!desk) return 1;

    if (desk->server_running) {
        return 0; // AIESRV is already running
    }
    desk->server_running = 1;

    AieRndTable rnd = {0};
    aiernd_bind(&rnd);
    if (!rnd.init || !rnd.init()) {
        desk->server_running = 0;
        return 1;
    }

    if (SYS_TABLE && SYS_TABLE->fs_read_file) {
        uint32_t chr_size = 0;
        if (SYS_TABLE->fs_read_file("C:\\AKRYLOS\\FONTS\\SIMP.CHR", g_chr_buf, sizeof(g_chr_buf), &chr_size) && chr_size > 0) {
            rnd_load_chr_font(g_chr_buf, chr_size);
        }
    }

    aievnt_init();

    AieInputState inp;
    aieinp_init(&inp);

    desk->dirty   = 1;
    desk->dirty_w = 0;

    while (1) {
        process_launch_request(desk);

        AieFrameFlags flags = {0};
        aieinp_process(desk, &inp, &flags);

        if (flags.did_drag && inp.drag_win_id >= 0) {
            redraw_dragged_window(&rnd, desk, &desk->windows[inp.drag_win_id],
                                  flags.drag_old_x, flags.drag_old_y,
                                  inp.prev_mx, inp.prev_my, inp.mx, inp.my);
            desk->dirty   = 0;
            desk->dirty_w = 0;
            inp.prev_mx = inp.mx;
            inp.prev_my = inp.my;
        } else if (desk->dirty) {
            int dx = 0, dy = 0, dw = SCREEN_W, dh = SCREEN_H;
            if (desk->dirty_w > 0 && desk->dirty_h > 0) {
                dx = desk->dirty_x;
                dy = desk->dirty_y;
                dw = desk->dirty_w;
                dh = desk->dirty_h;

                // Expand dirty_rect to capture the old mouse cursor without tails
                int cx1 = inp.prev_mx;
                int cy1 = inp.prev_my;
                int cx2 = inp.prev_mx + 16;
                int cy2 = inp.prev_my + 16;

                int x1 = (dx < cx1) ? dx : cx1;
                int y1 = (dy < cy1) ? dy : cy1;
                int x2 = (dx + dw > cx2) ? (dx + dw) : cx2;
                int y2 = (dy + dh > cy2) ? (dy + dh) : cy2;

                if (x1 < 0) x1 = 0;
                if (y1 < 0) y1 = 0;
                if (x2 > SCREEN_W) x2 = SCREEN_W;
                if (y2 > SCREEN_H) y2 = SCREEN_H;

                dx = x1;
                dy = y1;
                dw = x2 - x1;
                dh = y2 - y1;
            }
            desk->dirty   = 0;
            desk->dirty_w = 0;
            desk->dirty_h = 0;

            rnd.set_clip(dx, dy, dw, dh);
            redraw_scene_clipped(&rnd, desk, dx, dy, dw, dh);
            rnd.set_clip(0, 0, SCREEN_W, SCREEN_H);

            if (rnd.draw_cursor) rnd.draw_cursor(inp.mx, inp.my);
            inp.prev_mx = inp.mx;
            inp.prev_my = inp.my;
        } else if (flags.cursor_moved) {
            rnd.set_clip(inp.prev_mx, inp.prev_my, 16, 16);
            redraw_scene_clipped(&rnd, desk, inp.prev_mx, inp.prev_my, 16, 16);
            rnd.set_clip(0, 0, SCREEN_W, SCREEN_H);
            if (rnd.draw_cursor) rnd.draw_cursor(inp.mx, inp.my);
            inp.prev_mx = inp.mx;
            inp.prev_my = inp.my;
        } else {
            __asm__ __volatile__("pause");
        }
    }

    return 0;
}
