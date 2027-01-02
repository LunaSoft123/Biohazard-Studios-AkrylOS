#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Programs/LogonService/logaklib.h"
#include "aieapi.h"
#include "aievnt.h"
#include "aieinp.h"

#define SCREEN_W ((SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640)
#define SCREEN_H ((SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480)


static void mark_dirty(AieDesktopState* d, int x, int y, int w, int h) {
    if (!d || w <= 0 || h <= 0) return;

    int x1 = (x < 0) ? 0 : x;
    int y1 = (y < 0) ? 0 : y;
    int x2 = (x + w > SCREEN_W) ? SCREEN_W : (x + w);
    int y2 = (y + h > SCREEN_H) ? SCREEN_H : (y + h);
    if (x1 >= x2 || y1 >= y2) return;

    if (!d->dirty || d->dirty_w <= 0 || d->dirty_h <= 0) {
        d->dirty   = 1;
        d->dirty_x = x1;
        d->dirty_y = y1;
        d->dirty_w = x2 - x1;
        d->dirty_h = y2 - y1;
    } else {
        int cur_x2 = d->dirty_x + d->dirty_w;
        int cur_y2 = d->dirty_y + d->dirty_h;
        if (x1 < d->dirty_x) d->dirty_x = x1;
        if (y1 < d->dirty_y) d->dirty_y = y1;
        if (x2 > cur_x2)     cur_x2     = x2;
        if (y2 > cur_y2)     cur_y2     = y2;
        d->dirty_w = cur_x2 - d->dirty_x;
        d->dirty_h = cur_y2 - d->dirty_y;
    }
}

static int resize_win_id = -1;
static int resize_edge   = 0; // 1 = right edge, 2 = bottom edge, 3 = bottom right corner

static int sb_drag_win_id  = -1;
static int sb_drag_ctrl_id = -1;
static int sb_drag_grab_y  = 0;

static uint32_t inp_tick_counter = 0;
static uint32_t last_click_tick  = 0;
static int      last_click_win   = -1;
static int      last_click_ctrl  = -1;
static int      last_click_item  = -1;

static int hit_resize_edge(const AieWindow* w, int mx, int my) {
    if (!w || w->noframe || w->maximized || !(w->btn_flags & AIE_WIN_MAXIMIZE)) return 0;
    int edge = 0;
    if (mx >= w->x + w->w - 5 && mx < w->x + w->w) edge |= 1;
    if (my >= w->y + w->h - 5 && my < w->y + w->h) edge |= 2;
    return edge;
}

static int hit_caption_btn(const AieWindow* w, int mx, int my) {
    int btn_y = w->y + 6;
    int btn_h = 14;
    int btn_w = 16;
    int cur_x = w->x + w->w - 6 - btn_w;

    if (my < btn_y || my >= btn_y + btn_h) return 0;

    if (w->btn_flags & AIE_WIN_CLOSE) {
        if (mx >= cur_x && mx < cur_x + btn_w) return 3;
        cur_x -= (btn_w + 2);
    }

    if ((!w->maximized && (w->btn_flags & AIE_WIN_MAXIMIZE)) ||
        (w->maximized && (w->btn_flags & AIE_WIN_RESTORE))) {
        if (mx >= cur_x && mx < cur_x + btn_w) return 2;
        cur_x -= (btn_w + 2);
    }

    if (w->btn_flags & AIE_WIN_MINIMIZE) {
        if (mx >= cur_x && mx < cur_x + btn_w) return 1;
    }

    return 0;
}

static int menu_hit_test(const AiePopupMenu* m, int mx, int my) {
    if (!m || !m->active || m->count <= 0) return -1;
    if (mx < m->x + 3 || mx >= m->x + m->w - 3) return -1;
    int cur_y = m->y + 4;
    for (int i = 0; i < m->count; i++) {
        int is_sep = (m->items[i][0] == '-' || m->item_ids[i] < 0);
        int ih = is_sep ? 7 : 18;
        if (my >= cur_y && my < cur_y + ih) {
            return is_sep ? -1 : i;
        }
        cur_y += ih;
    }
    return -1;
}


static int handle_menubar_click(AieWindow* w, int mx, int my) {
    if (!w || w->noframe || !w->menubar.active || w->menubar.count <= 0) return 0;

    int bar_x = w->x + 4;
    int bar_y = w->y + 22;
    int bar_w = w->w - 8;
    int bar_h = 18;

    if (mx < bar_x || mx >= bar_x + bar_w || my < bar_y || my >= bar_y + bar_h) return 0;

    int px = bar_x + 6;
    for (int i = 0; i < w->menubar.count; i++) {
        int len = 0;
        while (w->menubar.titles[i][len]) len++;
        int item_w = len * 8 + 12;

        if (px + item_w > bar_x + bar_w) break;

        if (mx >= px && mx < px + item_w) {
            w->menubar.active_idx  = i;
            w->menubar.clicked_idx = i;
            w->menubar.clicked_x   = px;
            w->menubar.clicked_y   = bar_y + bar_h;
            return 1;
        }
        px += item_w;
    }
    return 1;
}

static void update_slider_from_mouse(AieDesktopState* desk, AieWindow* w, AieControl* ctrl, int bx, int by, int mx, int my);

