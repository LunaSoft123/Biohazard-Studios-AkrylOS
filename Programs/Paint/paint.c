#include <stdint.h>
#include "paint.h"
#include "pnteng.h"
#include "../InterfaceEngine/aieapi.h"
#include "../InterfaceEngine/aiecon.h"
#include "../Akrylkernel/systable.h"

enum {
    MI_NEW = 1,
    MI_OPEN,
    MI_SAVE,
    MI_EXIT,
    MI_CHOOSE_COL,
    MI_ABOUT
};

static const char* const g_col_names[16] = {
    "Col: Black", "Col: Blue", "Col: Green", "Col: Cyan",
    "Col: Red", "Col: Magenta", "Col: Brown", "Col: LtGray",
    "Col: DkGray", "Col: LtBlue", "Col: LtGreen", "Col: LtCyan",
    "Col: LtRed", "Col: LtMag", "Col: Yellow", "Col: White"
};

static PntEngine g_eng;
static uint8_t g_pnteng_buf[0x10000] __attribute__((aligned(4096)));

static void load_pnteng_local(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC || !SYS_TABLE->fs_read_file) return;

    for (uint32_t i = 0; i < sizeof(g_pnteng_buf); i++) {
        g_pnteng_buf[i] = 0;
    }

    uint32_t out_sz = 0;
    if (SYS_TABLE->fs_read_file("C:\\AKRYLOS\\PNTENG.LBA", g_pnteng_buf, sizeof(g_pnteng_buf), &out_sz) && out_sz > 16) {
        uint32_t entry_rva = *(uint32_t*)(g_pnteng_buf + 4);
        int (*lib_entry)(uint32_t) = (int (*)(uint32_t))(g_pnteng_buf + entry_rva);
        lib_entry((uint32_t)g_pnteng_buf);
    }
}

