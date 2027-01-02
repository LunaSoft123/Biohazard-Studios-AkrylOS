#include <stdint.h>
#include "aieapi.h"
#include "../Akrylkernel/akrnlib.h"
#include "../Akrylkernel/systable.h"

#define AIE_DESKTOP_MAGIC 0x30454941 // 'AIE0'

#ifndef AIE_MAX_CANVASES
#define AIE_MAX_CANVASES 4
#endif

#define AIE_CANVAS_MAX_W 640
#define AIE_CANVAS_MAX_H 480
#ifndef AIE_CANVAS_SIZE
#define AIE_CANVAS_SIZE (AIE_CANVAS_MAX_W * AIE_CANVAS_MAX_H)
#endif

static AieDesktopState* g_desktop = 0;
static uint8_t g_canvas_pool[AIE_MAX_CANVASES][AIE_CANVAS_SIZE];
static uint8_t g_canvas_used[AIE_MAX_CANVASES];

void* memset(void* dst, int val, unsigned int count) {
    uint8_t* p = (uint8_t*)dst;
    while (count--) *p++ = (uint8_t)val;
    return dst;
}

static void copy_str(char* dst, const char* src, int max) {
    int i = 0;
    if (src) while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int str_len(const char* s) {
    int n = 0;
    if (s) while (s[n]) n++;
    return n;
}

static AieDesktopState* desk_ptr(void) {
    if (!g_desktop) {
        if (SYS_TABLE && SYS_TABLE->kmalloc) {
            g_desktop = (AieDesktopState*)SYS_TABLE->kmalloc(sizeof(AieDesktopState));
        } else if (AKRNLIB && AKRNLIB->malloc) {
            g_desktop = (AieDesktopState*)AKRNLIB->malloc(sizeof(AieDesktopState));
        }
        if (g_desktop) {
            memset(g_desktop, 0, sizeof(AieDesktopState));
        }
    }
    if (g_desktop && g_desktop->magic != AIE_DESKTOP_MAGIC) {
        g_desktop->magic = AIE_DESKTOP_MAGIC;
        g_desktop->dirty = 1;
        g_desktop->dirty_w = 0;
        g_desktop->active_win_id = -1;
    }
    return g_desktop;
}

static AieWindow* win_ptr(int id) {
    AieDesktopState* d = desk_ptr();
    if (id < 0 || id >= AIE_MAX_WINDOWS || !d->windows[id].active) return 0;
    return &d->windows[id];
}

static void dirty_full(AieDesktopState* d) {
    d->dirty = 1;
    d->dirty_w = 0;
    d->dirty_h = 0;
}

static void dirty_union(AieDesktopState* d, int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;

    int scr_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    int scr_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;

    int x1 = (x < 0) ? 0 : x;
    int y1 = (y < 0) ? 0 : y;
    int x2 = (x + w > scr_w) ? scr_w : (x + w);
    int y2 = (y + h > scr_h) ? scr_h : (y + h);
    if (x1 >= x2 || y1 >= y2) return;

    if (!d->dirty) {
        d->dirty   = 1;
        d->dirty_x = x1;
        d->dirty_y = y1;
        d->dirty_w = x2 - x1;
        d->dirty_h = y2 - y1;
    } else if (d->dirty_w > 0 && d->dirty_h > 0) {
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

static void dirty_taskbars(AieDesktopState* d) {
    if (!d) return;
    for (int t = 0; t < AIE_MAX_WINDOWS; t++) {
        if (d->windows[t].active && d->windows[t].visible &&
            (d->windows[t].btn_flags & AIE_WIN_TASKBAR)) {
            dirty_union(d, d->windows[t].x, d->windows[t].y, d->windows[t].w, d->windows[t].h);
        }
    }
}

static void dirty_control(AieWindow* win, const AieControl* ctrl) {
    if (!win || !win->visible || !ctrl) return;
    AieDesktopState* d = desk_ptr();

    int ox = win->noframe ? 0 : 4;
    int oy = win->noframe ? 0 : (25 + (win->menubar.active ? 18 : 0));
    int cx = win->x + ox + ctrl->x;
    int cy = win->y + oy + ctrl->y;
    int cw = ctrl->w;
    int ch = ctrl->h;

    if (ctrl->type == AIE_CTRL_LABEL) {
        int len = 0;
        while (ctrl->text[len]) len++;
        cw = len * 8 + 8;
        ch = 16;
    }

    dirty_union(d, cx, cy, cw, ch);
}

static void* aie_get_desktop(void) { return desk_ptr(); }

static int aie_create_window(const char* title, int x, int y, int w, int h) {
    AieDesktopState* d = desk_ptr();
    int scr_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    int scr_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;

    if (x < 0) {
        x = (scr_w - w) / 2;
    } else if (x > 0 && scr_w > 640 && x + w <= 640) {
        x += (scr_w - 640) / 2;
    }

    if (y < 0) {
        y = (scr_h - h) / 2;
    } else if (y > 0 && scr_h > 480 && y + h <= 480) {
        y += (scr_h - 480) / 2;
    }

    if (x < 0) x = 0;
    if (y < 0) y = 0;

    for (int i = 0; i < AIE_MAX_WINDOWS; i++) {
        if (!d->windows[i].active) {
            AieWindow* win = &d->windows[i];
            *win = (AieWindow){0};
            win->id = i;
            win->active = 1;
            win->x = x; win->y = y; win->w = w; win->h = h;
            win->bg_color = 0x07;
            win->clicked_ctrl_id    = -1;
            win->dblclicked_ctrl_id = -1;
            copy_str(win->title, title, sizeof(win->title));
            return i;
        }
    }
    return -1;
}

static void aie_show_window(int id) {
    AieWindow* w = win_ptr(id);
    AieDesktopState* d = desk_ptr();
    if (!w || !d) return;
    w->visible = 1;
    w->minimized = 0;
    d->active_win_id = id;
    d->dirty = 1;
    d->dirty_w = 0;
    d->dirty_h = 0;
}

static void aie_close_window(int id) {
    AieWindow* w = win_ptr(id);
    if (!w) return;
    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        if (w->controls[i].active && w->controls[i].type == AIE_CTRL_CANVAS && w->controls[i].canvas_buf) {
            if (AKRNLIB && AKRNLIB->free) AKRNLIB->free(w->controls[i].canvas_buf);
            else if (SYS_TABLE && SYS_TABLE->kfree) SYS_TABLE->kfree(w->controls[i].canvas_buf);
            w->controls[i].canvas_buf = 0;
        }
    }
    int wx = w->x, wy = w->y, ww = w->w, wh = w->h;
    w->active = 0;
w->visible = 0;
AieDesktopState* d = desk_ptr();
if (d->active_win_id == id) d->active_win_id = -1;
dirty_union(d, wx, wy, ww, wh);
    dirty_taskbars(d);
}

static int aie_is_window_open(int id) { return win_ptr(id) != 0; }

static void aie_invalidate_window(int id) {
    AieWindow* w = win_ptr(id);
    if (!w || !w->visible) return;
    dirty_union(desk_ptr(), w->x, w->y, w->w, w->h);
}

static int add_ctrl(int id, int type, int x, int y, int w, int h, const char* txt) {
    AieWindow* win = win_ptr(id);
    if (!win) return -1;
    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        if (!win->controls[i].active) {
            AieControl* c = &win->controls[i];
            *c = (AieControl){0};
            c->id = i; c->active = 1; c->type = type;
            c->x = x; c->y = y; c->w = w; c->h = h;
            copy_str(c->text, txt, sizeof(c->text));
            dirty_control(win, c);
            return i;
        }
    }
    return -1;
}

static int aie_add_label(int id, int x, int y, const char* t)               { return add_ctrl(id, AIE_CTRL_LABEL, x, y, 0, 16, t); }

static int aie_add_panel(int win_id, int x, int y, int w, int h, int sunken) {
    int cid = add_ctrl(win_id, AIE_CTRL_PANEL, x, y, w, h, 0);
    if (cid < 0) return -1;
    AieWindow* win = win_ptr(win_id);
    if (win) {
        win->controls[cid].val = sunken ? 1 : 0; /* 0 = вперёд, 1 = вниз */
        dirty_control(win, &win->controls[cid]);
    }
    return cid;
}

static int aie_add_tabs(int win_id, int x, int y, int w, int h, const char** tabs, int count, int active_idx) {
    int cid = add_ctrl(win_id, AIE_CTRL_TABS, x, y, w, h, 0);
    if (cid < 0) return -1;
    AieWindow* win = win_ptr(win_id);
    if (win) {
        AieControl* c = &win->controls[cid];
        if (count < 0) count = 0;
        if (count > AIE_MAX_LIST_ITEMS) count = AIE_MAX_LIST_ITEMS;
        c->count = count;
        c->val = (active_idx >= 0 && active_idx < count) ? active_idx : 0;
        for (int i = 0; i < count; i++) {
            int j = 0;
                while (tabs && tabs[i] && tabs[i][j] && j < (int)sizeof(c->list_items[i]) - 1) {
                c->list_items[i][j] = tabs[i][j];
                j++;
            }
            c->list_items[i][j] = '\0';
        }
        dirty_control(win, c);
    }
    return cid;
}

static int aie_get_tab_index(int win_id, int ctrl_id) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return 0;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_TABS) return 0;
    return c->val;
}

