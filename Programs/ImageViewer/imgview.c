#include "../../InterfaceEngine/aieapi.h"
#include "../../InterfaceEngine/aiecon.h"

static void str_copy(char* dst, const char* src, int max_len) {
    int i = 0;
    while (src && src[i] && i < max_len - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void open_bmp_dialog(int win, int img_ctrl, int lbl_status) {
    if (!AIECON || AIECON->magic != AIECON_MAGIC || !AIECON->open_file) {
        AIELIB->set_control_text(win, lbl_status, "Error: AIECON not loaded");
        return;
    }

    char path_buf[128];
    path_buf[0] = '\0';

    if (AIECON->open_file("Open Image", "C:\\", ".BMP", 0, path_buf, sizeof(path_buf))) {
        int res = AIELIB->load_image ? AIELIB->load_image(win, img_ctrl, path_buf) : 0;
        if (res == 1) {
            AIELIB->set_control_text(win, lbl_status, path_buf);
        } else if (res == -1) {
            AIELIB->set_control_text(win, lbl_status, "Error: out of memory");
        } else if (res == -2) {
            AIELIB->set_control_text(win, lbl_status, "Error: read failed or >512KB");
        } else if (res == -3) {
            AIELIB->set_control_text(win, lbl_status, "Error: not a real BMP (no BM)");
        } else {
            AIELIB->set_control_text(win, lbl_status, "Error: unsupported BMP format");
        }
        AIELIB->invalidate_window(win);
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    int win = AIELIB->create_window("Image Viewer", 140, 70, 360, 280);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MINIMIZE | AIE_WIN_MAXIMIZE);
    }

    int mb_file    = AIELIB->add_menubar_item(win, "File");
    int img_ctrl   = AIELIB->add_image(win, 6, 26, 344, 178, 0, 0, 0);
    int lbl_status = AIELIB->add_label(win, 8, 212, "File -> Open... (4/8/16/24/32-bit BMP)");

    if (AIELIB->set_control_anchor) {
        AIELIB->set_control_anchor(win, lbl_status, AIE_ANCHOR_LEFT | AIE_ANCHOR_BOTTOM);
    }

    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        int mb_clicked = AIELIB->get_clicked_menubar_item(win);
        if (mb_clicked == mb_file) {
            int mx = 0, my = 0;
            AIELIB->get_menubar_anchor(win, &mx, &my);
            AIELIB->menu_begin(win, mx, my);
            AIELIB->menu_add_item(1, "Open...");
            AIELIB->menu_add_item(2, "Exit");
            AIELIB->menu_show();
        }

        int menu_item = AIELIB->get_clicked_menu_item(win);
        if (menu_item == 1) {
            open_bmp_dialog(win, img_ctrl, lbl_status);
        } else if (menu_item == 2) {
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}
