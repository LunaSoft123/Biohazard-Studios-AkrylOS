#include <stdint.h>
#include "../../../Akrylkernel/systable.h"
#include "../../../InterfaceEngine/aieapi.h"
#include "../../LogonService/logaklib.h"
#include "../setosui.h"

typedef struct {
    int lbl[6];
    int btn_logoff;
    char user_name[24];
    char prof_path[72];
    char sess_str[32];
} UserSetPage;

static void str_copy(char* dst, const char* src, int max_len) {
    int i = 0;
    while (src && src[i] && i < max_len - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void refresh_user_data(UserSetPage* p) {
    if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC) {
        if (LOGAKLIB->current_user[0]) {
            str_copy(p->user_name, LOGAKLIB->current_user, sizeof(p->user_name));
        } else {
            str_copy(p->user_name, "System", sizeof(p->user_name));
        }

        if (LOGAKLIB->profile_dir[0]) {
            str_copy(p->prof_path, LOGAKLIB->profile_dir, sizeof(p->prof_path));
        } else {
            str_copy(p->prof_path, "C:\\AKRYLOS\\SYSPROF", sizeof(p->prof_path));
        }

        if (LOGAKLIB->session_id == 1) {
            str_copy(p->sess_str, "Session 1 (Interactive User)", sizeof(p->sess_str));
        } else {
            str_copy(p->sess_str, "Session 0 (System Console)", sizeof(p->sess_str));
        }
    } else {
        str_copy(p->user_name, "Local User", sizeof(p->user_name));
        str_copy(p->prof_path, "C:\\AKRYLOS\\SYSPROF", sizeof(p->prof_path));
        str_copy(p->sess_str, "Standalone Session", sizeof(p->sess_str));
    }
}

static void update_tab(int win, int tab, const UserSetPage* p) {
    if (tab == 0) { /* Profile */
        AIELIB->set_control_text(win, p->lbl[0], "Current User:");
        AIELIB->set_control_text(win, p->lbl[1], p->user_name);
        AIELIB->set_control_text(win, p->lbl[2], "Profile Directory:");
        AIELIB->set_control_text(win, p->lbl[3], p->prof_path);
        AIELIB->set_control_text(win, p->lbl[4], "Active Session:");
        AIELIB->set_control_text(win, p->lbl[5], p->sess_str);
    } else { /* Session */
        AIELIB->set_control_text(win, p->lbl[0], "Logon Service:");
        AIELIB->set_control_text(win, p->lbl[1], "LOGAKLIB Session Manager");
        AIELIB->set_control_text(win, p->lbl[2], "Session Control:");
        AIELIB->set_control_text(win, p->lbl[3], "End current user session and");
        AIELIB->set_control_text(win, p->lbl[4], "return to the logon screen:");
        AIELIB->set_control_text(win, p->lbl[5], "");
    }

    if (AIELIB->invalidate_window) {
        AIELIB->invalidate_window(win);
    }
}

int lib_init(void) {
    if (!SETOSUI || SETOSUI->magic != SETOSUI_MAGIC || !SETOSUI->create) return 0;

    const char* tabs[] = { "Profile", "Session" };
    SetOsSheet sheet;
    if (!SETOSUI->create(&sheet, "User Accounts", tabs, 2)) return 0;

    UserSetPage page;
    refresh_user_data(&page);

    page.lbl[0] = AIELIB->add_label(sheet.win, 24, 48, "");
    page.lbl[1] = AIELIB->add_label(sheet.win, 36, 70, "");
    page.lbl[2] = AIELIB->add_label(sheet.win, 24, 106, "");
    page.lbl[3] = AIELIB->add_label(sheet.win, 36, 128, "");
    page.lbl[4] = AIELIB->add_label(sheet.win, 24, 164, "");
    page.lbl[5] = AIELIB->add_label(sheet.win, 36, 186, "");

    page.btn_logoff = AIELIB->add_button(sheet.win, 24, 232, 130, 24, "Log Off Session");

    update_tab(sheet.win, 0, &page);
    AIELIB->show_window(sheet.win);

    while (1) {
        int evt = SETOSUI->poll(&sheet);

        if (sheet.clicked_ctrl == page.btn_logoff) {
            if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC && LOGAKLIB->request_logoff) {
                SETOSUI->close(&sheet);
                LOGAKLIB->request_logoff();
                break;
            }
        }

        if (evt == SETOS_EVT_TAB) {
            update_tab(sheet.win, sheet.active_tab, &page);
        } else if (evt == SETOS_EVT_OK || evt == SETOS_EVT_CANCEL || evt == SETOS_EVT_CLOSE) {
            break;
        }
        __asm__ __volatile__("hlt");
    }

    return 1;
}
