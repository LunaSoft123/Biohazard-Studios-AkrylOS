#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../InterfaceEngine/aieapi.h"
#include "../LogonService/logaklib.h"

enum {
    MENU_CMD_PROMPT = 1,
    MENU_FILE_MGR,
    MENU_NOTEPAD,
    MENU_SYS_INFO,
    MENU_TASK_MGR,
    MENU_RESTART,
    MENU_SHUTDOWN
};

static void desktop_update_clock(int taskbar, int lbl_clock, uint8_t* last_min) {
    if (!SYS_TABLE || !SYS_TABLE->time_get || lbl_clock < 0) return;

    uint8_t hh = 0, mm = 0, ss = 0;
    SYS_TABLE->time_get(&hh, &mm, &ss);
    if (mm == *last_min) return;
    *last_min = mm;

    char buf[8];
    buf[0] = (char)('0' + (hh / 10) % 10);
    buf[1] = (char)('0' + (hh % 10));
    buf[2] = ':';
    buf[3] = (char)('0' + (mm / 10) % 10);
    buf[4] = (char)('0' + (mm % 10));
    buf[5] = '\0';

    AIELIB->set_control_text(taskbar, lbl_clock, buf);
}

static void desktop_do_shutdown(int is_reboot) {
    if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC && LOGAKLIB->show_shutdown_progress) {
        LOGAKLIB->show_shutdown_progress();
    }

    if (is_reboot) {
        if (SYS_TABLE && SYS_TABLE->hal_reboot) {
            SYS_TABLE->hal_reboot();
        }
    } else {
        if (SYS_TABLE && SYS_TABLE->hal_shutdown) {
            SYS_TABLE->hal_shutdown();
        }
        if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC && LOGAKLIB->show_safe_shutdown) {
            LOGAKLIB->show_safe_shutdown();
        }
    }

    while (1) {
        __asm__ __volatile__("cli; hlt");
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_taskbar) {
        __asm__ __volatile__("hlt");
    }

    int scr_w = 640, scr_h = 480;
    if (AIELIB->get_screen_size) {
        AIELIB->get_screen_size(&scr_w, &scr_h);
    } else if (SYS_TABLE && SYS_TABLE->disp_w > 0 && SYS_TABLE->disp_h > 0) {
        scr_w = (int)SYS_TABLE->disp_w;
        scr_h = (int)SYS_TABLE->disp_h;
    }

    int taskbar = AIELIB->create_taskbar(26);
    if (taskbar < 0) return 1;

    int btn_start = AIELIB->add_button(taskbar, 4, 3, 58, 20, "Start");

    if (AIELIB->add_panel) {
        AIELIB->add_panel(taskbar, scr_w - 64, 3, 60, 20, 1);
    }
    int lbl_clock = AIELIB->add_label(taskbar, scr_w - 56, 5, "00:00");
    uint8_t last_min = 0xFF;
    desktop_update_clock(taskbar, lbl_clock, &last_min);

    AIELIB->show_window(taskbar);

    while (AIELIB->is_window_open(taskbar)) {
        desktop_update_clock(taskbar, lbl_clock, &last_min);

        int rx = 0, ry = 0;
        if (AIELIB->get_right_click && AIELIB->get_right_click(taskbar, &rx, &ry)) {
            int menu_y = scr_h - 26 - 84;
            if (menu_y < 0) menu_y = 0;
            AIELIB->menu_begin(taskbar, rx, menu_y);
            AIELIB->menu_add_item(MENU_TASK_MGR,   "Task Manager");
            AIELIB->menu_add_item(MENU_SYS_INFO,   "System Info");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MENU_CMD_PROMPT, "Command Prompt");
            AIELIB->menu_show();
        }

        int clk = AIELIB->get_clicked_control(taskbar);
        if (clk == btn_start) {
            int menu_y = scr_h - 26 - 148;
            if (menu_y < 0) menu_y = 0;

            AIELIB->menu_begin(taskbar, 4, menu_y);
            AIELIB->menu_add_item(MENU_CMD_PROMPT, "Command Prompt");
            AIELIB->menu_add_item(MENU_FILE_MGR,   "File Manager");
            AIELIB->menu_add_item(MENU_NOTEPAD,    "Notepad");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MENU_SYS_INFO,   "System Info");
            AIELIB->menu_add_item(MENU_TASK_MGR,   "Task Manager");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MENU_RESTART,    "Restart");
            AIELIB->menu_add_item(MENU_SHUTDOWN,   "Shut Down");
            AIELIB->menu_show();
        }

        int mitem = AIELIB->get_clicked_menu_item(taskbar);
        if (mitem > 0) {
            if (mitem == MENU_CMD_PROMPT) {
                AIELIB->run_app("C:\\AKRYLOS\\COMMAND.PRG");
            } else if (mitem == MENU_FILE_MGR) {
                AIELIB->run_app("C:\\AKRYLOS\\FILEMGR.PRG");
            } else if (mitem == MENU_NOTEPAD) {
                AIELIB->run_app("C:\\AKRYLOS\\NOTEPAD.PRG");
            } else if (mitem == MENU_SYS_INFO) {
                AIELIB->run_app("C:\\AKRYLOS\\SYSINFO.SET");
            } else if (mitem == MENU_TASK_MGR) {
                AIELIB->run_app("C:\\AKRYLOS\\TASKMAN.PRG");
            } else if (mitem == MENU_RESTART) {
                desktop_do_shutdown(1);
            } else if (mitem == MENU_SHUTDOWN) {
                desktop_do_shutdown(0);
            }
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}
