#include <stdint.h>
#include "colorchoose.h"
#include "aieapi.h"

static const char* const g_vga_color_names[16] = {
    "0: Black",
    "1: Blue",
    "2: Green",
    "3: Cyan",
    "4: Red",
    "5: Magenta",
    "6: Brown",
    "7: Light Gray",
    "8: Dark Gray",
    "9: Light Blue",
    "10: Light Green",
    "11: Light Cyan",
    "12: Light Red",
    "13: Light Magenta",
    "14: Yellow",
    "15: White"
};

static void draw_palette_preview(int win, int canvas, uint8_t sel_color) {
    // Draw 16 palette cells (2 rows of 8 colors, 28x28 cells)
    for (int i = 0; i < 16; i++) {
        int col = i & 7;
        int row = i >> 3;
        int cx = 4 + col * 30;
        int cy = 4 + row * 30;

        // Selection frame around the active color
        if ((uint8_t)i == sel_color) {
            AIELIB->canvas_fill_rect(win, canvas, cx - 2, cy - 2, 30, 30, 0x0F);
            AIELIB->canvas_fill_rect(win, canvas, cx - 1, cy - 1, 28, 28, 0x00);
        } else {
            AIELIB->canvas_fill_rect(win, canvas, cx - 2, cy - 2, 30, 30, 0x07);
        }
        AIELIB->canvas_fill_rect(win, canvas, cx, cy, 26, 26, (uint8_t)i);
    }

    // On the right we draw a large square preview of the currently selected color
    AIELIB->canvas_fill_rect(win, canvas, 250, 2, 58, 60, 0x00);
    AIELIB->canvas_fill_rect(win, canvas, 252, 4, 54, 56, sel_color);
}

int colorchoose_dialog(const char* title, uint8_t initial_color, uint8_t* out_color) {
    if (!AIELIB || AIELIB->magic != AIELIB_MAGIC || !out_color) return 0;

    uint8_t cur_color = (uint8_t)(initial_color & 0x0F);

    int win = AIELIB->create_window(title ? title : "Choose Color", 155, 115, 336, 178);
    if (win < 0) return 0;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE);
    }

    int canvas   = AIELIB->add_canvas(win, 10, 8, 312, 64);
    int lbl_name = AIELIB->add_label(win, 10, 80, g_vga_color_names[cur_color]);

    int btn_prev = AIELIB->add_button(win, 10,  104, 42, 24, "<");
    int btn_next = AIELIB->add_button(win, 58,  104, 42, 24, ">");
    int btn_ok   = AIELIB->add_button(win, 162, 104, 76, 24, "OK");
    int btn_cncl = AIELIB->add_button(win, 244, 104, 78, 24, "Cancel");

    draw_palette_preview(win, canvas, cur_color);
    AIELIB->show_window(win);

    int result = 0;

    while (AIELIB->is_window_open(win)) {
        char ch = AIELIB->get_char(win);
        if (ch == '\r' || ch == '\n') {
            *out_color = cur_color;
            result = 1;
            AIELIB->close_window(win);
            break;
        } else if (ch == 27) {
            result = 0;
            AIELIB->close_window(win);
            break;
        }

        int clk = AIELIB->get_clicked_control(win);
        if (clk == btn_prev) {
            cur_color = (uint8_t)((cur_color + 15) & 0x0F);
            draw_palette_preview(win, canvas, cur_color);
            AIELIB->set_control_text(win, lbl_name, g_vga_color_names[cur_color]);
        } else if (clk == btn_next) {
            cur_color = (uint8_t)((cur_color + 1) & 0x0F);
            draw_palette_preview(win, canvas, cur_color);
            AIELIB->set_control_text(win, lbl_name, g_vga_color_names[cur_color]);
        } else if (clk == btn_ok) {
            *out_color = cur_color;
            result = 1;
            AIELIB->close_window(win);
            break;
        } else if (clk == btn_cncl) {
            result = 0;
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }

    return result;
}