static void aie_set_control_enabled(int win_id, int ctrl_id, int enabled) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active) return;
    if (enabled) {
        c->state &= (uint8_t)~0x80;
    } else {
        c->state |= 0x80;
    }
    dirty_control(win, c);
}

static int aie_add_button(int id, int x, int y, int w, int h, const char* t){ return add_ctrl(id, AIE_CTRL_BUTTON, x, y, w, h, t); }
static int aie_add_edit(int id, int x, int y, int w, int h, const char* t)  { return add_ctrl(id, AIE_CTRL_EDIT, x, y, w, h, t); }

static int aie_add_canvas(int id, int x, int y, int w, int h) {
    if (w <= 0 || h <= 0 || w > AIE_CANVAS_MAX_W || h > AIE_CANVAS_MAX_H) return -1;
    uint8_t* buf = 0;
    if (AKRNLIB && AKRNLIB->malloc) buf = (uint8_t*)AKRNLIB->malloc(AIE_CANVAS_SIZE);
    else if (SYS_TABLE && SYS_TABLE->kmalloc) buf = (uint8_t*)SYS_TABLE->kmalloc(AIE_CANVAS_SIZE);
    if (!buf) return -1;

    int cid = add_ctrl(id, AIE_CTRL_CANVAS, x, y, w, h, 0);
    if (cid < 0) {
        if (AKRNLIB && AKRNLIB->free) AKRNLIB->free(buf);
        else if (SYS_TABLE && SYS_TABLE->kfree) SYS_TABLE->kfree(buf);
        return -1;
    }

    AieControl* c = &win_ptr(id)->controls[cid];
    c->canvas_buf = buf;
    c->val        = AIE_CANVAS_MAX_W;
    for (int p = 0; p < AIE_CANVAS_SIZE; p++) buf[p] = 0;
    return cid;
}

