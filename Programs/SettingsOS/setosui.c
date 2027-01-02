#include "setosui.h"
#include "../InterfaceEngine/aieapi.h"

static int setosui_create(SetOsSheet* s, const char* title, const char** tabs, int tab_count) {
    if (!s || !AIELIB || AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) return 0;

    int w = SETOS_WIN_W;
    int h = SETOS_WIN_H;
    int x = (640 - w) / 2;
    int y = (480 - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    s->win = AIELIB->create_window(title, x, y, w, h);
    if (s->win < 0) return 0;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(s->win, AIE_WIN_CLOSE);
    }

    s->tabs_id = -1;
    s->active_tab = 0;
    if (tabs && tab_count > 0 && AIELIB->add_tabs) {
        s->tabs_id = AIELIB->add_tabs(s->win, 8, 8, w - 16, h - 74, tabs, tab_count, 0);
    }

    int btn_y = h - 58;
    s->btn_ok     = AIELIB->add_button(s->win, w - 246, btn_y, 74, 23, "OK");
    s->btn_cancel = AIELIB->add_button(s->win, w - 166, btn_y, 74, 23, "Cancel");
    s->btn_apply  = AIELIB->add_button(s->win, w - 86,  btn_y, 74, 23, "Apply");

    s->apply_enabled = 0;
    if (AIELIB->set_control_enabled) {
        AIELIB->set_control_enabled(s->win, s->btn_apply, 0);
    }

    return 1;
}

static void setosui_enable_apply(SetOsSheet* s, int enabled) {
    if (!s || s->win < 0) return;
    s->apply_enabled = enabled ? 1 : 0;
    if (AIELIB->set_control_enabled) {
        AIELIB->set_control_enabled(s->win, s->btn_apply, s->apply_enabled);
    }
}

static void setosui_close(SetOsSheet* s) {
    if (s && s->win >= 0 && AIELIB->close_window) {
        AIELIB->close_window(s->win);
        s->win = -1;
    }
}

static int setosui_poll(SetOsSheet* s) {
    if (!s || s->win < 0) return SETOS_EVT_CLOSE;
    if (!AIELIB->is_window_open(s->win)) {
        s->win = -1;
        return SETOS_EVT_CLOSE;
    }

    int clicked = AIELIB->get_clicked_control(s->win);
    char ch = AIELIB->get_char(s->win);
    s->clicked_ctrl = clicked;

    if (s->tabs_id >= 0 && clicked == s->tabs_id && AIELIB->get_tab_index) {
        int cur = AIELIB->get_tab_index(s->win, s->tabs_id);
        if (cur != s->active_tab) {
            s->active_tab = cur;
            return SETOS_EVT_TAB;
        }
    }

    if (clicked == s->btn_ok || ch == '\r' || ch == '\n') {
        setosui_close(s);
        return SETOS_EVT_OK;
    }
    if (clicked == s->btn_cancel || ch == 27) {
        setosui_close(s);
        return SETOS_EVT_CANCEL;
    }
    if (clicked == s->btn_apply && s->apply_enabled) {
        setosui_enable_apply(s, 0);
        return SETOS_EVT_APPLY;
    }

    return SETOS_EVT_NONE;
}

int lib_init(void) {
    SETOSUI->create       = setosui_create;
    SETOSUI->enable_apply = setosui_enable_apply;
    SETOSUI->poll         = setosui_poll;
    SETOSUI->close        = setosui_close;
    SETOSUI->magic        = SETOSUI_MAGIC;
    return 1;
}
