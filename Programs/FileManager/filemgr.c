#include "filemgr.h"
#include "../Akrylkernel/systable.h"
#include "../InterfaceEngine/aieapi.h"
#include "../SystemResources/sysres.h"
#include "../InterfaceEngine/aiecon.h"


typedef struct {
    char     name[16];
    uint8_t  attr;
    uint32_t size;
} FmEntry;

static FmEntry        g_all[FM_MAX_ENTRIES];
static int            g_all_count = 0;

static int            g_vis_map[FM_MAX_ENTRIES];
static char           g_rows[FM_MAX_ENTRIES][32];
static const char*    g_row_ptrs[FM_MAX_ENTRIES];
static const uint8_t* g_row_icons[FM_MAX_ENTRIES];
static int            g_vis_count = 0;

static int  g_sel_idx   = 0;
static int  g_at_drives = 0;
static char g_cur_path[FM_PATH_MAX] = "C:\\";
static char g_last_filter[64] = "";

static void str_copy(char* dst, const char* src, int max_len) {
    int i = 0;
    while (src && src[i] && i < max_len - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static int str_len(const char* s) {
    int n = 0;
    while (s && s[n]) n++;
    return n;
}

static void str_append(char* dst, const char* src, int max_len) {
    int d = str_len(dst);
    int s = 0;
    while (src && src[s] && d < max_len - 1) {
        dst[d++] = src[s++];
    }
    dst[d] = 0;
}

static int str_eq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return (a[i] == b[i]);
}

static char to_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int str_contains_ci(const char* haystack, const char* needle) {
    if (!needle || !needle[0]) return 1;
    if (!haystack || !haystack[0]) return 0;
    for (int i = 0; haystack[i]; i++) {
        int j = 0;
        while (needle[j] && haystack[i + j] &&
               to_upper(haystack[i + j]) == to_upper(needle[j])) {
            j++;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static int has_ext(const char* name, char e1, char e2, char e3) {
    int n = str_len(name);
    if (n < 4 || name[n - 4] != '.') return 0;
    return (to_upper(name[n - 3]) == e1 &&
            to_upper(name[n - 2]) == e2 &&
            to_upper(name[n - 1]) == e3);
}

static const uint8_t* get_sprite_pixels(int res_id) {
    if (!SYSRES || SYSRES->magic != SYSRES_MAGIC || !SYSRES->get_sprite) return 0;
    const SysSprite* spr = SYSRES->get_sprite(res_id);
    return (spr && spr->loaded) ? spr->pixels : 0;
}

static const uint8_t* get_entry_icon(const FmEntry* e) {
    int id = SYS_ICON_UNI;
    if (e->attr & 0x10) {
        id = SYS_ICON_FILE;
    } else if (has_ext(e->name, 'P', 'R', 'G')) {
        id = SYS_ICON_PRG;
    } else if (has_ext(e->name, 'K', 'R', 'N')) {
        id = SYS_ICON_AKR;
    } else if (has_ext(e->name, 'L', 'B', 'A') || has_ext(e->name, 'A', 'D', 'R')) {
        id = SYS_ICON_LBA;
    } else if (has_ext(e->name, 'T', 'X', 'T') || has_ext(e->name, 'C', 'F', 'G') || has_ext(e->name, 'I', 'N', 'I')) {
        id = SYS_ICON_TEXT;
    }
    return get_sprite_pixels(id);
}

static void format_entry_row(int vis_idx, const FmEntry* e) {
    char* out = g_rows[vis_idx];
    for (int i = 0; i < 32; i++) out[i] = 0;

    if (e->attr & 0x10) {
        str_copy(out, "[DIR] ", 32);
        str_append(out, e->name, 32);
        return;
    }

    str_copy(out, e->name, 32);
    int len = str_len(out);
    while (len < 15) out[len++] = ' ';
    out[len] = 0;

    uint32_t sz = e->size;
    char num[12];
    int p = 0;
    if (sz >= 1024) {
        uint32_t kb = sz / 1024;
        char rev[10]; int rp = 0;
        while (kb > 0) { rev[rp++] = '0' + (kb % 10); kb /= 10; }
        while (rp > 0) num[p++] = rev[--rp];
        num[p++] = ' '; num[p++] = 'K'; num[p++] = 'B'; num[p] = 0;
    } else if (sz == 0) {
        str_copy(num, "0 B", 12);
    } else {
        uint32_t tmp = sz;
        char rev[10]; int rp = 0;
        while (tmp > 0) { rev[rp++] = '0' + (tmp % 10); tmp /= 10; }
        while (rp > 0) num[p++] = rev[--rp];
        num[p++] = ' '; num[p++] = 'B'; num[p] = 0;
    }
    str_append(out, num, 32);
}

static void fm_apply_filter(int win, int lv, int lbl_status, const char* filter) {
    g_vis_count = 0;

    if (g_at_drives) {
        if (str_contains_ci("C:", filter)) {
            str_copy(g_rows[0], "C:", 32);
            g_row_ptrs[0]  = g_rows[0];
            g_row_icons[0] = get_sprite_pixels(SYS_ICON_DSK);
            g_vis_count    = 1;
        }
    } else {
        for (int i = 0; i < g_all_count; i++) {
            if (!str_contains_ci(g_all[i].name, filter)) continue;
            int k = g_vis_count++;
            g_vis_map[k]   = i;
            format_entry_row(k, &g_all[i]);
            g_row_ptrs[k]  = g_rows[k];
            g_row_icons[k] = get_entry_icon(&g_all[i]);
        }
    }

    if (g_sel_idx >= g_vis_count) g_sel_idx = (g_vis_count > 0) ? (g_vis_count - 1) : 0;
    if (g_sel_idx < 0) g_sel_idx = 0;

    if (AIELIB->set_listview_data) {
        AIELIB->set_listview_data(win, lv, g_row_ptrs, g_vis_count, g_sel_idx, 0);
    }
    if (AIELIB->set_listview_icons) {
        AIELIB->set_listview_icons(win, lv, g_row_icons, g_vis_count);
    }

    if (g_at_drives) {
        AIELIB->set_control_text(win, lbl_status, "Drives");
    } else if (g_vis_count == 0) {
        AIELIB->set_control_text(win, lbl_status, g_cur_path);
    } else {
        AIELIB->set_control_text(win, lbl_status, g_cur_path);
    }
}

static void fm_reload(int win, int lv, int lbl_status, const char* filter) {
    g_all_count = 0;

    if (!g_at_drives && SYS_TABLE && SYS_TABLE->fs_list_entry) {
        uint32_t fs_idx = 0;
        while (g_all_count < FM_MAX_ENTRIES) {
            char name13[16];
            uint8_t attr = 0;
            uint32_t size = 0;
            for (int i = 0; i < 16; i++) name13[i] = 0;

            if (!SYS_TABLE->fs_list_entry(g_cur_path, fs_idx++, name13, &attr, &size) || !name13[0]) {
                break;
            }
            if (name13[0] == '.') continue;

            int k = g_all_count++;
            str_copy(g_all[k].name, name13, 16);
            g_all[k].attr = attr;
            g_all[k].size = size;
        }
    }

    fm_apply_filter(win, lv, lbl_status, filter);
}

static void fm_go_up(int win, int lv, int edit_search, int lbl_status) {
    if (g_at_drives) return;

    int len = str_len(g_cur_path);
    if (len <= 3) {
        g_at_drives = 1;
        g_sel_idx   = 0;
        g_last_filter[0] = 0;
        AIELIB->set_control_text(win, edit_search, "");
        fm_reload(win, lv, lbl_status, g_last_filter);
        return;
    }

    if (g_cur_path[len - 1] == '\\') len--;
    while (len > 3 && g_cur_path[len - 1] != '\\') len--;
    g_cur_path[len] = 0;

    g_sel_idx = 0;
    g_last_filter[0] = 0;
    AIELIB->set_control_text(win, edit_search, "");
    fm_reload(win, lv, lbl_status, g_last_filter);
}

static void fm_open_selected(int win, int lv, int edit_search, int lbl_status) {
    if (g_vis_count <= 0 || g_sel_idx < 0 || g_sel_idx >= g_vis_count) return;

    if (g_at_drives) {
        g_at_drives = 0;
        str_copy(g_cur_path, "C:\\", FM_PATH_MAX);
        g_sel_idx = 0;
        g_last_filter[0] = 0;
        AIELIB->set_control_text(win, edit_search, "");
        fm_reload(win, lv, lbl_status, g_last_filter);
        return;
    }

    FmEntry* e = &g_all[g_vis_map[g_sel_idx]];

    char full_path[FM_PATH_MAX];
    str_copy(full_path, g_cur_path, FM_PATH_MAX);
    int len = str_len(full_path);
    if (len > 0 && full_path[len - 1] != '\\') {
        str_append(full_path, "\\", FM_PATH_MAX);
    }
    str_append(full_path, e->name, FM_PATH_MAX);

    if (e->attr & 0x10) {
        str_append(full_path, "\\", FM_PATH_MAX);
        str_copy(g_cur_path, full_path, FM_PATH_MAX);
        g_sel_idx = 0;
        g_last_filter[0] = 0;
        AIELIB->set_control_text(win, edit_search, "");
        fm_reload(win, lv, lbl_status, g_last_filter);
    } else if (has_ext(e->name, 'P', 'R', 'G')) {
        if (AIELIB->run_app) {
            AIELIB->run_app(full_path);
            AIELIB->set_control_text(win, lbl_status, "Launched program");
        }
    } else {
        if (AIECON && AIECON->magic == AIECON_MAGIC && AIECON->msg_box) {
            AIECON->msg_box("File Manager", "Cannot execute this file directly.", DLG_BTN_OK);
        } else {
            AIELIB->set_control_text(win, lbl_status, "Not a .PRG executable");
        }
    }
}

#define FM_MENU_NEW_FOLDER 101
#define FM_MENU_DELETE     102

static void fm_build_item_path(const char* name, char out[FM_PATH_MAX]) {
    str_copy(out, g_cur_path, FM_PATH_MAX);
    int len = str_len(out);
    if (len > 0 && out[len - 1] != '\\') {
        str_append(out, "\\", FM_PATH_MAX);
    }
    str_append(out, name, FM_PATH_MAX);
}

static void fm_prompt_new_folder(int win, int lv, int lbl_status) {
    if (g_at_drives || !SYS_TABLE || !SYS_TABLE->fs_mkdir) return;

    int dlg = AIELIB->create_window("New Folder", 180, 170, 260, 115);
    if (dlg < 0) return;
    if (AIELIB->set_window_buttons) AIELIB->set_window_buttons(dlg, AIE_WIN_CLOSE);

    AIELIB->add_label(dlg, 12, 10, "Folder name (8.3):");
    int ed = AIELIB->add_edit(dlg, 12, 30, 236, 22, "");
    int b_ok = AIELIB->add_button(dlg, 86, 62, 76, 22, "Create");
    int b_cancel = AIELIB->add_button(dlg, 170, 62, 78, 22, "Cancel");

    char name[16];
    for (int i = 0; i < 16; i++) name[i] = 0;
    AIELIB->show_window(dlg);

    while (AIELIB->is_window_open(dlg)) {
        int clk = AIELIB->get_clicked_control(dlg);
        char ch = AIELIB->get_char ? AIELIB->get_char(dlg) : 0;

        if (ch >= 32 && ch <= 126 && ch != '\\' && ch != '/' && ch != ':') {
            int nlen = str_len(name);
            if (nlen < 12) {
                name[nlen] = to_upper(ch);
                name[nlen + 1] = 0;
                AIELIB->set_control_text(dlg, ed, name);
            }
        } else if (ch == '\b') {
            int nlen = str_len(name);
            if (nlen > 0) {
                name[nlen - 1] = 0;
                AIELIB->set_control_text(dlg, ed, name);
            }
        } else if (clk == b_ok || ch == '\r' || ch == '\n') {
            if (name[0]) {
                char full[FM_PATH_MAX];
                fm_build_item_path(name, full);
                if (SYS_TABLE->fs_mkdir(full)) {
                    fm_reload(win, lv, lbl_status, g_last_filter);
                } else if (AIECON && AIECON->magic == AIECON_MAGIC && AIECON->msg_box) {
                    AIECON->msg_box("File Manager", "Failed to create folder.", DLG_BTN_OK);
                }
            }
            AIELIB->close_window(dlg);
            break;
        } else if (clk == b_cancel || ch == 27) {
            AIELIB->close_window(dlg);
            break;
        }
        __asm__ __volatile__("hlt");
    }
}

static void fm_delete_selected(int win, int lv, int lbl_status) {
    if (g_at_drives || g_vis_count <= 0 || g_sel_idx < 0 || g_sel_idx >= g_vis_count) return;
    if (!SYS_TABLE) return;

    FmEntry* e = &g_all[g_vis_map[g_sel_idx]];
    char full[FM_PATH_MAX];
    fm_build_item_path(e->name, full);

    int ok = 0;
    if (e->attr & 0x10) {
        if (SYS_TABLE->fs_rmdir) ok = SYS_TABLE->fs_rmdir(full);
    } else {
        if (SYS_TABLE->fs_delete_file) ok = SYS_TABLE->fs_delete_file(full);
    }

    if (ok) {
        fm_reload(win, lv, lbl_status, g_last_filter);
    } else if (AIECON && AIECON->magic == AIECON_MAGIC && AIECON->msg_box) {
        AIECON->msg_box("File Manager", "Cannot delete item (folder not empty or protected).", DLG_BTN_OK);
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    int win = AIELIB->create_window("File Manager", 110, 45, 420, 305);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MAXIMIZE | AIE_WIN_RESTORE | AIE_WIN_MINIMIZE);
    }

    int btn_up      = AIELIB->add_button(win, 8, 6, 28, 20, "^");
    int btn_ref     = AIELIB->add_button(win, 40, 6, 32, 20, "Ref");
    AIELIB->add_label(win, 78, 8, "Search:");
    int edit_search = AIELIB->add_edit(win, 140, 6, 264, 20, "");
    int lv          = AIELIB->add_listview(win, 8, 32, 396, 232);

    if (AIELIB->set_control_anchor) {
        AIELIB->set_control_anchor(win, edit_search, AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP | AIE_ANCHOR_RIGHT);
        AIELIB->set_control_anchor(win, lv, AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP | AIE_ANCHOR_RIGHT | AIE_ANCHOR_BOTTOM);
    }

    int lbl_status    = -1;
    int search_active = 0;


    fm_reload(win, lv, lbl_status, g_last_filter);
    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        int clicked    = AIELIB->get_clicked_control(win);
        int dblclicked = AIELIB->get_dblclicked_control ? AIELIB->get_dblclicked_control(win) : -1;
        char ch        = AIELIB->get_char ? AIELIB->get_char(win) : 0;

        if (AIELIB->get_control_checked) {
            int cur_idx = AIELIB->get_control_checked(win, lv);
            if (cur_idx >= 0 && cur_idx < g_vis_count && cur_idx != g_sel_idx) {
                g_sel_idx = cur_idx;
                if (!g_at_drives) {
                    AIELIB->set_control_text(win, lbl_status, g_rows[g_sel_idx]);
                }
            }
        }

        int rx = 0, ry = 0;
        if (!g_at_drives && AIELIB->get_right_click && AIELIB->get_right_click(win, &rx, &ry)) {
            int hit_idx = (ry - 34) / 20;
            if (hit_idx >= 0 && hit_idx < g_vis_count) {
                g_sel_idx = hit_idx;
                if (AIELIB->set_listview_data) {
                    AIELIB->set_listview_data(win, lv, g_row_ptrs, g_vis_count, g_sel_idx, 0);
                }
                AIELIB->set_control_text(win, lbl_status, g_rows[g_sel_idx]);
            }

            if (AIELIB->menu_begin && AIELIB->menu_add_item && AIELIB->menu_show) {
                AIELIB->menu_begin(win, rx, ry);
                AIELIB->menu_add_item(FM_MENU_NEW_FOLDER, "New Folder");
                if (g_vis_count > 0) {
                    AIELIB->menu_add_item(FM_MENU_DELETE, "Delete");
                }
                AIELIB->menu_show();
            }
        }

        int mitem = AIELIB->get_clicked_menu_item ? AIELIB->get_clicked_menu_item(win) : -1;
        if (mitem == FM_MENU_NEW_FOLDER) {
            search_active = 0;
            fm_prompt_new_folder(win, lv, lbl_status);
        } else if (mitem == FM_MENU_DELETE) {
            search_active = 0;
            fm_delete_selected(win, lv, lbl_status);
        }

        if (clicked == edit_search) {
            search_active = 1;
        } else if (clicked == lv || clicked == btn_up || clicked == btn_ref) {
            search_active = 0;
        }

        if (search_active && ch >= 32 && ch <= 126) {
            int flen = str_len(g_last_filter);
            if (flen < 63) {
                g_last_filter[flen] = ch;
                g_last_filter[flen + 1] = 0;
                g_sel_idx = 0;
                fm_apply_filter(win, lv, lbl_status, g_last_filter);
            }
        } else if (search_active && ch == '\b') {
            int flen = str_len(g_last_filter);
            if (flen > 0) {
                g_last_filter[flen - 1] = 0;
                g_sel_idx = 0;
                fm_apply_filter(win, lv, lbl_status, g_last_filter);
            }
        }

        if (AIELIB->get_control_checked) {
            int cur_idx = AIELIB->get_control_checked(win, lv);
            if (cur_idx >= 0 && cur_idx < g_vis_count && cur_idx != g_sel_idx) {
                g_sel_idx = cur_idx;
                if (!g_at_drives) {
                    AIELIB->set_control_text(win, lbl_status, g_rows[g_sel_idx]);
                }
            }
        }

        if (clicked == btn_up) {
            search_active = 0;
            fm_go_up(win, lv, edit_search, lbl_status);
        } else if (clicked == btn_ref) {
            search_active = 0;
            fm_reload(win, lv, lbl_status, g_last_filter);
        } else if (dblclicked == lv || ch == '\r' || ch == '\n') {
            search_active = 0;
            fm_open_selected(win, lv, edit_search, lbl_status);
        } else if (!search_active && ch == '\b') {
            fm_go_up(win, lv, edit_search, lbl_status);
        } else if (ch == 27) {
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}
