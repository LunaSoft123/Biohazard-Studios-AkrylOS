#include "logaklib.h"
#include "../InterfaceEngine/aieapi.h"
#include "../Akrylkernel/systable.h"

#define LOGON_CFG_PATH "C:\\AKRYLOS\\CONFIG\\LOGONSRV.CFG"

static int logonsrv_check_users_exist(void) {
    if (!SYS_TABLE || !SYS_TABLE->fs_list_entry) return 0;
    char name[13];
    uint8_t attr = 0;
    uint32_t size = 0;
    for (uint32_t idx = 0; idx < 64; idx++) {
        if (!SYS_TABLE->fs_list_entry("C:\\USERS", idx, name, &attr, &size)) {
            break;
        }
        if (name[0] == '.') continue;
        if (attr & 0x10) {
            return 1;
        }
    }
    return 0;
}

static void logonsrv_show_no_users_error(void) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) return;
    int err_win = AIELIB->create_window("Logon Error", 150, 160, 340, 110);
    if (err_win < 0) return;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(err_win, 0);
    }
    AIELIB->add_label(err_win, 18, 22, "Session 1 Error: No users in C:\\USERS!");
    int btn_ok = AIELIB->add_button(err_win, 130, 56, 80, 24, "OK");
    AIELIB->show_window(err_win);

    while (AIELIB->is_window_open(err_win)) {
        int clk = AIELIB->get_clicked_control(err_win);
        char ch = AIELIB->get_char ? AIELIB->get_char(err_win) : 0;
        if (clk == btn_ok || ch == '\r' || ch == '\n' || ch == ' ') {
            AIELIB->close_window(err_win);
            break;
        }
        __asm__ __volatile__("pause");
    }
}

static int logonsrv_read_shell_cfg(char* out_path, int max_len) {
    if (!out_path || max_len <= 1 || !SYS_TABLE || !SYS_TABLE->fs_read_file) return 0;
    out_path[0] = '\0';

    char buf[256];
    uint32_t out_sz = 0;
    if (!SYS_TABLE->fs_read_file(LOGON_CFG_PATH, (uint8_t*)buf, sizeof(buf) - 1, &out_sz) || out_sz == 0) {
        return 0;
    }
    buf[out_sz] = '\0';

    char* p = buf;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        if (*p == '#' || *p == ';') {
            while (*p && *p != '\n') p++;
            continue;
        }
        if (p[0] == 's' && p[1] == 'h' && p[2] == 'e' && p[3] == 'l' && p[4] == 'l' && p[5] == '=') {
            p += 6;
            while (*p == ' ' || *p == '\t') p++;
            int k = 0;
            while (*p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t' && k < max_len - 1) {
                out_path[k++] = *p++;
            }
            out_path[k] = '\0';
            return k > 0;
        }
        while (*p && *p != '\n') p++;
    }
    return 0;
}

static void logonsrv_launch_shell(void) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC || !AIELIB->get_desktop) return;
    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
    if (!desk) return;

    char shell_path[64];
    if (logonsrv_read_shell_cfg(shell_path, sizeof(shell_path)) && AIELIB->run_app) {
        AIELIB->run_app(shell_path);
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || LOGAKLIB->magic != LOGAKLIB_MAGIC) {
        __asm__ __volatile__("pause");
    }

    if (LOGAKLIB->server_running || LOGAKLIB->session_id != 0) return 0;
    LOGAKLIB->server_running = 1;

    while (1) {
        LOGAKLIB->session_id = 0;
        LOGAKLIB->logoff_requested = 0;
        LOGAKLIB->power_action = 0;

        if (LOGAKLIB->show_logon && LOGAKLIB->show_logon()) {
            if (!logonsrv_check_users_exist()) {
                LOGAKLIB->session_id = 0;
                logonsrv_show_no_users_error();
                continue;
            }

            logonsrv_launch_shell();
            while (!LOGAKLIB->logoff_requested) {
                __asm__ __volatile__("pause");
            }

            LOGAKLIB->session_id = 0;

            if (LOGAKLIB->power_action != 0) {
                int act = LOGAKLIB->power_action;
                if (LOGAKLIB->show_shutdown_progress) {
                    LOGAKLIB->show_shutdown_progress();
                }
                if (act == 1) {
                    if (SYS_TABLE && SYS_TABLE->hal_reboot) {
                        SYS_TABLE->hal_reboot();
                    }
                } else {
                    if (SYS_TABLE && SYS_TABLE->hal_shutdown) {
                        SYS_TABLE->hal_shutdown();
                    }
                    if (LOGAKLIB->show_safe_shutdown) {
                        LOGAKLIB->show_safe_shutdown();
                    }
                }
                while (1) {
                    __asm__ __volatile__("cli; hlt");
                }
            }
        }
        __asm__ __volatile__("pause");
    }

    return 0;
}