static void aie_set_control_text(int id, int cid, const char* txt) {
    AieWindow* w = win_ptr(id);
    if (!w || cid < 0 || cid >= AIE_MAX_CONTROLS || !w->controls[cid].active) return;
    AieControl* c = &w->controls[cid];

    dirty_control(w, c);
    copy_str(c->text, txt, sizeof(c->text));
    dirty_control(w, c);
}

static void aie_canvas_fill_rect(int id, int cid, int x, int y, int w, int h, uint8_t col) {
    AieWindow* win = win_ptr(id);
    if (!win || cid < 0 || cid >= AIE_MAX_CONTROLS) return;
    AieControl* c = &win->controls[cid];
    if (!c->active || c->type != AIE_CTRL_CANVAS || !c->canvas_buf) return;
    int ox = win->noframe ? 0 : 4;
    int oy = win->noframe ? 0 : (25 + (win->menubar.active ? 18 : 0));
    int stride = (c->val > 0) ? c->val : c->w;
    int x2 = x + w, y2 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > c->w) x2 = c->w;
    if (y2 > c->h) y2 = c->h;
    for (int py = y; py < y2; py++)
        for (int px = x; px < x2; px++)
            c->canvas_buf[py * stride + px] = col & 0x0F;

    if (win->visible && x2 > x && y2 > y) {
        dirty_union(desk_ptr(), win->x + ox + c->x + x, win->y + oy + c->y + y, x2 - x, y2 - y);
    }
}

static int aie_get_clicked_control(int id) {
    AieWindow* w = win_ptr(id);
    if (!w) return -1;
    int cid = w->clicked_ctrl_id;
    w->clicked_ctrl_id = -1;
    return cid;
}

static char aie_get_char(int id) {
    AieWindow* w = win_ptr(id);
    if (!w || w->key_head == w->key_tail) return 0;
    char ch = w->key_buf[w->key_tail];
    w->key_tail = (uint8_t)((w->key_tail + 1) & 31);
    return ch;
}

static int aie_run_app(const char* path) {
    AieDesktopState* d = desk_ptr();
    if (!d || !path || !path[0] || d->launch_path[0]) return 0;
    int max_len = (int)sizeof(d->launch_path);
    int i = 1;
    while (path[i] && i < max_len - 1) {
        d->launch_path[i] = path[i];
        i++;
    }
    d->launch_path[i] = '\0';
    __asm__ __volatile__("" ::: "memory");
    d->launch_path[0] = path[0];
    return 1;
}

static void aie_set_window_noframe(int id, int noframe) {
    AieWindow* w = win_ptr(id);
    if (!w) return;
    w->noframe = noframe ? 1 : 0;
    if (w->visible) {
        aie_invalidate_window(id);
    }
}

static void aie_menu_begin(int win_id, int x, int y) {
    AieDesktopState* d = desk_ptr();
    if (d->menu.active) {
        dirty_union(d, d->menu.x, d->menu.y, d->menu.w, d->menu.h);
    }
    d->menu = (AiePopupMenu){0};
    d->menu.x               = x;
    d->menu.y               = y;
    d->menu.hover_idx       = -1;
    d->menu.owner_win_id    = win_id;
    d->menu.clicked_item_id = -1;
}

static void aie_menu_add_item(int item_id, const char* text) {
    AieDesktopState* d = desk_ptr();
    if (d->menu.count >= AIE_MAX_MENU_ITEMS) return;

    int idx = d->menu.count++;
    d->menu.item_ids[idx] = item_id;
    copy_str(d->menu.items[idx], text ? text : "-", sizeof(d->menu.items[idx]));
}

static void aie_menu_show(void) {
    AieDesktopState* d = desk_ptr();
    if (d->menu.count <= 0) return;

    int max_len = 6;
    int total_h = 6;
    for (int i = 0; i < d->menu.count; i++) {
        if (d->menu.items[i][0] == '-' && d->menu.items[i][1] == '\0') {
            total_h += 6; // Separator height
        } else {
            int len = 0;
            while (d->menu.items[i][len]) len++;
            if (len > max_len) max_len = len;
            total_h += 18; // Height of a regular item
        }
    }

    d->menu.w = max_len * 8 + 20;
    d->menu.h = total_h;

    int scr_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    int scr_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;

    if (d->menu.x + d->menu.w > scr_w) d->menu.x = scr_w - d->menu.w;
    if (d->menu.y + d->menu.h > scr_h) d->menu.y = scr_h - d->menu.h;
    if (d->menu.x < 0) d->menu.x = 0;
    if (d->menu.y < 0) d->menu.y = 0;

    d->menu.active = 1;
    dirty_union(d, d->menu.x, d->menu.y, d->menu.w, d->menu.h);
}