static void update_listview_scroll_drag(AieDesktopState* desk, AieWindow* w, AieControl* ctrl, int by, int my) {
    int inner_h = ctrl->h - 6;
    int row_h = 20;
    int vis_rows = inner_h / row_h;
    if (vis_rows < 1) vis_rows = 1;

    int max_scroll = ctrl->count - vis_rows;
    if (max_scroll <= 0) {
        if (ctrl->scroll != 0) {
            ctrl->scroll = 0;
            int bx = w->x + (w->noframe ? 0 : 4) + ctrl->x;
            mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
        }
        return;
    }

    int btn_h = 14;
    int track_y = by + 3 + btn_h;
    int track_h = inner_h - btn_h * 2;
    if (track_h <= 0) return;

    int thumb_h = (track_h * vis_rows) / ctrl->count;
    if (thumb_h < 10) thumb_h = 10;
    if (thumb_h > track_h) thumb_h = track_h;

    int travel = track_h - thumb_h;
    int new_scroll = 0;
    if (travel > 0) {
        int pos = (my - sb_drag_grab_y) - track_y;
        if (pos < 0) pos = 0;
        if (pos > travel) pos = travel;
        new_scroll = (pos * max_scroll + travel / 2) / travel;
    }

    if (new_scroll < 0) new_scroll = 0;
    if (new_scroll > max_scroll) new_scroll = max_scroll;

    if (ctrl->scroll != new_scroll) {
        ctrl->scroll = new_scroll;
        int bx = w->x + (w->noframe ? 0 : 4) + ctrl->x;
        mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
    }
}

static void resize_window_controls(AieWindow* w, int dw, int dh) {
    if (!w || (dw == 0 && dh == 0)) return;
    for (int c = 0; c < AIE_MAX_CONTROLS; c++) {
        AieControl* ctrl = &w->controls[c];
        if (ctrl->type == AIE_CTRL_PANEL) continue;
        if (ctrl->state & 0x80) continue;

        uint8_t a = ctrl->anchor ? ctrl->anchor : AIE_ANCHOR_DEFAULT;
        // Backward compatibility: If the anchor is not set explicitly, ListView and Canvas stretch by default
        if (ctrl->anchor == 0 && (ctrl->type == AIE_CTRL_CANVAS || ctrl->type == AIE_CTRL_LISTVIEW || ctrl->type == AIE_CTRL_TEXTBOX)) {
            a = AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP | AIE_ANCHOR_RIGHT | AIE_ANCHOR_BOTTOM;
        }

        if (a & AIE_ANCHOR_RIGHT) {
            if (a & AIE_ANCHOR_LEFT) {
                ctrl->w += dw;
                if (ctrl->w < 16) ctrl->w = 16;
            } else {
                ctrl->x += dw;
            }
        }
        if (a & AIE_ANCHOR_BOTTOM) {
            if (a & AIE_ANCHOR_TOP) {
                ctrl->h += dh;
                if (ctrl->h < 16) ctrl->h = 16;
            } else {
                ctrl->y += dh;
            }
        }

        if (ctrl->type == AIE_CTRL_CANVAS) {
            if (ctrl->w > 640) ctrl->w = 640;
            if (ctrl->h > 480) ctrl->h = 480;
        }
    }
}