int paint_run(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    int win = AIELIB->create_window("Paint", 140, 80, 340, 224);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MINIMIZE);
    }

    int mb_file  = AIELIB->add_menubar_item(win, "File");
    int mb_color = AIELIB->add_menubar_item(win, "Colors");
    int mb_help  = AIELIB->add_menubar_item(win, "Help");

    int btn_pencil = AIELIB->add_button(win, 8,  8,   72, 22, "Pencil");
    int btn_brush  = AIELIB->add_button(win, 8,  33,  72, 22, "Brush");
    int btn_eraser = AIELIB->add_button(win, 8,  58,  72, 22, "Eraser");
    int btn_fill   = AIELIB->add_button(win, 8,  83,  72, 22, "Fill");
    int btn_clear  = AIELIB->add_button(win, 8,  108, 72, 22, "Clear");
    int btn_pal    = AIELIB->add_button(win, 8,  134, 72, 22, "Color...");

    int canvas = AIELIB->add_canvas(win, 88, 8, PNT_CANVAS_W, PNT_CANVAS_H);

    int lbl_tool = AIELIB->add_label(win, 8,   162, "Tool: Pencil");
    int lbl_col  = AIELIB->add_label(win, 190, 162, g_col_names[0]);

    load_pnteng_local();

    if (PNTENG->magic == PNTENG_MAGIC) {
        PNTENG->init(&g_eng, win, canvas);
    }

    AIELIB->show_window(win);

    AieDesktopState* desk = AIELIB->get_desktop ? (AieDesktopState*)AIELIB->get_desktop() : 0;
    int mx = 0, my = 0;
    uint8_t mbtns = 0;

    while (AIELIB->is_window_open(win)) {
        int mb = AIELIB->get_clicked_menubar_item ? AIELIB->get_clicked_menubar_item(win) : -1;
        if (mb == mb_file) {
            AIELIB->menu_begin(win, 144, 123);
            AIELIB->menu_add_item(MI_NEW,  "New");
            AIELIB->menu_add_item(MI_OPEN, "Open...");
            AIELIB->menu_add_item(MI_SAVE, "Save...");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MI_EXIT, "Exit");
            AIELIB->menu_show();
        } else if (mb == mb_color) {
            AIELIB->menu_begin(win, 187, 123);
            AIELIB->menu_add_item(MI_CHOOSE_COL, "Choose Color...");
            AIELIB->menu_show();
        } else if (mb == mb_help) {
            AIELIB->menu_begin(win, 244, 123);
            AIELIB->menu_add_item(MI_ABOUT, "About Paint");
            AIELIB->menu_show();
        }

        int mi = AIELIB->get_clicked_menu_item ? AIELIB->get_clicked_menu_item(win) : -1;
        if (mi == MI_NEW && PNTENG->magic == PNTENG_MAGIC) {
            PNTENG->clear(&g_eng, 0x0F);
        } else if (mi == MI_OPEN && PNTENG->magic == PNTENG_MAGIC) {
            if (AIECON->magic == AIECON_MAGIC && AIECON->open_file) {
                char path[64];
                if (AIECON->open_file("Open Picture", "C:\\", ".AKP", OPENFILER_MODE_OPEN, path, sizeof(path))) {
                    PNTENG->load_file(&g_eng, path);
                }
            }
        } else if (mi == MI_SAVE && PNTENG->magic == PNTENG_MAGIC) {
            if (AIECON->magic == AIECON_MAGIC && AIECON->open_file) {
                char path[64];
                if (AIECON->open_file("Save Picture", "C:\\", ".AKP", OPENFILER_MODE_SAVE, path, sizeof(path))) {
                    PNTENG->save_file(&g_eng, path);
                }
            }
        } else if (mi == MI_EXIT) {
            AIELIB->close_window(win);
            break;
        } else if (mi == MI_CHOOSE_COL) {
            if (AIECON->magic == AIECON_MAGIC && AIECON->choose_color) {
                uint8_t col = g_eng.color;
                if (AIECON->choose_color("Paint Color", g_eng.color, &col)) {
                    g_eng.color = col & 0x0F;
                    AIELIB->set_control_text(win, lbl_col, g_col_names[g_eng.color]);
                }
            }
        } else if (mi == MI_ABOUT) {
            if (AIECON->magic == AIECON_MAGIC && AIECON->show_help) {
                AIECON->show_help("About Paint", "AkrylOS Paint\nDraw with Left Mouse Button.");
            }
        }

        int clk = AIELIB->get_clicked_control(win);
        if (clk == btn_pencil) {
            g_eng.tool = PNT_TOOL_PENCIL;
            AIELIB->set_control_text(win, lbl_tool, "Tool: Pencil");
        } else if (clk == btn_brush) {
            g_eng.tool = PNT_TOOL_BRUSH;
            AIELIB->set_control_text(win, lbl_tool, "Tool: Brush");
        } else if (clk == btn_eraser) {
            g_eng.tool = PNT_TOOL_ERASER;
            AIELIB->set_control_text(win, lbl_tool, "Tool: Eraser");
        } else if (clk == btn_fill) {
            g_eng.tool = PNT_TOOL_FILL;
            AIELIB->set_control_text(win, lbl_tool, "Tool: Fill");
        } else if (clk == btn_clear && PNTENG->magic == PNTENG_MAGIC) {
            PNTENG->clear(&g_eng, 0x0F);
        } else if (clk == btn_pal) {
            if (AIECON->magic == AIECON_MAGIC && AIECON->choose_color) {
                uint8_t col = g_eng.color;
                if (AIECON->choose_color("Paint Color", g_eng.color, &col)) {
                    g_eng.color = col & 0x0F;
                    AIELIB->set_control_text(win, lbl_col, g_col_names[g_eng.color]);
                }
            } else {
                g_eng.color = (uint8_t)((g_eng.color + 1) & 0x0F);
                AIELIB->set_control_text(win, lbl_col, g_col_names[g_eng.color]);
            }
        }

        if (SYS_TABLE && SYS_TABLE->mouse_poll) {
            SYS_TABLE->mouse_poll(&mx, &my, &mbtns);
        }
        if (desk && desk->active_win_id == win && !desk->menu.active && PNTENG->magic == PNTENG_MAGIC) {
            AieWindow* wptr = &desk->windows[win];
            int cx = mx - (wptr->x + 4 + 88);
            int cy = my - (wptr->y + 25 + 18 + 8);
            if (mbtns & 1) {
                if (!g_eng.drawing) {
                    PNTENG->begin_stroke(&g_eng, cx, cy);
                } else {
                    PNTENG->move_stroke(&g_eng, cx, cy);
                }
            } else if (g_eng.drawing) {
                PNTENG->end_stroke(&g_eng);
            }
        }

        char ch = AIELIB->get_char ? AIELIB->get_char(win) : 0;
        if (ch == 27) {
            AIELIB->close_window(win);
            break;
        }

        __asm__ __volatile__("hlt");
    }

    return 0;
}

int prog_main(void) {
    return paint_run();
}
