#include <stdint.h>
#include "hlprdme.h"
#include "aieapi.h"

#define HLP_MAX_LINES 10
#define HLP_MAX_COLS  46

void hlprdme_show(const char* title, const char* text) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC) return;

    char lines[HLP_MAX_LINES][HLP_MAX_COLS + 2];
    int line_cnt = 0;
    int max_cols = 24;

    const char* p = text ? text : "";
    while (*p && line_cnt < HLP_MAX_LINES) {
        int c = 0;
        while (*p && *p != '\n' && c < HLP_MAX_COLS) {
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

    int win_w = max_cols * 8 + 32;
    if (win_w < 240) win_w = 240;
    if (win_w > 410) win_w = 410;

    int win_h = 66 + line_cnt * 17;
    int win_x = (640 - win_w) / 2;
    int win_y = (454 - win_h) / 2;

    int win = AIELIB->create_window(title ? title : "Help / Readme", win_x, win_y, win_w, win_h);
    if (win < 0) return;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE);
    }

    for (int i = 0; i < line_cnt; i++) {
        AIELIB->add_label(win, 12, 8 + i * 17, lines[i]);
    }

    int client_w = win_w - 8;
    int btn_ok = AIELIB->add_button(win, (client_w - 84) / 2, win_h - 56, 84, 24, "OK");

    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        char ch = AIELIB->get_char(win);
        if (ch == '\r' || ch == '\n' || ch == 27) {
            AIELIB->close_window(win);
            break;
        }

        int clk = AIELIB->get_clicked_control(win);
        if (clk == btn_ok) {
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }
}
