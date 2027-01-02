#include <stdint.h>
#include "../InterfaceEngine/aieapi.h"
#include "../InterfaceEngine/aiecon.h"

enum {
    MI_RUNLBA = 1,
    MI_EXIT,
    MI_OPEN,
    MI_MSG,
    MI_COLOR,
    MI_HELP
};

static void launch_prg(const char* path) {
    if (!AIELIB->get_desktop) return;
    AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
    if (desk && desk->launch_path[0] == '\0') {
        int k = 0;
        while (path[k] && k < 63) {
            desk->launch_path[k] = path[k];
            k++;
        }
        desk->launch_path[k] = '\0';
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    int win = AIELIB->create_window("Control Window", 130, 75, 380, 318);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MAXIMIZE | AIE_WIN_RESTORE | AIE_WIN_MINIMIZE);
    }

    int mb_file = AIELIB->add_menubar_item(win, "File");
    int mb_dlg  = AIELIB->add_menubar_item(win, "Dialogs");

    // 1. Basic controls (Label, Edit, Button)
    AIELIB->add_label(win, 14, 12, "Input text:");
    int edt = AIELIB->add_edit(win, 110, 8, 250, 24, "AkrylOS 0.6e Controls");

    // 2. ProgressBar with blue cubes
    int progress = 40;
    AIELIB->add_label(win, 14, 44, "ProgressBar:");
    int pb        = AIELIB->add_progressbar(win, 110, 40, 170, 22, progress);
    int btn_minus = AIELIB->add_button(win, 288, 40, 32, 22, "-");
    int btn_plus  = AIELIB->add_button(win, 328, 40, 32, 22, "+");

    // 3. ListView with selection and scrolling
    const char* items[] = {
        "01. Label & Button",
        "02. Text Edit Box",
        "03. Blue Cube ProgressBar",
        "04. Native ListView",
        "05. MenuBar & PopupMenu",
        "06. Canvas Drawing",
        "07. Window NoFrame Mode"
    };
    int item_count = 7;
    int sel_idx    = 2;
    int scroll_off = 0;
    int vis_rows   = 5;

    AIELIB->add_label(win, 14, 72, "ListView:");
    int lv = AIELIB->add_listview(win, 14, 92, 266, 100);
    if (AIELIB->set_listview_data) {
        AIELIB->set_listview_data(win, lv, items, item_count, sel_idx, scroll_off);
    }

    int btn_up   = AIELIB->add_button(win, 288, 92,  72, 28, "Up");
    int btn_down = AIELIB->add_button(win, 288, 126, 72, 28, "Down");
    int btn_pick = AIELIB->add_button(win, 288, 160, 72, 32, "Select");

    int lbl_status = AIELIB->add_label(win, 14, 204, "Selected: 03. Blue Cube ProgressBar");
    int btn_close  = AIELIB->add_button(win, 260, 232, 100, 28, "Close");

    AIELIB->show_window(win);

    while (AIELIB->is_window_open(win)) {
        // Processing the top MenuBar
        int mb = AIELIB->get_clicked_menubar_item ? AIELIB->get_clicked_menubar_item(win) : -1;
        if (mb == mb_file) {
            AIELIB->menu_begin(win, 134, 118);
            AIELIB->menu_add_item(MI_RUNLBA, "Load AIECON (RUNLBA)");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MI_EXIT,   "Exit");
            AIELIB->menu_show();
        } else if (mb == mb_dlg) {
            AIELIB->menu_begin(win, 177, 118);
            AIELIB->menu_add_item(MI_OPEN,  "Open File...");
            AIELIB->menu_add_item(MI_MSG,   "Message Box...");
            AIELIB->menu_add_item(MI_COLOR, "Choose Color...");
            AIELIB->menu_add_item(MI_HELP,  "Help / Readme...");
            AIELIB->menu_show();
        }

        // Processing drop-down menu items
        int mi = AIELIB->get_clicked_menu_item ? AIELIB->get_clicked_menu_item(win) : -1;
        if (mi == MI_RUNLBA) {
            launch_prg("C:\\AKRYLOS\\RUNLBA.PRG");
            AIELIB->set_control_text(win, lbl_status, "Started RUNLBA.PRG");
        } else if (mi == MI_EXIT) {
            AIELIB->close_window(win);
            break;
        } else if (mi >= MI_OPEN && mi <= MI_HELP) {
            if (AIECON->magic != AIECON_MAGIC) {
                AIELIB->set_control_text(win, lbl_status, "Run File -> Load AIECON first!");
            } else if (mi == MI_OPEN && AIECON->open_file) {
                char picked[64];
                if (AIECON->open_file("Select File", "C:\\", "", OPENFILER_MODE_OPEN, picked, sizeof(picked))) {
                    AIELIB->set_control_text(win, lbl_status, picked);
                    AIELIB->set_control_text(win, edt, picked);
                }
            } else if (mi == MI_MSG && AIECON->msg_box) {
                int r = AIECON->msg_box("AkrylOS Dialog", "Test system MessageBox?", DLG_BTN_YESNO);
                AIELIB->set_control_text(win, lbl_status, (r == DLG_RES_YES) ? "Dialog: YES" : "Dialog: NO");
            } else if (mi == MI_COLOR && AIECON->choose_color) {
                uint8_t col = 1;
                if (AIECON->choose_color("Select Color", 1, &col)) {
                    AIELIB->set_control_text(win, lbl_status, "Color chosen!");
                }
            } else if (mi == MI_HELP && AIECON->show_help) {
                AIECON->show_help("AkrylOS Help", "AIECON.LBA Common Dialogs:\n- Open / Save File\n- Message Box\n- Color Chooser\n- Help / Readme");
            }
        }

        int clicked = AIELIB->get_clicked_control(win);
        char ch = AIELIB->get_char ? AIELIB->get_char(win) : 0;

        if (clicked == btn_close || ch == 27) {
            AIELIB->close_window(win);
            break;
        }

        if (clicked == btn_minus && AIELIB->set_progressbar_value) {
            progress -= 10;
            if (progress < 0) progress = 0;
            AIELIB->set_progressbar_value(win, pb, progress);
        } else if (clicked == btn_plus && AIELIB->set_progressbar_value) {
            progress += 10;
            if (progress > 100) progress = 100;
            AIELIB->set_progressbar_value(win, pb, progress);
        }

        if (clicked == btn_up && sel_idx > 0) {
            sel_idx--;
            if (sel_idx < scroll_off) scroll_off = sel_idx;
            if (AIELIB->set_listview_data) {
                AIELIB->set_listview_data(win, lv, items, item_count, sel_idx, scroll_off);
            }
            AIELIB->set_control_text(win, lbl_status, items[sel_idx]);
        } else if (clicked == btn_down && sel_idx < item_count - 1) {
            sel_idx++;
            if (sel_idx >= scroll_off + vis_rows) scroll_off = sel_idx - vis_rows + 1;
            if (AIELIB->set_listview_data) {
                AIELIB->set_listview_data(win, lv, items, item_count, sel_idx, scroll_off);
            }
            AIELIB->set_control_text(win, lbl_status, items[sel_idx]);
        } else if (clicked == btn_pick) {
            AIELIB->set_control_text(win, edt, items[sel_idx]);
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}