static int aie_get_clicked_menu_item(int win_id) {
    AieDesktopState* d = desk_ptr();
    if (d->menu.owner_win_id != win_id || d->menu.clicked_item_id < 0) return -1;
    int res = d->menu.clicked_item_id;
    d->menu.clicked_item_id = -1;
    return res;
}

static int aie_add_menubar_item(int id, const char* title) {
    AieWindow* w = win_ptr(id);
    if (!w || !title) return -1;
    if (w->menubar.count >= AIE_MAX_MENUBAR_ITEMS) return -1;

    if (!w->menubar.active) {
        w->menubar.active      = 1;
        w->menubar.clicked_idx = -1;
    }

    int idx = w->menubar.count++;
    copy_str(w->menubar.titles[idx], title, sizeof(w->menubar.titles[idx]));

    if (w->visible) {
        aie_invalidate_window(id);
    }
    return idx;
}

static int aie_get_clicked_menubar_item(int id) {
    AieWindow* w = win_ptr(id);
    if (!w || !w->menubar.active || w->menubar.clicked_idx < 0) return -1;

    int idx = w->menubar.clicked_idx;
    w->menubar.clicked_idx = -1;
    return idx;
}

static void aie_get_menubar_anchor(int id, int* out_x, int* out_y) {
    AieWindow* w = win_ptr(id);
    if (!w) return;
    if (out_x) *out_x = w->menubar.clicked_x;
    if (out_y) *out_y = w->menubar.clicked_y;
}

static int aie_add_progressbar(int win_id, int x, int y, int w, int h, int percent) {
    AieWindow* win = win_ptr(win_id);
    if (!win) return -1;
    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        if (!win->controls[i].active) {
            AieControl* c = &win->controls[i];
            c->id     = i;
            c->active = 1;
            c->type   = AIE_CTRL_PROGRESSBAR;
            c->x = x; c->y = y; c->w = w; c->h = h;
            c->val    = (percent < 0) ? 0 : (percent > 100 ? 100 : percent);
            if (win->visible) aie_invalidate_window(win_id);
            return i;
        }
    }
    return -1;
}

static void aie_set_progressbar_value(int win_id, int ctrl_id, int percent) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_PROGRESSBAR) return;
    c->val = (percent < 0) ? 0 : (percent > 100 ? 100 : percent);
    if (win->visible) aie_invalidate_window(win_id);
}

static int aie_add_listview(int win_id, int x, int y, int w, int h) {
    AieWindow* win = win_ptr(win_id);
    if (!win) return -1;
    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        if (!win->controls[i].active) {
            AieControl* c = &win->controls[i];
            c->id     = i;
            c->active = 1;
            c->type   = AIE_CTRL_LISTVIEW;
            c->x = x; c->y = y; c->w = w; c->h = h;
            c->count  = 0;
            c->val    = -1;
            c->scroll = 0;
            if (win->visible) aie_invalidate_window(win_id);
            return i;
        }
    }
    return -1;
}

static void aie_set_listview_data(int win_id, int ctrl_id, const char** items, int count, int selected_idx, int scroll) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_LISTVIEW) return;

    if (count < 0) count = 0;
    if (count > AIE_MAX_LIST_ITEMS) count = AIE_MAX_LIST_ITEMS;
    c->count  = count;
    c->val    = selected_idx;
    c->scroll = scroll;

    for (int i = 0; i < count; i++) {
        copy_str(c->list_items[i], (items && items[i]) ? items[i] : "", 32);
    }
    if (win->visible) aie_invalidate_window(win_id);
}

static void aie_set_window_buttons(int win_id, uint32_t btn_flags) {
    AieWindow* w = win_ptr(win_id);
    if (!w) return;
    w->btn_flags = btn_flags;
    if (w->visible) {
        dirty_union(desk_ptr(), w->x, w->y, w->w, 24);
    }
}

static void aie_minimize_window(int win_id) {
    AieWindow* w = win_ptr(win_id);
    if (!w || w->minimized) return;
    AieDesktopState* d = desk_ptr();
    w->minimized = 1;
    if (d->active_win_id == win_id) d->active_win_id = -1;
    dirty_union(d, w->x, w->y, w->w, w->h);
    dirty_taskbars(d);
}

static void aie_apply_anchors(AieWindow* w, int old_w, int old_h, int new_w, int new_h) {
    if (!w) return;
    int dw = new_w - old_w;
    int dh = new_h - old_h;
    if (dw == 0 && dh == 0) return;

    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        AieControl* c = &w->controls[i];
        if (!c->active) continue;
        uint8_t a = c->anchor ? c->anchor : AIE_ANCHOR_DEFAULT;

        if (a & AIE_ANCHOR_RIGHT) {
            if (a & AIE_ANCHOR_LEFT) {
                c->w += dw;
                if (c->w < 8) c->w = 8;
            } else {
                c->x += dw;
            }
        }
        if (a & AIE_ANCHOR_BOTTOM) {
            if (a & AIE_ANCHOR_TOP) {
                c->h += dh;
                if (c->h < 8) c->h = 8;
            } else {
                c->y += dh;
            }
        }
    }
}


