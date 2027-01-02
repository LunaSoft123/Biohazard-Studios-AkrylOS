#include <stdint.h>
#include "openfiler.h"
#include "aieapi.h"
#include "../Akrylkernel/systable.h"
#include "../SystemResources/sysres.h"

#define OF_MAX_ENTRIES 48

static char           of_names[OF_MAX_ENTRIES][24];
static char           of_raw_names[OF_MAX_ENTRIES][16];
static uint8_t        of_is_dir[OF_MAX_ENTRIES];
static const char*    of_ptrs[OF_MAX_ENTRIES];
static const uint8_t* of_icons[OF_MAX_ENTRIES];
static int            of_count = 0;

static void of_copy(char* dst, const char* src, int cap) {
    int i = 0;
    while (src && src[i] && i < cap - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static char to_up(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int of_has_ext(const char* name, char e1, char e2, char e3) {
    int n = 0;
    while (name && name[n]) n++;
    if (n < 4 || name[n - 4] != '.') return 0;
    return (to_up(name[n - 3]) == e1 &&
            to_up(name[n - 2]) == e2 &&
            to_up(name[n - 1]) == e3);
}

static int of_match_ext(const char* name, const char* ext) {
    if (!ext || !ext[0]) return 1;
    int nl = 0, el = 0;
    while (name[nl]) nl++;
    while (ext[el]) el++;
    if (nl < el) return 0;
    for (int i = 0; i < el; i++) {
        if (to_up(name[nl - el + i]) != to_up(ext[i])) return 0;
    }
    return 1;
}

static const uint8_t* of_get_icon(const char* raw_name, uint8_t is_dir) {
    if (!SYSRES || SYSRES->magic != SYSRES_MAGIC || !SYSRES->get_sprite) return 0;

    int id = SYS_ICON_UNI;
    if (is_dir) {
        id = SYS_ICON_FILE;
    } else if (of_has_ext(raw_name, 'P', 'R', 'G')) {
        id = SYS_ICON_PRG;
    } else if (of_has_ext(raw_name, 'K', 'R', 'N')) {
        id = SYS_ICON_AKR;
    } else if (of_has_ext(raw_name, 'L', 'B', 'A') || of_has_ext(raw_name, 'A', 'D', 'R')) {
        id = SYS_ICON_LBA;
    } else if (of_has_ext(raw_name, 'T', 'X', 'T') ||
               of_has_ext(raw_name, 'C', 'F', 'G') ||
               of_has_ext(raw_name, 'I', 'N', 'I')) {
        id = SYS_ICON_TEXT;
    }

    const SysSprite* spr = SYSRES->get_sprite(id);
    return (spr && spr->loaded) ? spr->pixels : 0;
}

static void of_join_path(char* dst, const char* dir, const char* name, int cap) {
    int p = 0;
    for (int i = 0; dir[i] && p < cap - 2; i++) dst[p++] = dir[i];
    if (p > 0 && dst[p - 1] != '\\') dst[p++] = '\\';
    for (int i = 0; name[i] && p < cap - 1; i++) dst[p++] = name[i];
    dst[p] = '\0';
}

static void of_parent_dir(char* dir) {
    int len = 0;
    while (dir[len]) len++;
    if (len <= 3) {
        dir[0] = 'C'; dir[1] = ':'; dir[2] = '\\'; dir[3] = '\0';
        return;
    }
    if (dir[len - 1] == '\\') len--;
    while (len > 3 && dir[len - 1] != '\\') len--;
    if (len <= 3) {
        dir[0] = 'C'; dir[1] = ':'; dir[2] = '\\'; dir[3] = '\0';
    } else {
        dir[len - 1] = '\0';
    }
}

static void of_scan(const char* dir, const char* ext_filter) {
    of_count = 0;
    if (!SYS_TABLE || !SYS_TABLE->fs_list_entry) return;

    char raw[16];
    uint8_t attr = 0;
    uint32_t sz = 0;

    for (uint32_t idx = 0; of_count < OF_MAX_ENTRIES; idx++) {
        if (!SYS_TABLE->fs_list_entry(dir, idx, raw, &attr, &sz)) break;
        if (raw[0] == '.') continue;

        if (attr & 0x10) {
            int p = 0;
            of_names[of_count][p++] = '[';
            for (int k = 0; raw[k] && p < 21; k++) of_names[of_count][p++] = raw[k];
            of_names[of_count][p++] = ']';
            of_names[of_count][p]   = '\0';
            of_copy(of_raw_names[of_count], raw, 16);
            of_is_dir[of_count]     = 1;
            of_ptrs[of_count]       = of_names[of_count];
            of_icons[of_count]      = of_get_icon(raw, 1);
            of_count++;
        } else if (of_match_ext(raw, ext_filter)) {
            of_copy(of_names[of_count], raw, 24);
            of_copy(of_raw_names[of_count], raw, 16);
            of_is_dir[of_count]     = 0;
            of_ptrs[of_count]       = of_names[of_count];
            of_icons[of_count]      = of_get_icon(raw, 0);
            of_count++;
        }
    }
}

static void of_refresh_ui(int win, int list, int lbl_dir, int edit_fn,
                          const char* cur_dir, int* sel, char* typed_name, int typed_cap) {
    AIELIB->set_control_text(win, lbl_dir, cur_dir);
    *sel = 0;
    if (AIELIB->set_listview_data) {
        AIELIB->set_listview_data(win, list, of_ptrs, of_count, *sel, 0);
    }
    if (AIELIB->set_listview_icons) {
        AIELIB->set_listview_icons(win, list, of_icons, of_count);
    }
    if (of_count > 0 && !of_is_dir[0]) {
        of_copy(typed_name, of_raw_names[0], typed_cap);
    } else {
        typed_name[0] = '\0';
    }
    AIELIB->set_control_text(win, edit_fn, typed_name);
}

int openfiler_dialog(const char* title, const char* initial_dir,
                     const char* ext_filter, int mode,
                     char* out_path, int out_cap) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC || !out_path || out_cap < 8) return 0;

    char cur_dir[64];
    of_copy(cur_dir, (initial_dir && initial_dir[0]) ? initial_dir : "C:\\", sizeof(cur_dir));
    of_scan(cur_dir, ext_filter);

    int win = AIELIB->create_window(title ? title : "Select File", 150, 95, 340, 245);
    if (win < 0) return 0;
    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE);
    }

    int lbl_dir  = AIELIB->add_label(win, 10, 8, cur_dir);
    int btn_up   = AIELIB->add_button(win, 298, 4, 28, 20, "^");
    int list     = AIELIB->add_listview(win, 10, 28, 316, 130);

    int edit_fn  = AIELIB->add_edit(win, 10, 166, 225, 22, "");
    int btn_ok   = AIELIB->add_button(win, 243, 166, 82, 24, (mode == OPENFILER_MODE_SAVE) ? "Save" : "Open");
    int btn_cncl = AIELIB->add_button(win, 243, 194, 82, 24, "Cancel");

    int sel = 0;
    char typed_name[64];
    typed_name[0] = '\0';

    of_refresh_ui(win, list, lbl_dir, edit_fn, cur_dir, &sel, typed_name, sizeof(typed_name));
    AIELIB->show_window(win);

    int result = 0;

    while (AIELIB->is_window_open(win)) {
        char ch = AIELIB->get_char ? AIELIB->get_char(win) : 0;
        if (ch != 0) {
            int l = 0;
            while (typed_name[l]) l++;
            if ((ch == '\b' || ch == 127) && l > 0) {
                typed_name[--l] = '\0';
                AIELIB->set_control_text(win, edit_fn, typed_name);
            } else if ((uint8_t)ch >= 32 && (uint8_t)ch <= 126 && l < 31) {
                typed_name[l++] = ch;
                typed_name[l]   = '\0';
                AIELIB->set_control_text(win, edit_fn, typed_name);
            }
        }

        int clk    = AIELIB->get_clicked_control(win);
        int dblclk = AIELIB->get_dblclicked_control ? AIELIB->get_dblclicked_control(win) : -1;

        // Synchronize the mouse click on the ListView row with the file name field
        if (AIELIB->get_control_checked) {
            int cur_idx = AIELIB->get_control_checked(win, list);
            if (cur_idx >= 0 && cur_idx < of_count && cur_idx != sel) {
                sel = cur_idx;
                if (!of_is_dir[sel]) {
                    of_copy(typed_name, of_raw_names[sel], sizeof(typed_name));
                } else {
                    typed_name[0] = '\0';
                }
                AIELIB->set_control_text(win, edit_fn, typed_name);
            }
        }

        if (clk == btn_up) {
            of_parent_dir(cur_dir);
            of_scan(cur_dir, ext_filter);
            of_refresh_ui(win, list, lbl_dir, edit_fn, cur_dir, &sel, typed_name, sizeof(typed_name));
        } else if (dblclk == list && of_count > 0 && sel >= 0 && sel < of_count) {
            if (of_is_dir[sel]) {
                of_join_path(cur_dir, cur_dir, of_raw_names[sel], sizeof(cur_dir));
                of_scan(cur_dir, ext_filter);
                of_refresh_ui(win, list, lbl_dir, edit_fn, cur_dir, &sel, typed_name, sizeof(typed_name));
            } else {
                of_join_path(out_path, cur_dir, of_raw_names[sel], out_cap);
                result = 1;
                AIELIB->close_window(win);
            }
        } else if (clk == btn_ok || ch == '\r' || ch == '\n') {
            if (of_count > 0 && sel >= 0 && sel < of_count && of_is_dir[sel] && typed_name[0] == '\0') {
                of_join_path(cur_dir, cur_dir, of_raw_names[sel], sizeof(cur_dir));
                of_scan(cur_dir, ext_filter);
                of_refresh_ui(win, list, lbl_dir, edit_fn, cur_dir, &sel, typed_name, sizeof(typed_name));
            } else if (typed_name[0] != '\0') {
                of_join_path(out_path, cur_dir, typed_name, out_cap);
                result = 1;
                AIELIB->close_window(win);
            }
        } else if (clk == btn_cncl || ch == 27) {
            result = 0;
            AIELIB->close_window(win);
        }

        __asm__ __volatile__("hlt");
    }

    return result;
}