static void handle_mouse_move(AieDesktopState* desk, AieInputState* st, AieFrameFlags* flags, int mx, int my) {
    st->mx = mx;
    st->my = my;
    flags->cursor_moved = 1;

    if (st->pressed_win_id >= 0 && st->pressed_win_id < AIE_MAX_WINDOWS &&
        st->pressed_ctrl_id >= 0 && st->pressed_ctrl_id < AIE_MAX_CONTROLS) {
        AieWindow* pw = &desk->windows[st->pressed_win_id];
        AieControl* pc = &pw->controls[st->pressed_ctrl_id];
        if (pw->active && pc->active && pc->type == AIE_CTRL_SLIDER) {
            int bx = pw->x + (pw->noframe ? 0 : 4) + pc->x;
            int by = pw->y + (pw->noframe ? 0 : (25 + (pw->menubar.active ? 18 : 0))) + pc->y;
            update_slider_from_mouse(desk, pw, pc, bx, by, mx, my);
            pw->clicked_ctrl_id = st->pressed_ctrl_id;
            return;
        }
    }

    if (sb_drag_win_id >= 0 && sb_drag_win_id < AIE_MAX_WINDOWS &&
        sb_drag_ctrl_id >= 0 && sb_drag_ctrl_id < AIE_MAX_CONTROLS) {
        AieWindow* sw = &desk->windows[sb_drag_win_id];
        AieControl* sc = &sw->controls[sb_drag_ctrl_id];
        if (sw->active && sc->active && sc->type == AIE_CTRL_LISTVIEW) {
            int by = sw->y + (sw->noframe ? 0 : (25 + (sw->menubar.active ? 18 : 0))) + sc->y;
            update_listview_scroll_drag(desk, sw, sc, by, my);
            return;
        }
    }

    if (resize_win_id >= 0 && resize_win_id < AIE_MAX_WINDOWS) {
        AieWindow* w = &desk->windows[resize_win_id];
        if (w->active && w->visible && !w->maximized) {
            int old_w = w->w;
            int old_h = w->h;
            int nw = old_w;
            int nh = old_h;

            int bottom_limit = SCREEN_H;
            for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
                if (desk->windows[t].active && desk->windows[t].visible &&
                    (desk->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
                    if (desk->windows[t].y < bottom_limit) bottom_limit = desk->windows[t].y;
                }
            }

            if (resize_edge & 1) {
                nw = mx - w->x;
                if (nw < 120) nw = 120;
                if (w->x + nw > SCREEN_W) nw = SCREEN_W - w->x;
            }
            if (resize_edge & 2) {
                nh = my - w->y;
                if (nh < 70) nh = 70;
                if (w->y + nh > bottom_limit) nh = bottom_limit - w->y;
            }

            if (nw != old_w || nh != old_h) {
                int max_dirty_w = (nw > old_w) ? nw : old_w;
                int max_dirty_h = (nh > old_h) ? nh : old_h;
                w->w = nw;
                w->h = nh;
                resize_window_controls(w, nw - old_w, nh - old_h);
                mark_dirty(desk, w->x, w->y, max_dirty_w, max_dirty_h);
                flags->cursor_moved = 1;
            }
        }
        return;
    }

    if (desk->menu.active) {
        int nh = menu_hit_test(&desk->menu, mx, my);
        if (nh != desk->menu.hover_idx) {
            desk->menu.hover_idx = nh;
            mark_dirty(desk, desk->menu.x, desk->menu.y, desk->menu.w, desk->menu.h);
        }
    }

    if (st->drag_win_id >= 0 && st->drag_win_id < AIE_MAX_WINDOWS) {
        AieWindow* w = &desk->windows[st->drag_win_id];
        if (w->active && w->visible) {
            if (!flags->did_drag) {
                flags->drag_old_x = w->x;
                flags->drag_old_y = w->y;
            }
            int nx = mx - st->drag_off_x;
            int ny = my - st->drag_off_y;

            if (nx < -(w->w - 32)) nx = -(w->w - 32);
            if (nx > SCREEN_W - 32) nx = SCREEN_W - 32;
            if (ny < 0) ny = 0;
            if (ny > SCREEN_H - 22) ny = SCREEN_H - 22;

            if (nx != w->x || ny != w->y) {
                w->x = nx;
                w->y = ny;
                flags->did_drag     = 1;
                flags->cursor_moved = 0;
            }
        }
    }
}

static void update_slider_from_mouse(AieDesktopState* desk, AieWindow* w, AieControl* ctrl, int bx, int by, int mx, int my) {
    int max_v = (ctrl->count > 0) ? ctrl->count : 100;
    int new_v = 0;

    if (ctrl->w >= ctrl->h) {
        int track_x = bx + 4;
        int track_w = ctrl->w - 8;
        int knob_w  = 10;
        int travel  = track_w - knob_w;
        if (travel <= 0) {
            new_v = 0;
        } else {
            int pos = mx - track_x - (knob_w / 2);
            if (pos < 0) pos = 0;
            if (pos > travel) pos = travel;
            new_v = (pos * max_v + travel / 2) / travel;
        }
    } else {
        int track_y = by + 4;
        int track_h = ctrl->h - 8;
        int knob_h  = 10;
        int travel  = track_h - knob_h;
        if (travel <= 0) {
            new_v = 0;
        } else {
            int pos = my - track_y - (knob_h / 2);
            if (pos < 0) pos = 0;
            if (pos > travel) pos = travel;
            new_v = (pos * max_v + travel / 2) / travel;
        }
    }

    if (new_v < 0) new_v = 0;
    if (new_v > max_v) new_v = max_v;

    if (ctrl->val != new_v) {
        ctrl->val = new_v;
        mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
    }
}

