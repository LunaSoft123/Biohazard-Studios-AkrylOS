#include "../../Akrylkernel/systable.h"
#include "../../InterfaceEngine/aieapi.h"
#include "../../InterfaceEngine/aielib.h"
#include "taskman.h"

#define TM_MAX_PROCS 32
#define TM_ITEM_LEN  32

static void append_str(char* dst, int* pos, int max, const char* src) {
    if (!src) return;
    int i = 0;
    while (src[i] && *pos < max - 1) {
        dst[(*pos)++] = src[i++];
    }
    dst[*pos] = '\0';
}

static void append_int(char* dst, int* pos, int max, int val) {
    char tmp[16];
    int n = 0;
    if (val < 0) {
        if (*pos < max - 1) dst[(*pos)++] = '-';
        val = -val;
    }
    if (val == 0) {
        tmp[n++] = '0';
    } else {
        while (val > 0 && n < 15) {
            tmp[n++] = (char)('0' + (val % 10));
            val /= 10;
        }
    }
    while (n > 0 && *pos < max - 1) {
        dst[(*pos)++] = tmp[--n];
    }
    dst[*pos] = '\0';
}

static const char* base_name(const char* path) {
    if (!path || !path[0]) return "SYSTEM";
    const char* last = path;
    for (int i = 0; path[i]; i++) {
        if (path[i] == '\\' || path[i] == '/') last = &path[i + 1];
    }
    return last[0] ? last : "SYSTEM";
}

static void refresh_procs(int win, int list_ctrl, int status_lbl,
                          int* pid_map, int* out_total,
                          int selected_idx, int scroll_pos) {
    static char item_buf[TM_MAX_PROCS][TM_ITEM_LEN];
    const char* item_ptrs[TM_MAX_PROCS];
    int total = 0;

    if (SYS_TABLE && SYS_TABLE->sched_get_task_info) {
        for (int pid = 0; pid < TM_MAX_PROCS; pid++) {
            char name[24];
            uint32_t cr3 = 0;
            name[0] = '\0';
            if (!SYS_TABLE->sched_get_task_info(pid, name, &cr3)) continue;

            pid_map[total] = pid;
            int pos = 0;
            item_buf[total][0] = '\0';

            append_str(item_buf[total], &pos, TM_ITEM_LEN, "[");
            append_int(item_buf[total], &pos, TM_ITEM_LEN, pid);
            append_str(item_buf[total], &pos, TM_ITEM_LEN, "] ");
            append_str(item_buf[total], &pos, TM_ITEM_LEN, base_name(name));

            if (pid <= 2) {
                append_str(item_buf[total], &pos, TM_ITEM_LEN, " [SYS]");
            } else {
                append_str(item_buf[total], &pos, TM_ITEM_LEN, " [USERTEST]");
            }

            item_ptrs[total] = item_buf[total];
            total++;
        }
    }

    if (selected_idx >= total) selected_idx = total - 1;
    if (selected_idx < 0) selected_idx = 0;
    if (scroll_pos > selected_idx) scroll_pos = selected_idx;
    if (scroll_pos < 0) scroll_pos = 0;

    if (AIELIB->set_listview_data) {
        AIELIB->set_listview_data(win, list_ctrl, item_ptrs, total, selected_idx, scroll_pos);
    }

    char stat[48];
    int spos = 0;
    stat[0] = '\0';
    append_str(stat, &spos, sizeof(stat), "Processes: ");
    append_int(stat, &spos, sizeof(stat), total);
    if (SYS_TABLE && SYS_TABLE->mem_get_free_kb) {
        append_str(stat, &spos, sizeof(stat), " | Free: ");
        append_int(stat, &spos, sizeof(stat), (int)(SYS_TABLE->mem_get_free_kb() / 1024));
        append_str(stat, &spos, sizeof(stat), " MB");
    }
    AIELIB->set_control_text(win, status_lbl, stat);
    *out_total = total;
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window || !AIELIB->get_desktop) {
        __asm__ __volatile__("hlt");
    }

    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();

    int win = AIELIB->create_window("Task Manager", 150, 70, 340, 240);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MINIMIZE);
    }

    AIELIB->add_label(win, 12, 8, "Active Processes:");

    int list_ctrl = AIELIB->add_listview(win, 12, 26, 310, 120);
    int btn_refresh = AIELIB->add_button(win, 12, 154, 90, 24, "Refresh");
    int btn_kill    = AIELIB->add_button(win, 232, 154, 90, 24, "Kill Task");
    int status_lbl  = AIELIB->add_label(win, 12, 186, "Ready");

    if (AIELIB->set_control_anchor) {
        AIELIB->set_control_anchor(win, list_ctrl,   AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP | AIE_ANCHOR_RIGHT | AIE_ANCHOR_BOTTOM);
        AIELIB->set_control_anchor(win, btn_refresh, AIE_ANCHOR_LEFT | AIE_ANCHOR_BOTTOM);
        AIELIB->set_control_anchor(win, btn_kill,    AIE_ANCHOR_RIGHT | AIE_ANCHOR_BOTTOM);
        AIELIB->set_control_anchor(win, status_lbl,  AIE_ANCHOR_LEFT | AIE_ANCHOR_BOTTOM);
    }

    int pid_map[TM_MAX_PROCS];
    for (int i = 0; i < TM_MAX_PROCS; i++) pid_map[i] = -1;
    int total = 0;

    refresh_procs(win, list_ctrl, status_lbl, pid_map, &total, 0, 0);
    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        int clicked = AIELIB->get_clicked_control(win);
        if (clicked >= 0) {
            int sel = 0;
            int scr = 0;
            if (desk && list_ctrl >= 0 && list_ctrl < AIE_MAX_CONTROLS) {
                sel = desk->windows[win].controls[list_ctrl].val;
                scr = desk->windows[win].controls[list_ctrl].scroll;
            }

            if (clicked == btn_refresh) {
                refresh_procs(win, list_ctrl, status_lbl, pid_map, &total, sel, scr);
            } else if (clicked == btn_kill) {
                if (sel >= 0 && sel < total) {
                    int target_pid = pid_map[sel];
                    if (target_pid >= 0 && SYS_TABLE && SYS_TABLE->sched_kill_task) {
                        SYS_TABLE->sched_kill_task(target_pid);
                    }
                }
                refresh_procs(win, list_ctrl, status_lbl, pid_map, &total, sel, scr);
            }
        }
        __asm__ __volatile__("hlt");
    }

    return 0;
}
