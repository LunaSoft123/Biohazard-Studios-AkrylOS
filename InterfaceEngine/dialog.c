#include <stdint.h>
#include "dialog.h"
#include "aieapi.h"

int dialog_msg(const char* title, const char* text, int buttons) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC) return DLG_RES_NONE;

    // Split the input text into lines (up to 4 lines of 42 characters) to calculate the window size
    char lines[4][44];
    int line_cnt = 0;
    int max_cols = 18;

    const char* p = text ? text : "";
    while (*p && line_cnt < 4) {
        int c = 0;
        while (*p && *p != '\n' && c < 42) {
            lines[line_cnt][c++] = *p++;
        }
        lines[line_cnt][c] = '\0';
        if (c > max_cols) max_cols = c;
        if (*p == '\n') p++;
        line_cnt++;
    }
    if (line_cnt == 0) {
        lines[0][0] = '\0';
        line_cnt = 1;
    }

    int win_w = max_cols * 8 + 36;
    if (win_w < 210) win_w = 210;
    if (win_w > 390) win_w = 390;

    int win_h = 68 + line_cnt * 18;
    int win_x = (640 - win_w) / 2;
    int win_y = (454 - win_h) / 2;

    int win = AIELIB->create_window(title ? title : "Message", win_x, win_y, win_w, win_h);
    if (win < 0) return DLG_RES_NONE;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE);
    }

    for (int i = 0; i < line_cnt; i++) {
        AIELIB->add_label(win, 14, 10 + i * 18, lines[i]);
    }

    int client_w = win_w - 8;
    int btn_y    = win_h - 58;
    int btn1     = -1;
    int btn2     = -1;

    if (buttons == DLG_BTN_OKCANCEL) {
        int bx = (client_w - (76 * 2 + 12)) / 2;
        btn1 = AIELIB->add_button(win, bx, btn_y, 76, 24, "OK");
        btn2 = AIELIB->add_button(win, bx + 88, btn_y, 76, 24, "Cancel");
    } else if (buttons == DLG_BTN_YESNO) {
        int bx = (client_w - (76 * 2 + 12)) / 2;
        btn1 = AIELIB->add_button(win, bx, btn_y, 76, 24, "Yes");
        btn2 = AIELIB->add_button(win, bx + 88, btn_y, 76, 24, "No");
    } else {
        int bx = (client_w - 84) / 2;
        btn1 = AIELIB->add_button(win, bx, btn_y, 84, 24, "OK");
    }

    AIELIB->show_window(win);

    int res = (buttons == DLG_BTN_YESNO) ? DLG_RES_NO : DLG_RES_CANCEL;

    while (AIELIB->is_window_open(win)) {
        char ch = AIELIB->get_char(win);
        if (ch == '\r' || ch == '\n') {
            res = (buttons == DLG_BTN_YESNO) ? DLG_RES_YES : DLG_RES_OK;
            AIELIB->close_window(win);
            break;
        } else if (ch == 27) { // ESC
            res = (buttons == DLG_BTN_YESNO) ? DLG_RES_NO : DLG_RES_CANCEL;
            AIELIB->close_window(win);
            break;
        }

        int clk = AIELIB->get_clicked_control(win);
        if (clk >= 0) {
            if (clk == btn1) {
                res = (buttons == DLG_BTN_YESNO) ? DLG_RES_YES : DLG_RES_OK;
                AIELIB->close_window(win);
                break;
            } else if (clk == btn2) {
                res = (buttons == DLG_BTN_YESNO) ? DLG_RES_NO : DLG_RES_CANCEL;
                AIELIB->close_window(win);
                break;
            }
        }

        __asm__ __volatile__("hlt");
    }

    return res;
}