static void handle_mouse_down(AieDesktopState* desk, AieInputState* st, int mx, int my) {
    st->mx = mx;
    st->my = my;

    if (desk->menu.active) {
        int hit_item = menu_hit_test(&desk->menu, mx, my);
        int owid = desk->menu.owner_win_id;
        if (owid >= 0 && owid < AIE_MAX_WINDOWS && desk->windows[owid].active) {
            AieWindow* ow = &desk->windows[owid];
            if (ow->menubar.active && ow->menubar.active_idx >= 0) {
                ow->menubar.active_idx = -1;
                mark_dirty(desk, ow->x + 4, ow->y + 22, ow->w - 8, 18);
            }
        }
        mark_dirty(desk, desk->menu.x, desk->menu.y, desk->menu.w, desk->menu.h);
        desk->menu.active = 0;
        if (hit_item >= 0) {
            desk->menu.clicked_item_id = desk->menu.item_ids[hit_item];
        }
        return;
    }

    int hit_win = -1;

    // 1. First, check the pull-down taskbar (it's always accessible from the bottom)
    for (int i = AIE_MAX_WINDOWS - 1; i >= 0; i--) {
        AieWindow* tw = &desk->windows[i];
        if (tw->active && tw->visible && (tw->btn_flags & AIE_WIN_TASKBAR)) {
            if (mx >= tw->x && mx < tw->x + tw->w && my >= tw->y && my < tw->y + tw->h) {
                hit_win = i;
                break;
            }
        }
    }

    // 2. Then the active window (if it is not minimized)
    if (hit_win < 0 && desk->active_win_id >= 0 && desk->active_win_id < AIE_MAX_WINDOWS) {
        AieWindow* aw = &desk->windows[desk->active_win_id];
        if (aw->active && aw->visible && !aw->minimized &&
            mx >= aw->x && mx < aw->x + aw->w &&
            my >= aw->y && my < aw->y + aw->h) {
            hit_win = desk->active_win_id;
        }
    }

    // 3. Other visible and uncollapsed windows from top to bottom
    if (hit_win < 0) {
        for (int i = AIE_MAX_WINDOWS - 1; i >= 0; i--) {
            AieWindow* w = &desk->windows[i];
            if (w->active && w->visible && !w->minimized &&
                mx >= w->x && mx < w->x + w->w &&
                my >= w->y && my < w->y + w->h) {
                hit_win = i;
                break;
            }
        }
    }

    if (hit_win < 0) return;

    int prev_active = desk->active_win_id;
    AieWindow* w = &desk->windows[hit_win];

    // The taskbar does not intercept the blue title of the active application window
    if (!(w->btn_flags & AIE_WIN_TASKBAR) && prev_active != hit_win) {
        desk->active_win_id = hit_win;
        if (!w->noframe) {
            mark_dirty(desk, w->x, w->y, w->w, 24);
        }
        if (prev_active >= 0 && prev_active < AIE_MAX_WINDOWS &&
            desk->windows[prev_active].active && desk->windows[prev_active].visible) {
            AieWindow* pw = &desk->windows[prev_active];
            if (!pw->noframe) {
                mark_dirty(desk, pw->x, pw->y, pw->w, 24);
            }
        }
        for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
            if (desk->windows[t].active && desk->windows[t].visible && (desk->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
                mark_dirty(desk, desk->windows[t].x, desk->windows[t].y, desk->windows[t].w, desk->windows[t].h);
            }
        }
    }

    int r_edge = hit_resize_edge(w, mx, my);
    if (r_edge > 0) {
        resize_win_id = hit_win;
        resize_edge   = r_edge;
        return;
    }

    if (!w->noframe && my >= w->y && my < w->y + 22) {
        int cap_btn = hit_caption_btn(w, mx, my);
        if (cap_btn == 3) {
            w->pressed_cap_btn  = 3;
            st->pressed_win_id  = hit_win;
            st->pressed_cap_btn = 3;
            mark_dirty(desk, w->x, w->y, w->w, 24);
            return;
        }
        if (cap_btn == 2) {
            int old_w = w->w;
            int old_h = w->h;
            mark_dirty(desk, w->x, w->y, w->w, w->h);
            if (!w->maximized) {
                w->saved_x = w->x;
                w->saved_y = w->y;
                w->saved_w = w->w;
                w->saved_h = w->h;

                int max_h = SCREEN_H;
                for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
                    if (desk->windows[t].active && desk->windows[t].visible &&
                        (desk->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
                        if (desk->windows[t].y < max_h) max_h = desk->windows[t].y;
                    }
                }

                w->x = 0;
                w->y = 0;
                w->w = SCREEN_W;
                w->h = max_h;
                w->maximized = 1;
                w->btn_flags = (w->btn_flags & ~AIE_WIN_MAXIMIZE) | AIE_WIN_RESTORE;
            } else {
                w->x = w->saved_x;
                w->y = w->saved_y;
                w->w = w->saved_w;
                w->h = w->saved_h;
                w->maximized = 0;
                w->btn_flags = (w->btn_flags & ~AIE_WIN_RESTORE) | AIE_WIN_MAXIMIZE;
            }
            resize_window_controls(w, w->w - old_w, w->h - old_h);
            mark_dirty(desk, w->x, w->y, w->w, w->h);
            return;
        }
        if (cap_btn == 1) {
            mark_dirty(desk, w->x, w->y, w->w, w->h);
            w->minimized = 1;
            if (desk->active_win_id == hit_win) {
                desk->active_win_id = -1;
            }
            for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
                if (desk->windows[t].active && desk->windows[t].visible && (desk->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
                    mark_dirty(desk, desk->windows[t].x, desk->windows[t].y, desk->windows[t].w, desk->windows[t].h);
                }
            }
            return;
        }

        if (!w->maximized) {
            st->drag_win_id = hit_win;
            st->drag_off_x  = mx - w->x;
            st->drag_off_y  = my - w->y;
        }
        return;
    }

    if (handle_menubar_click(w, mx, my)) {
        return;
    }

    int client_x = w->x + (w->noframe ? 0 : 4);
    int client_y = w->y + (w->noframe ? 0 : (25 + (w->menubar.active ? 18 : 0)));

    for (int c = 0; c < AIE_MAX_CONTROLS; c++) {
        AieControl* ctrl = &w->controls[c];
        if (!ctrl->active) continue;

        int bx = client_x + ctrl->x;
        int by = client_y + ctrl->y;

        if (mx >= bx && mx < bx + ctrl->w && my >= by && my < by + ctrl->h) {
            if (ctrl->type == AIE_CTRL_TABS) {
            if (my >= by + 22) continue; /* click below the roots - skip to the elements inside the tab */
            int cur_x = bx + 2;
            for (int i = 0; i < ctrl->count; i++) {
                int len = 0;
                while (ctrl->list_items[i][len]) len++;
                int tw = len * 8 + 16;
                if (cur_x + tw > bx + ctrl->w) break;
                if (mx >= cur_x && mx < cur_x + tw) {
                    if (ctrl->val != i) {
                        ctrl->val = i;
                        w->clicked_ctrl_id = c;
                        mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
                    }
                    break;
                }
                cur_x += tw + 1;
            }
            break;
        } else if (ctrl->type == AIE_CTRL_BUTTON) {
                ctrl->state = 1;
                st->pressed_win_id  = hit_win;
                st->pressed_ctrl_id = c;
                st->pressed_cap_btn = 0;
                mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
        } else if (ctrl->type == AIE_CTRL_EDIT) {
            for (int k = 0; k < AIE_MAX_CONTROLS; k++) {
                if (w->controls[k].active && (w->controls[k].type == AIE_CTRL_EDIT || w->controls[k].type == AIE_CTRL_TEXTBOX) && (w->controls[k].state & 1)) {
                    w->controls[k].state &= ~1;
                    mark_dirty(desk, client_x + w->controls[k].x, client_y + w->controls[k].y,
                               w->controls[k].w, w->controls[k].h);
                }
            }
            ctrl->state = 1;
            w->clicked_ctrl_id = c;
            mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
        } else if (ctrl->type == AIE_CTRL_TEXTBOX) {
            for (int k = 0; k < AIE_MAX_CONTROLS; k++) {
                if (w->controls[k].active && (w->controls[k].type == AIE_CTRL_EDIT || w->controls[k].type == AIE_CTRL_TEXTBOX) && (w->controls[k].state & 1)) {
                    w->controls[k].state &= ~1;
                    mark_dirty(desk, client_x + w->controls[k].x, client_y + w->controls[k].y,
                               w->controls[k].w, w->controls[k].h);
                }
            }
            ctrl->state |= 1; // set focus without touching the readonly bit (state & 2)

            int sb_w = 14;
            int inner_x = bx + 4;
            int inner_y = by + 4;
            int inner_w = ctrl->w - 8 - sb_w;
            int inner_h = ctrl->h - 8;
            int sb_x = bx + ctrl->w - 3 - sb_w;
            int btn_h = 14;

            /* Click on the scrollbar buttons up/down */
            if (mx >= sb_x && mx < sb_x + sb_w && my >= inner_y && my < inner_y + inner_h) {
                if (my < inner_y + btn_h) {
                    if (ctrl->scroll > 0) ctrl->scroll--;
                } else if (my >= inner_y + inner_h - btn_h) {
                    ctrl->scroll++;
                }
            } else if (ctrl->canvas_buf && mx >= inner_x && mx < inner_x + inner_w && my >= inner_y && my < inner_y + inner_h) {
                /* Positioning the cursor by clicking the mouse in the text */
                const char* buf = (const char*)ctrl->canvas_buf;
                int cols = (inner_w / 8 > 0) ? (inner_w / 8) : 1;
                int target_line = ctrl->scroll + (my - inner_y) / 16;
                int target_col  = (mx - inner_x + 4) / 8;
                int line = 0, col = 0, i = 0;
                while (buf[i]) {
                    if (line == target_line && col >= target_col) break;
                    if (buf[i] == '\n') {
                        if (line == target_line) break;
                        line++;
                        col = 0;
                    } else {
                        if (col >= cols) {
                            if (line == target_line) break;
                            line++;
                            col = 0;
                        }
                        col++;
                    }
                    i++;
                }
                ctrl->val = i;
            }
            w->clicked_ctrl_id = c;
            mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
            } else if (ctrl->type == AIE_CTRL_CHECKBOX) {
                ctrl->val = !ctrl->val;
                w->clicked_ctrl_id = c;
                mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
            } else if (ctrl->type == AIE_CTRL_RADIO) {
                for (int k = 0; k < AIE_MAX_CONTROLS; k++) {
                    if (w->controls[k].active && w->controls[k].type == AIE_CTRL_RADIO && w->controls[k].val) {
                        w->controls[k].val = 0;
                        mark_dirty(desk, client_x + w->controls[k].x, client_y + w->controls[k].y,
                                   w->controls[k].w, w->controls[k].h);
                    }
                }
                ctrl->val = 1;
                w->clicked_ctrl_id = c;
                mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
            } else if (ctrl->type == AIE_CTRL_SLIDER) {
                ctrl->state = 1;
                st->pressed_win_id  = hit_win;
                st->pressed_ctrl_id = c;
                update_slider_from_mouse(desk, w, ctrl, bx, by, mx, my);
                w->clicked_ctrl_id = c;
            } else if (ctrl->type == AIE_CTRL_LISTVIEW) {
                int sb_w = 14;
                int inner_x = bx + 3;
                int inner_y = by + 3;
                int inner_w = ctrl->w - 6 - sb_w;
                int inner_h = ctrl->h - 6;
                if (inner_w < 10) inner_w = 10;

                int row_h = 20;
                int vis_rows = inner_h / row_h;
                if (vis_rows < 1) vis_rows = 1;

                int max_scroll = ctrl->count - vis_rows;
                if (max_scroll < 0) max_scroll = 0;

                int sb_x = bx + ctrl->w - 3 - sb_w;
                int btn_h = 14;

                uint32_t now_tick = inp_tick_counter;

                // 1. Click on the vertical scrollbar area on the right
                if (mx >= sb_x && mx < sb_x + sb_w && my >= inner_y && my < inner_y + inner_h) {
                    if (my < inner_y + btn_h) {
                        if (ctrl->scroll > 0) ctrl->scroll--;
                    } else if (my >= inner_y + inner_h - btn_h) {
                        if (ctrl->scroll < max_scroll) ctrl->scroll++;
                    } else if (max_scroll > 0) {
                        int track_y = inner_y + btn_h;
                        int track_h = inner_h - btn_h * 2;
                        int thumb_h = (track_h * vis_rows) / ctrl->count;
                        if (thumb_h < 10) thumb_h = 10;
                        if (thumb_h > track_h) thumb_h = track_h;
                        int travel = track_h - thumb_h;
                        int thumb_y = track_y + ((travel > 0) ? (travel * ctrl->scroll) / max_scroll : 0);

                        if (my >= thumb_y && my < thumb_y + thumb_h) {
                            sb_drag_win_id  = hit_win;
                            sb_drag_ctrl_id = c;
                            sb_drag_grab_y  = my - thumb_y;
                        } else if (my < thumb_y) {
                            ctrl->scroll -= vis_rows;
                            if (ctrl->scroll < 0) ctrl->scroll = 0;
                        } else {
                            ctrl->scroll += vis_rows;
                            if (ctrl->scroll > max_scroll) ctrl->scroll = max_scroll;
                        }
                    }
                    last_click_win = -1;
                    mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
                }
                // 2. Click on the list lines (selection + double-click)
                else if (mx >= inner_x && mx < inner_x + inner_w && my >= inner_y && my < inner_y + inner_h) {
                    int rel_row = (my - inner_y) / row_h;
                    int idx = ctrl->scroll + rel_row;
                    if (idx >= 0 && idx < ctrl->count) {
                        ctrl->val = idx;
                        w->clicked_ctrl_id = c;

                        if (last_click_win == hit_win &&
                            last_click_ctrl == c &&
                            last_click_item == idx &&
                            (now_tick - last_click_tick) <= 200000) {
                            w->dblclicked_ctrl_id = c;
                            last_click_win = -1;
                        } else {
                            last_click_win  = hit_win;
                            last_click_ctrl = c;
                            last_click_item = idx;
                            last_click_tick = now_tick;
                        }
                        mark_dirty(desk, bx, by, ctrl->w, ctrl->h);
                    }
                }
            }
            break;
        }
    }

    // Клик по кнопкам открытых/свёрнутых окон на панели задач (разворачивание / фокусировка)
    if ((w->btn_flags & AIE_WIN_TASKBAR) && my >= w->y + 4 && my < w->y + w->h - 3) {
        int cur_x = w->x + 62;
        int btn_w = 96;
        for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
            if (!desk->windows[t].active || !desk->windows[t].visible) continue;
            if (desk->windows[t].btn_flags & AIE_WIN_TASKBAR) continue;
            if (cur_x + btn_w > w->x + w->w - 66) break;

            if (mx >= cur_x && mx < cur_x + btn_w) {
                AieWindow* target = &desk->windows[t];
                if (target->minimized) {
                    target->minimized = 0;
                    desk->active_win_id = t;
                    mark_dirty(desk, target->x, target->y, target->w, target->h);
                } else if (desk->active_win_id == t) {
                    mark_dirty(desk, target->x, target->y, target->w, target->h);
                    target->minimized = 1;
                    desk->active_win_id = -1;
                } else {
                    desk->active_win_id = t;
                    if (!target->noframe) mark_dirty(desk, target->x, target->y, target->w, 24);
                }
                mark_dirty(desk, w->x, w->y, w->w, w->h);
                break;
            }
            cur_x += btn_w + 3;
        }
    }
}

