#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../InterfaceEngine/aieapi.h"
#include "../InterfaceEngine/aiecon.h"

#define NP_BUF_SIZE 8192

enum {
    ID_FILE_OPEN = 1,
    ID_FILE_SAVE,
    ID_FILE_EXIT
};

static char g_cur_path[128];

static void np_str_copy(char* dst, const char* src, int max_len) {
    if (!dst || max_len <= 0) return;
    int i = 0;
    if (src) {
        while (src[i] && i < max_len - 1) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static int np_str_len(const char* s) {
    int n = 0;
    if (s) {
        while (s[n]) n++;
    }
    return n;
}

static void np_update_title(int win, const char* path) {
    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
    if (!desk || win < 0 || win >= AIE_MAX_WINDOWS) return;

    const char* title = "Notepad - Untitled";
    char buf[64];
    if (path && path[0]) {
        const char* name = path;
        for (int i = 0; path[i]; i++) {
            if (path[i] == '\\' || path[i] == '/') name = &path[i + 1];
        }
        int p = 0;
        const char* prefix = "Notepad - ";
        while (prefix[p] && p < 63) {
            buf[p] = prefix[p];
            p++;
        }
        int k = 0;
        while (name[k] && p < 63) {
            buf[p++] = name[k++];
        }
        buf[p] = '\0';
        title = buf;
    }

    np_str_copy(desk->windows[win].title, title, 64);
    AIELIB->invalidate_window(win);
}

static void np_sync_textbox(int win, int tb_ctrl, int len) {
    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
    if (!desk || win < 0 || win >= AIE_MAX_WINDOWS) return;
    if (tb_ctrl >= 0 && tb_ctrl < AIE_MAX_CONTROLS) {
        desk->windows[win].controls[tb_ctrl].val = len;
        desk->windows[win].controls[tb_ctrl].scroll = 0;
    }
    AIELIB->invalidate_window(win);
}

static void np_do_open(int win, int tb_ctrl) {
    if (!AIECON || AIECON->magic != AIECON_MAGIC || !AIECON->open_file) return;
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file || !AIELIB->get_textbox_buf) return;

    char* shared_buf = AIELIB->get_textbox_buf(win, tb_ctrl);
    if (!shared_buf) return;

    char path[128];
    path[0] = '\0';
    if (!AIECON->open_file("Open File", "C:\\", 0, 0, path, sizeof(path))) {
        return;
    }

    uint32_t out_sz = 0;
    if (SYS_TABLE->fs_read_file(path, (uint8_t*)shared_buf, NP_BUF_SIZE - 1, &out_sz)) {
        uint32_t w = 0;
        for (uint32_t r = 0; r < out_sz; r++) {
            if (shared_buf[r] != '\r') {
                shared_buf[w++] = shared_buf[r];
            }
        }
        shared_buf[w] = '\0';
        np_str_copy(g_cur_path, path, sizeof(g_cur_path));
        np_sync_textbox(win, tb_ctrl, (int)w);
        np_update_title(win, g_cur_path);
    } else if (AIECON->msg_box) {
        AIECON->msg_box("Notepad", "Failed to read file.", 0);
    }
}

static void np_do_save(int win, int tb_ctrl) {
    if (!SYS_TABLE || !SYS_TABLE->fs_write_file || !AIELIB->get_textbox_buf) return;

    char* shared_buf = AIELIB->get_textbox_buf(win, tb_ctrl);
    if (!shared_buf) return;

    if (!g_cur_path[0]) {
        if (!AIECON || AIECON->magic != AIECON_MAGIC || !AIECON->open_file) return;
        if (!AIECON->open_file("Save File", "C:\\", 0, 1, g_cur_path, sizeof(g_cur_path))) {
            return;
        }
    }

    uint32_t len = (uint32_t)np_str_len(shared_buf);
    if (SYS_TABLE->fs_write_file(g_cur_path, (const uint8_t*)shared_buf, len)) {
        np_update_title(win, g_cur_path);
    } else if (AIECON && AIECON->magic == AIECON_MAGIC && AIECON->msg_box) {
        AIECON->msg_box("Notepad", "Failed to save file.", 0);
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window || !AIELIB->add_textbox) {
        __asm__ __volatile__("hlt");
    }

    g_cur_path[0] = '\0';

    int win = AIELIB->create_window("Notepad - Untitled", 130, 80, 380, 250);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MAXIMIZE | AIE_WIN_RESTORE | AIE_WIN_MINIMIZE);
    }

    int m_file = AIELIB->add_menubar_item(win, "File");

    int tb_ctrl = AIELIB->add_textbox(win, 2, 2, 368, 198, 0, NP_BUF_SIZE, 0);
    if (AIELIB->set_control_anchor && tb_ctrl >= 0) {
        AIELIB->set_control_anchor(win, tb_ctrl, AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP | AIE_ANCHOR_RIGHT | AIE_ANCHOR_BOTTOM);
    }

    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        int bar = AIELIB->get_clicked_menubar_item(win);
        if (bar == m_file) {
            int mx = 0, my = 0;
            AIELIB->get_menubar_anchor(win, &mx, &my);
            AIELIB->menu_begin(win, mx, my);
            AIELIB->menu_add_item(ID_FILE_OPEN, "Open");
            AIELIB->menu_add_item(ID_FILE_SAVE, "Save");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(ID_FILE_EXIT, "Exit");
            AIELIB->menu_show();
        }

        int mitem = AIELIB->get_clicked_menu_item(win);
        if (mitem == ID_FILE_OPEN) {
            np_do_open(win, tb_ctrl);
        } else if (mitem == ID_FILE_SAVE) {
            np_do_save(win, tb_ctrl);
        } else if (mitem == ID_FILE_EXIT) {
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}