static void aie_maximize_window(int win_id) {
    AieWindow* w = win_ptr(win_id);
    if (!w || w->maximized) return;
    AieDesktopState* d = desk_ptr();
    dirty_union(d, w->x, w->y, w->w, w->h);
    w->saved_x = w->x;
    w->saved_y = w->y;
    w->saved_w = w->w;
    w->saved_h = w->h;

    int scr_w        = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    int bottom_limit = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;
    for (int i = 0; i < AIE_MAX_WINDOWS; i++) {
        if (d->windows[i].active && d->windows[i].visible &&
            (d->windows[i].btn_flags & AIE_WIN_TASKBAR)) {
            if (d->windows[i].y < bottom_limit) bottom_limit = d->windows[i].y;
        }
    }

    int old_w = w->w;
    int old_h = w->h;
    w->x = 0;
    w->y = 0;
    w->w = scr_w;
    w->h = bottom_limit;
    aie_apply_anchors(w, old_w, old_h, w->w, w->h);
    w->maximized = 1;
    w->minimized = 0;
    d->active_win_id = win_id;
    dirty_union(d, w->x, w->y, w->w, w->h);
    dirty_taskbars(d);
}

static void aie_restore_window(int win_id) {
    AieWindow* w = win_ptr(win_id);
    if (!w) return;
    AieDesktopState* d = desk_ptr();
    if (w->minimized) {
        w->minimized = 0;
        d->active_win_id = win_id;
        dirty_union(d, w->x, w->y, w->w, w->h);
        return;
    }
    if (!w->maximized) return;
    dirty_union(d, w->x, w->y, w->w, w->h);
    int old_w = w->w;
    int old_h = w->h;
    w->x = w->saved_x;
    w->y = w->saved_y;
    w->w = w->saved_w;
    w->h = w->saved_h;
    aie_apply_anchors(w, old_w, old_h, w->w, w->h);
    w->maximized = 0;
    d->active_win_id = win_id;
    dirty_union(d, w->x, w->y, w->w, w->h);
    dirty_taskbars(d);
}

static void aie_set_control_checked(int win_id, int ctrl_id, int checked) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active) return;

    int val = checked ? 1 : 0;
    if (c->type == AIE_CTRL_RADIO && val) {
        for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
            AieControl* other = &w->controls[i];
            if (other->active && other->type == AIE_CTRL_RADIO && other->count == c->count) {
                other->val = 0;
            }
        }
    }
    c->val = val;

    if (w->visible) {
        int bx = w->x + (w->noframe ? 0 : 4) + c->x;
        int by = w->y + (w->noframe ? 0 : (25 + (w->menubar.active ? 18 : 0))) + c->y;
        dirty_union(desk_ptr(), bx, by, c->w, c->h);
    }
}

static int aie_get_control_checked(int win_id, int ctrl_id) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return 0;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active) return 0;
    if (c->type == AIE_CTRL_CHECKBOX || c->type == AIE_CTRL_RADIO || c->type == AIE_CTRL_LISTVIEW) {
        return c->val;
    }
    return 0;
}

static int aie_add_checkbox(int win_id, int x, int y, const char* text, int checked) {
    int cw = 18 + str_len(text) * 8;
    int id = add_ctrl(win_id, AIE_CTRL_CHECKBOX, x, y, cw, 16, text);
    if (id >= 0) {
        win_ptr(win_id)->controls[id].val = checked ? 1 : 0;
    }
    return id;
}

static int aie_add_radio(int win_id, int x, int y, int group_id, const char* text, int checked) {
    int cw = 18 + str_len(text) * 8;
    int id = add_ctrl(win_id, AIE_CTRL_RADIO, x, y, cw, 16, text);
    if (id >= 0) {
        AieControl* c = &win_ptr(win_id)->controls[id];
        c->count = group_id;
        if (checked) {
            aie_set_control_checked(win_id, id, 1);
        } else {
            c->val = 0;
        }
    }
    return id;
}

static int aie_add_slider(int win_id, int x, int y, int w, int h, int max_val, int cur_val) {
    if (max_val <= 0) max_val = 100;
    if (cur_val < 0) cur_val = 0;
    if (cur_val > max_val) cur_val = max_val;

    int id = add_ctrl(win_id, AIE_CTRL_SLIDER, x, y, w, h, "");
    if (id >= 0) {
        AieControl* c = &win_ptr(win_id)->controls[id];
        c->count = max_val;
        c->val   = cur_val;
    }
    return id;
}

static int aie_get_slider_value(int win_id, int ctrl_id) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return 0;
    if (!w->controls[ctrl_id].active || w->controls[ctrl_id].type != AIE_CTRL_SLIDER) return 0;
    return w->controls[ctrl_id].val;
}