static void handle_mouse_up(AieDesktopState* desk, AieInputState* st, int mx, int my) {
    st->mx = mx;
    st->my = my;
    st->drag_win_id = -1;
    resize_win_id   = -1;
    resize_edge     = 0;
    sb_drag_win_id  = -1;
    sb_drag_ctrl_id = -1;

       if (st->pressed_win_id >= 0 && st->pressed_win_id < AIE_MAX_WINDOWS && st->pressed_cap_btn == 3) {
        AieWindow* cw = &desk->windows[st->pressed_win_id];
        if (cw->active && cw->visible && !cw->noframe) {
            cw->pressed_cap_btn = 0;
            mark_dirty(desk, cw->x, cw->y, cw->w, 24);

            if (my >= cw->y && my < cw->y + 22 &&
                hit_caption_btn(cw, mx, my) == 3 && st->pressed_cap_btn == 3) {
                mark_dirty(desk, cw->x, cw->y, cw->w, cw->h);
                cw->active  = 0;
                cw->visible = 0;
                if (desk->active_win_id == st->pressed_win_id) {
                    desk->active_win_id = -1;
                }
                for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
                    if (desk->windows[t].active && desk->windows[t].visible &&
                        (desk->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
                        mark_dirty(desk, desk->windows[t].x, desk->windows[t].y,
                                   desk->windows[t].w, desk->windows[t].h);
                    }
                }
            }
        }
        st->pressed_cap_btn = 0;
        st->pressed_win_id  = -1;
        return;
    }

    if (st->pressed_win_id >= 0 && st->pressed_win_id < AIE_MAX_WINDOWS &&
        st->pressed_ctrl_id >= 0 && st->pressed_ctrl_id < AIE_MAX_CONTROLS) {
        AieWindow* w = &desk->windows[st->pressed_win_id];
        AieControl* ctrl = &w->controls[st->pressed_ctrl_id];

        if (w->active && ctrl->active) {
            int bx = w->x + (w->noframe ? 0 : 4) + ctrl->x;
            int by = w->y + (w->noframe ? 0 : (25 + (w->menubar.active ? 18 : 0))) + ctrl->y;

            ctrl->state = 0;
            mark_dirty(desk, bx, by, ctrl->w, ctrl->h);

            if (ctrl->type == AIE_CTRL_BUTTON &&
                mx >= bx && mx < bx + ctrl->w && my >= by && my < by + ctrl->h) {
                w->clicked_ctrl_id = st->pressed_ctrl_id;
            }
        }
    }

    st->pressed_win_id  = -1;
    st->pressed_ctrl_id = -1;
}

