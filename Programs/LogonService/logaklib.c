#include "logaklib.h"
#include "../InterfaceEngine/aieapi.h"
#include "../Akrylkernel/systable.h"

static void logak_wait_sec(int sec) {
    if (SYS_TABLE && SYS_TABLE->time_get) {
        uint8_t h = 0, m = 0, s = 0, last_s = 255;
        int elapsed = 0;
        while (elapsed <= sec) {
            SYS_TABLE->time_get(&h, &m, &s);
            if (s != last_s) {
                last_s = s;
                elapsed++;
            }
            __asm__ __volatile__("hlt");
        }
    } else {
        for (volatile uint32_t i = 0; i < 600000000U * (uint32_t)sec; i++) {
            __asm__ __volatile__("nop");
        }
    }
}

static int logak_show_logon(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("pause");
    }

    int win = AIELIB->create_window("Welcome to AkrylOS", 190, 160, 260, 120);
    if (win < 0) return 0;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, 0);
    }

    AIELIB->add_label(win, 24, 20, "Click OK to start Session 1.");
    int btn_ok = AIELIB->add_button(win, 90, 56, 80, 24, "OK");

    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        int clk = AIELIB->get_clicked_control(win);
        char ch = AIELIB->get_char ? AIELIB->get_char(win) : 0;
        if (clk == btn_ok || ch == '\r' || ch == '\n' || ch == ' ') {
            AIELIB->close_window(win);

            int load_win = AIELIB->create_window("AkrylOS Logon", 170, 165, 300, 100);
            if (load_win >= 0) {
                if (AIELIB->set_window_buttons) {
                    AIELIB->set_window_buttons(load_win, 0);
                }
                AIELIB->add_label(load_win, 22, 26, "Loading your personal settings...");
                AIELIB->show_window(load_win);
                logak_wait_sec(1);
                AIELIB->close_window(load_win);
            }

            LOGAKLIB->session_id = 1;
            return 1;
        }
        __asm__ __volatile__("pause");
    }

    return 0;
}

static void logak_show_shutdown_progress(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("pause");
    }

    int win = AIELIB->create_window("Shutdown", 170, 165, 300, 100);
    if (win < 0) return;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, 0);
    }

    int lbl = AIELIB->add_label(win, 22, 26, "Saving your settings...");
    AIELIB->show_window(win);
    logak_wait_sec(1);

    if (lbl >= 0 && AIELIB->set_control_text) {
        AIELIB->set_control_text(win, lbl, "AkrylOS is shutting down...");
    }
    logak_wait_sec(1);
    AIELIB->close_window(win);
}

static void logak_show_safe_shutdown(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("pause");
    }

    int safe_win = AIELIB->create_window("Shutdown", 170, 165, 300, 95);
    if (safe_win < 0) return;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(safe_win, 0);
    }

    AIELIB->add_label(safe_win, 18, 28, "It is now safe to turn off your PC.");
    AIELIB->show_window(safe_win);
}

static void logak_request_logoff(void) {
    LOGAKLIB->logoff_requested = 1;
    LOGAKLIB->session_id = 0;
}

int lib_init(void) {
    LOGAKLIB->session_id            = 0;
    LOGAKLIB->logoff_requested      = 0;
    LOGAKLIB->server_running        = 0;
    LOGAKLIB->run_session_loop      = 0;
    LOGAKLIB->show_logon            = logak_show_logon;
    LOGAKLIB->show_shutdown_progress = logak_show_shutdown_progress;
    LOGAKLIB->show_safe_shutdown    = logak_show_safe_shutdown;
    LOGAKLIB->request_logoff        = logak_request_logoff;
    LOGAKLIB->magic                 = LOGAKLIB_MAGIC;
    return 1;
}