static void aie_set_slider_value(int win_id, int ctrl_id, int val) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_SLIDER) return;

    if (val < 0) val = 0;
    if (val > c->count) val = c->count;
    if (c->val == val) return;

    c->val = val;
    if (w->visible) {
        int bx = w->x + (w->noframe ? 0 : 4) + c->x;
        int by = w->y + (w->noframe ? 0 : (25 + (w->menubar.active ? 18 : 0))) + c->y;
        dirty_union(desk_ptr(), bx, by, c->w, c->h);
    }
}

static int aie_create_taskbar(int height) {
    if (height <= 0) height = 26;
    int scr_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    int scr_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;
    int win_id = aie_create_window("Taskbar", 0, scr_h - height, scr_w, height);
    if (win_id < 0) return -1;

    AieWindow* w = win_ptr(win_id);
    w->noframe   = 1;
    w->btn_flags = AIE_WIN_TASKBAR;
    return win_id;
}

static int aie_get_dblclicked_control(int id) {
    AieWindow* w = win_ptr(id);
    if (!w) return -1;
    int cid = w->dblclicked_ctrl_id;
    w->dblclicked_ctrl_id = -1;
    return cid;
}

static void aie_set_listview_icons(int win_id, int ctrl_id, const uint8_t** icons, int count) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_LISTVIEW) return;

    int n = count;
    if (n < 0) n = 0;
    if (n > AIE_MAX_LIST_ITEMS) n = AIE_MAX_LIST_ITEMS;

    for (int i = 0; i < AIE_MAX_LIST_ITEMS; i++) {
        c->list_icons[i] = (icons && i < n) ? icons[i] : 0;
    }
    dirty_control(w, c);
}

static int aie_add_image(int id, int x, int y, int w, int h, const uint8_t* pixels, int img_w, int img_h) {
    int cid = add_ctrl(id, AIE_CTRL_IMAGE, x, y, w, h, "");
    if (cid < 0) return -1;
    AieWindow* win = win_ptr(id);
    if (win) {
        AieControl* c = &win->controls[cid];
        c->canvas_buf = (uint8_t*)pixels;
        c->val        = img_w;
        c->scroll     = img_h;
        dirty_control(win, c);
    }
    return cid;
}

static void aie_set_image(int win_id, int ctrl_id, const uint8_t* pixels, int img_w, int img_h) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_IMAGE) return;

    c->canvas_buf = (uint8_t*)pixels;
    c->val        = img_w;
    c->scroll     = img_h;
    dirty_control(w, c);
}

static void aie_get_control_size(int win_id, int ctrl_id, int* out_w, int* out_h) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active) return;
    if (out_w) *out_w = c->w;
    if (out_h) *out_h = c->h;
}

static void aie_set_control_anchor(int win_id, int ctrl_id, uint8_t anchor) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS || !w->controls[ctrl_id].active) return;
    w->controls[ctrl_id].anchor = anchor;
}

static int aie_get_right_click(int win_id, int* out_x, int* out_y) {
    AieWindow* w = win_ptr(win_id);
    if (!w || !w->rclick_pending) return 0;
    w->rclick_pending = 0;
    if (out_x) *out_x = w->rclick_x;
    if (out_y) *out_y = w->rclick_y;
    return 1;
}

static void aie_set_wallpaper(const uint8_t* pixels, int w, int h, uint8_t mode) {
    AieDesktopState* d = desk_ptr();
    if (!d) return;
    d->wallpaper = pixels;
    d->wp_w = w;
    d->wp_h = h;
    d->wp_mode = (pixels && w > 0 && h > 0) ? mode : AIE_WP_NONE;
    d->dirty = 1;
    d->dirty_w = 0;
    d->dirty_h = 0;
}

static void aie_get_screen_size(int* out_w, int* out_h) {
    if (out_w) *out_w = (SYS_TABLE && SYS_TABLE->disp_w > 0) ? (int)SYS_TABLE->disp_w : 640;
    if (out_h) *out_h = (SYS_TABLE && SYS_TABLE->disp_h > 0) ? (int)SYS_TABLE->disp_h : 480;
}

static int aie_add_textbox(int win_id, int x, int y, int w, int h, char* init_text, int buf_size, int readonly) {
    AieWindow* win = win_ptr(win_id);
    if (!win || buf_size <= 1) return -1;
    for (int i = 0; i < AIE_MAX_CONTROLS; i++) {
        if (!win->controls[i].active) {
            char* shared_buf = 0;
            if (SYS_TABLE && SYS_TABLE->kmalloc) {
                shared_buf = (char*)SYS_TABLE->kmalloc((uint32_t)buf_size);
            }
            if (!shared_buf) return -1;
            memset(shared_buf, 0, (unsigned int)buf_size);

            int len = 0;
            if (init_text) {
                while (len < buf_size - 1 && init_text[len]) {
                    shared_buf[len] = init_text[len];
                    len++;
                }
            }
            shared_buf[len] = '\0';

            AieControl* c = &win->controls[i];
            c->id         = i;
            c->active     = 1;
            c->type       = AIE_CTRL_TEXTBOX;
            c->x          = x;
            c->y          = y;
            c->w          = w;
            c->h          = h;
            c->canvas_buf = (uint8_t*)shared_buf;
            c->count      = buf_size;
            c->val        = len;
            c->scroll     = 0;
            c->anchor     = AIE_ANCHOR_DEFAULT;
            c->state      = readonly ? 2 : 1;

            if (win->visible) aie_invalidate_window(win_id);
            return i;
        }
    }
    return -1;
}