static void handle_key_down(AieDesktopState* desk, char ascii, uint8_t scancode) {
    if (desk->active_win_id < 0 || desk->active_win_id >= AIE_MAX_WINDOWS) return;
    AieWindow* w = &desk->windows[desk->active_win_id];
    if (!w->active || !w->visible) return;

    char ch = ascii;
    if (scancode == 0x0E) ch = '\b';
    else if (scancode == 0x1C) ch = '\n';

    if (ch != 0) {
        uint8_t next_head = (uint8_t)((w->key_head + 1) & 31);
        if (next_head != w->key_tail) {
            w->key_buf[w->key_head] = ch;
            w->key_head = next_head;
        }
    }

    int client_x = w->x + (w->noframe ? 0 : 4);
    int client_y = w->y + (w->noframe ? 0 : (25 + (w->menubar.active ? 18 : 0)));

    for (int c = 0; c < AIE_MAX_CONTROLS; c++) {
        AieControl* ctrl = &w->controls[c];
        if (!ctrl->active || ctrl->type != AIE_CTRL_TEXTBOX || !(ctrl->state & 1)) continue;
        if (!ctrl->canvas_buf || ctrl->count <= 1) break;

        char* buf = (char*)ctrl->canvas_buf;
        int cap = ctrl->count;
        int readonly = (ctrl->state & 2) ? 1 : 0;

        int len = 0;
        while (len < cap - 1 && buf[len]) len++;
        buf[len] = '\0';

        int cur = ctrl->val;
        if (cur < 0) cur = 0;
        if (cur > len) cur = len;

        /* Navigation arrows and scrolling (work even in ReadOnly mode!) */
        if (scancode == 0x4B) { // Left
            if (cur > 0) cur--;
        } else if (scancode == 0x4D) { // Right
            if (cur < len) cur++;
        } else if (scancode == 0x48) { // Up
            if (readonly) {
                if (ctrl->scroll > 0) ctrl->scroll--;
            } else {
                while (cur > 0 && buf[cur - 1] != '\n') cur--;
                if (cur > 0) {
                    cur--;
                    while (cur > 0 && buf[cur - 1] != '\n') cur--;
                }
            }
        } else if (scancode == 0x50) { // Down
            if (readonly) {
                ctrl->scroll++;
            } else {
                while (cur < len && buf[cur] != '\n') cur++;
                if (cur < len) cur++;
            }
        } else if (!readonly) {
            /* Editing is only allowed if NOT ReadOnly */
            if (ch == '\b') {
                if (cur > 0) {
                    for (int k = cur - 1; k < len; k++) {
                        buf[k] = buf[k + 1];
                    }
                    cur--;
                    len--;
                }
            } else if (ch == '\n' || ch == '\r' || (ch >= 32 && ch <= 126)) {
                char ins = (ch == '\r') ? '\n' : ch;
                if (len < cap - 1) {
                    for (int k = len; k >= cur; k--) {
                        buf[k + 1] = buf[k];
                    }
                    buf[cur] = ins;
                    cur++;
                    len++;
                }
            }
        }

        ctrl->val = cur;

        /* Auto scroll after cursor while typing */
        if (!readonly) {
            int cols = ((ctrl->w - 22) / 8 > 0) ? ((ctrl->w - 22) / 8) : 1;
            int vis_rows = ((ctrl->h - 8) / 16 > 0) ? ((ctrl->h - 8) / 16) : 1;
            int cur_line = 0, col = 0;
            for (int i = 0; i < cur; i++) {
                if (buf[i] == '\n') { cur_line++; col = 0; }
                else {
                    if (col >= cols) { cur_line++; col = 0; }
                    col++;
                }
            }
            if (cur_line < ctrl->scroll) ctrl->scroll = cur_line;
            if (cur_line >= ctrl->scroll + vis_rows) ctrl->scroll = cur_line - vis_rows + 1;
        }

        mark_dirty(desk, client_x + ctrl->x, client_y + ctrl->y, ctrl->w, ctrl->h);
        break;
    }
}