static char* aie_get_textbox_buf(int win_id, int ctrl_id) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return 0;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_TEXTBOX) return 0;
    return (char*)c->canvas_buf;
}

static void aie_set_textbox_readonly(int win_id, int ctrl_id, int readonly) {
    AieWindow* win = win_ptr(win_id);
    if (!win || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS) return;
    AieControl* c = &win->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_TEXTBOX) return;
    if (readonly) {
        c->state |= 2;
    } else {
        c->state &= ~2;
    }
    if (win->visible) aie_invalidate_window(win_id);
}

static uint8_t rgb_to_pal16(uint8_t r, uint8_t g, uint8_t b) {
    static const uint8_t pal16[16][3] = {
        {0,0,0}, {0,0,170}, {0,170,0}, {0,170,170},
        {170,0,0}, {170,0,170}, {170,85,0}, {170,170,170},
        {85,85,85}, {85,85,255}, {85,255,85}, {85,255,255},
        {255,85,85}, {255,85,255}, {255,255,85}, {255,255,255}
    };
    int best = 0;
    int best_dist = 0x7FFFFFFF;
    for (int i = 0; i < 16; i++) {
        int dr = (int)r - pal16[i][0];
        int dg = (int)g - pal16[i][1];
        int db = (int)b - pal16[i][2];
        int dist = dr * dr + dg * dg + db * db;
        if (dist < best_dist) {
            best_dist = dist;
            best = i;
        }
    }
    return (uint8_t)best;
}

static int aie_load_image(int win_id, int ctrl_id, const char* path) {
    AieWindow* w = win_ptr(win_id);
    if (!w || ctrl_id < 0 || ctrl_id >= AIE_MAX_CONTROLS || !path) return 0;
    AieControl* c = &w->controls[ctrl_id];
    if (!c->active || c->type != AIE_CTRL_IMAGE) return 0;
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file || !SYS_TABLE->kmalloc) return 0;

    uint32_t max_file = 128 * 1024;
    uint8_t* raw = (uint8_t*)SYS_TABLE->kmalloc(max_file);
    if (!raw) return -1;

    uint32_t fsize = 0;
    if (!SYS_TABLE->fs_read_file(path, raw, max_file, &fsize) || fsize < 54) {
        if (SYS_TABLE->kfree) SYS_TABLE->kfree(raw);
        return -2;
    }

    if (raw[0] != 'B' || raw[1] != 'M') {
        if (SYS_TABLE->kfree) SYS_TABLE->kfree(raw);
        return -3;
    }

    uint32_t data_off = (uint32_t)raw[10] | ((uint32_t)raw[11] << 8) | ((uint32_t)raw[12] << 16) | ((uint32_t)raw[13] << 24);
    uint32_t dib_size = (uint32_t)raw[14] | ((uint32_t)raw[15] << 8) | ((uint32_t)raw[16] << 16) | ((uint32_t)raw[17] << 24);
    int32_t  bmp_w    = (int32_t)((uint32_t)raw[18] | ((uint32_t)raw[19] << 8) | ((uint32_t)raw[20] << 16) | ((uint32_t)raw[21] << 24));
    int32_t  bmp_h    = (int32_t)((uint32_t)raw[22] | ((uint32_t)raw[23] << 8) | ((uint32_t)raw[24] << 16) | ((uint32_t)raw[25] << 24));
    uint16_t bpp      = (uint16_t)raw[28] | ((uint16_t)raw[29] << 8);
    uint32_t comp     = (uint32_t)raw[30] | ((uint32_t)raw[31] << 8) | ((uint32_t)raw[32] << 16) | ((uint32_t)raw[33] << 24);

    int top_down = 0;
    if (bmp_h < 0) {
        bmp_h = -bmp_h;
        top_down = 1;
    }

    if (bmp_w <= 0 || bmp_h <= 0 || bmp_w > 2048 || bmp_h > 2048 ||
        (comp != 0 && comp != 3) || (bpp != 32 && bpp != 24 && bpp != 8)) {
        if (SYS_TABLE->kfree) SYS_TABLE->kfree(raw);
        return 0;
    }

    /* Вписываем картинку в размеры контрола, если она больше */
    int dst_w = bmp_w;
    int dst_h = bmp_h;
    if (c->w > 0 && c->h > 0 && (dst_w > c->w || dst_h > c->h)) {
        if (dst_w * c->h > dst_h * c->w) {
            dst_h = (bmp_h * c->w) / bmp_w;
            dst_w = c->w;
        } else {
            dst_w = (bmp_w * c->h) / bmp_h;
            dst_h = c->h;
        }
        if (dst_w < 1) dst_w = 1;
        if (dst_h < 1) dst_h = 1;
    }

    uint8_t* pix = (uint8_t*)SYS_TABLE->kmalloc((uint32_t)(dst_w * dst_h));
    if (!pix) {
        if (SYS_TABLE->kfree) SYS_TABLE->kfree(raw);
        return 0;
    }

    uint32_t stride = (((uint32_t)bmp_w * bpp + 31) / 32) * 4;
    const uint8_t* pal = raw + 14 + dib_size;

    for (int y = 0; y < dst_h; y++) {
        int sy = (y * bmp_h) / dst_h;
        int src_y = top_down ? sy : (bmp_h - 1 - sy);
        uint32_t row_off = data_off + (uint32_t)src_y * stride;
        if (row_off + stride > fsize) break;
        const uint8_t* row = raw + row_off;

        for (int x = 0; x < dst_w; x++) {
            int sx = (x * bmp_w) / dst_w;
            uint8_t r = 0, g = 0, b = 0;
            if (bpp == 32) {
                b = row[sx * 4 + 0];
                g = row[sx * 4 + 1];
                r = row[sx * 4 + 2];
            } else if (bpp == 24) {
                b = row[sx * 3 + 0];
                g = row[sx * 3 + 1];
                r = row[sx * 3 + 2];
            } else {
                uint8_t idx = row[sx];
                b = pal[idx * 4 + 0];
                g = pal[idx * 4 + 1];
                r = pal[idx * 4 + 2];
            }
            pix[y * dst_w + x] = rgb_to_pal16(r, g, b);
        }
    }

    if (SYS_TABLE->kfree) SYS_TABLE->kfree(raw);

    if (c->canvas_buf && (uint32_t)c->canvas_buf >= 0x08000000 && (uint32_t)c->canvas_buf < 0x40000000 && SYS_TABLE->kfree) {
        SYS_TABLE->kfree(c->canvas_buf);
    }
    c->canvas_buf = pix;
    c->val        = dst_w;
    c->scroll     = dst_h;
    dirty_control(w, c);
    return 1;
}