void aieinp_init(AieInputState* st) {
    if (!st) return;
    st->mx              = SCREEN_W / 2;
    st->my              = SCREEN_H / 2;
    st->prev_mx         = st->mx;
    st->prev_my         = st->my;
    st->drag_win_id     = -1;
    st->drag_off_x      = 0;
    st->drag_off_y      = 0;
    st->pressed_win_id  = -1;
    st->pressed_ctrl_id = -1;
    st->pressed_cap_btn = 0;
    resize_win_id       = -1;
    resize_edge         = 0;
    sb_drag_win_id      = -1;
    sb_drag_ctrl_id     = -1;
}

static void handle_right_click(AieDesktopState* desk, AieInputState* st, int mx, int my) {
    st->mx = mx;
    st->my = my;

    // If the context menu is open, close it when clicking past it
    if (desk->menu.active) {
        mark_dirty(desk, desk->menu.x, desk->menu.y, desk->menu.w, desk->menu.h);
        desk->menu.active = 0;
    }

    int hit_win = -1;
    // 1. First, we check the active window (if it is not minimized or on the taskbar)
    if (desk->active_win_id >= 0 && desk->active_win_id < AIE_MAX_WINDOWS) {
        AieWindow* aw = &desk->windows[desk->active_win_id];
        if (aw->active && aw->visible && !aw->minimized && !(aw->btn_flags & AIE_WIN_TASKBAR)) {
            if (mx >= aw->x && mx < aw->x + aw->w && my >= aw->y && my < aw->y + aw->h) {
                hit_win = desk->active_win_id;
            }
        }
    }

    // 2. Остальные видимые и несвёрнутые окна сверху вниз (кроме панели задач)
    if (hit_win < 0) {
        for (int i = AIE_MAX_WINDOWS - 1; i >= 0; i--) {
            AieWindow* w = &desk->windows[i];
            if (w->active && w->visible && !w->minimized && !(w->btn_flags & AIE_WIN_TASKBAR)) {
                if (mx >= w->x && mx < w->x + w->w && my >= w->y && my < w->y + w->h) {
                    hit_win = i;
                    break;
                }
            }
        }
    }

    // 3. If you click on an empty desktop, we pass the event to the desktop window (DESKTOP.PRG)
    if (hit_win < 0) {
        for (int i = 0; i < AIE_MAX_WINDOWS; i++) {
            AieWindow* w = &desk->windows[i];
            if (w->active && w->visible && w->noframe && !(w->btn_flags & AIE_WIN_TASKBAR)) {
                hit_win = i;
                break;
            }
        }
    }

    if (hit_win >= 0 && hit_win < AIE_MAX_WINDOWS) {
        AieWindow* w = &desk->windows[hit_win];
        w->rclick_pending = 1;
        w->rclick_x = mx;
        w->rclick_y = my;
    }
}