int lib_init(void) {
    desk_ptr();
    AIELIB->magic               = AIELIB_MAGIC;
    AIELIB->get_desktop         = aie_get_desktop;
    AIELIB->create_window       = aie_create_window;
    AIELIB->show_window         = aie_show_window;
    AIELIB->close_window        = aie_close_window;
    AIELIB->is_window_open      = aie_is_window_open;
    AIELIB->invalidate_window   = aie_invalidate_window;
    AIELIB->add_label           = aie_add_label;
    AIELIB->add_button          = aie_add_button;
    AIELIB->add_edit            = aie_add_edit;
    AIELIB->add_canvas          = aie_add_canvas;
    AIELIB->set_control_text    = aie_set_control_text;
    AIELIB->canvas_fill_rect    = aie_canvas_fill_rect;
    AIELIB->get_clicked_control = aie_get_clicked_control;
    AIELIB->get_char            = aie_get_char;
    AIELIB->run_app             = aie_run_app;
    AIELIB->set_window_noframe = aie_set_window_noframe;
    AIELIB->menu_begin            = aie_menu_begin;
    AIELIB->menu_add_item         = aie_menu_add_item;
    AIELIB->menu_show             = aie_menu_show;
    AIELIB->get_clicked_menu_item = aie_get_clicked_menu_item;
    AIELIB->add_menubar_item         = aie_add_menubar_item;
    AIELIB->get_clicked_menubar_item = aie_get_clicked_menubar_item;
    AIELIB->get_menubar_anchor       = aie_get_menubar_anchor;
    AIELIB->add_progressbar       = aie_add_progressbar;
    AIELIB->set_progressbar_value = aie_set_progressbar_value;
    AIELIB->add_listview          = aie_add_listview;
    AIELIB->set_listview_data     = aie_set_listview_data;
    AIELIB->set_window_buttons = aie_set_window_buttons;
    AIELIB->minimize_window    = aie_minimize_window;
    AIELIB->maximize_window    = aie_maximize_window;
    AIELIB->restore_window     = aie_restore_window;
    AIELIB->add_checkbox        = aie_add_checkbox;
    AIELIB->add_radio           = aie_add_radio;
    AIELIB->get_control_checked = aie_get_control_checked;
    AIELIB->set_control_checked = aie_set_control_checked;
    AIELIB->add_slider          = aie_add_slider;
    AIELIB->get_slider_value    = aie_get_slider_value;
    AIELIB->set_slider_value    = aie_set_slider_value;
    AIELIB->create_taskbar         = aie_create_taskbar;
    AIELIB->get_dblclicked_control = aie_get_dblclicked_control;
    AIELIB->set_listview_icons     = aie_set_listview_icons;
    AIELIB->add_image              = aie_add_image;
    AIELIB->set_image              = aie_set_image;
    AIELIB->get_control_size = aie_get_control_size;
    AIELIB->set_control_anchor      = aie_set_control_anchor;
    AIELIB->get_right_click         = aie_get_right_click;
    AIELIB->set_wallpaper           = aie_set_wallpaper;
    AIELIB->get_screen_size         = aie_get_screen_size;
    AIELIB->add_textbox          = aie_add_textbox;
    AIELIB->set_textbox_readonly = aie_set_textbox_readonly;
    AIELIB->get_textbox_buf      = aie_get_textbox_buf;
    AIELIB->load_image           = aie_load_image;
    AIELIB->add_panel           = aie_add_panel;
    AIELIB->add_tabs            = aie_add_tabs;
    AIELIB->get_tab_index       = aie_get_tab_index;
    AIELIB->set_control_enabled = aie_set_control_enabled;
    return 1;
}