static uint8_t cad_ctrl_down = 0;
static uint8_t cad_alt_down  = 0;

void aieinp_process(AieDesktopState* desk, AieInputState* st, AieFrameFlags* flags) {
    inp_tick_counter++;
    AieEvent evt;
    while (aievnt_poll(&evt)) {
        if (evt.type == AIE_EVT_MOUSE_MOVE) {
            handle_mouse_move(desk, st, flags, evt.mouse_x, evt.mouse_y);
        } else if (evt.type == AIE_EVT_MOUSE_DOWN) {
            if (evt.changed_button == 1) {
                handle_mouse_down(desk, st, evt.mouse_x, evt.mouse_y);
            } else if (evt.changed_button == 2) {
                handle_right_click(desk, st, evt.mouse_x, evt.mouse_y);
            }
        } else if (evt.type == AIE_EVT_MOUSE_UP) {
            if (evt.changed_button == 1) {
                handle_mouse_up(desk, st, evt.mouse_x, evt.mouse_y);
            }
        } else if (evt.type == AIE_EVT_KEY_DOWN) {
            if ((uint8_t)evt.key_char == 0x84) {
                if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC && LOGAKLIB->session_id == 1) {
                    if (desk && desk->launch_path[0] == '\0') {
                        const char* p = "C:\\AKRYLOS\\TASKMAN.PRG";
                        int i = 1;
                        while (p[i] && i < 63) {
                            desk->launch_path[i] = p[i];
                            i++;
                        }
                        desk->launch_path[i] = '\0';
                        __asm__ __volatile__("" ::: "memory");
                        desk->launch_path[0] = p[0];
                    }
                }
                continue;
            }
            handle_key_down(desk, evt.key_char, evt.key_scancode);
        } else if (evt.type == AIE_EVT_KEY_UP) {
            if (evt.key_scancode == 0x1D) cad_ctrl_down = 0;
            else if (evt.key_scancode == 0x38) cad_alt_down = 0;
        }
    }
}
