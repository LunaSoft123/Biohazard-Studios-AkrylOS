#include <stdint.h>
#include "adpleng.h"
#include "../../Akrylkernel/systable.h"
#include "../../InterfaceEngine/aieapi.h"
#include "../../InterfaceEngine/aiecon.h"

static AdplEngine eng;
static char files[16][24];
static char paths[16][48];
static int file_cnt = 0;

static void fmt_time(char* dst, uint32_t cur_s, uint32_t tot_s) {
    uint32_t cm = cur_s / 60, cs = cur_s % 60;
    uint32_t tm = tot_s / 60, ts = tot_s % 60;
    dst[0]  = (char)('0' + (cm / 10) % 10);
    dst[1]  = (char)('0' + (cm % 10));
    dst[2]  = ':';
    dst[3]  = (char)('0' + (cs / 10));
    dst[4]  = (char)('0' + (cs % 10));
    dst[5]  = ' ';
    dst[6]  = '/';
    dst[7]  = ' ';
    dst[8]  = (char)('0' + (tm / 10) % 10);
    dst[9]  = (char)('0' + (tm % 10));
    dst[10] = ':';
    dst[11] = (char)('0' + (ts / 10));
    dst[12] = (char)('0' + (ts % 10));
    dst[13] = '\0';
}

static void scan_wav(const char* dir) {
    if (!SYS_TABLE || !SYS_TABLE->fs_list_entry) return;
    char name[16];
    uint8_t attr;
    uint32_t sz;
    for (uint32_t i = 0; file_cnt < 16; i++) {
        if (!SYS_TABLE->fs_list_entry(dir, i, name, &attr, &sz)) break;
        if (attr & 0x10) continue;
        int n = 0;
        while (name[n]) n++;
        if (n >= 4 && name[n - 4] == '.' &&
            (name[n - 3] == 'W' || name[n - 3] == 'w') &&
            (name[n - 2] == 'A' || name[n - 2] == 'a') &&
            (name[n - 1] == 'V' || name[n - 1] == 'v')) {
            int p = 0;
            for (int k = 0; name[k] && k < 23; k++) files[file_cnt][k] = name[k];
            files[file_cnt][n < 23 ? n : 23] = '\0';

            for (int k = 0; dir[k] && p < 44; k++) paths[file_cnt][p++] = dir[k];
            if (p > 0 && paths[file_cnt][p - 1] != '\\') paths[file_cnt][p++] = '\\';
            for (int k = 0; name[k] && p < 47; k++) paths[file_cnt][p++] = name[k];
            paths[file_cnt][p] = '\0';
            file_cnt++;
        }
    }
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    adpl_init(&eng);

    int win = AIELIB->create_window("Audio Player", 165, 140, 310, 143);
    if (win < 0) return 1;
    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MINIMIZE);
    }

        enum {
        MB_FILE = 1,
        MB_HELP,
        MI_OPEN = 10,
        MI_RESCAN,
        MI_EXIT,
        MI_ABOUT
    };

    int mb_file = AIELIB->add_menubar_item(win, "File");
    int mb_help = AIELIB->add_menubar_item(win, "Help");

    int lbl      = AIELIB->add_label(win, 10, 8, file_cnt ? files[0] : "No WAV files");
    int lbl_time = AIELIB->add_label(win, 192, 8, "00:00 / 00:00");
    int sld      = AIELIB->add_slider(win, 10, 30, 282, 18, 100, 0);

    int btn_prev  = AIELIB->add_button(win, 10,  58, 28, 24, "<");
    int btn_play  = AIELIB->add_button(win, 42,  58, 52, 24, "Play");
    int btn_pause = AIELIB->add_button(win, 98,  58, 54, 24, "Pause");
    int btn_stop  = AIELIB->add_button(win, 156, 58, 50, 24, "Stop");
    int btn_next  = AIELIB->add_button(win, 210, 58, 28, 24, ">");
    int chk_loop  = AIELIB->add_checkbox(win, 244, 62, "Loop", 0);

    AIELIB->show_window(win);

    int sel = 0;
    int last_p = -1;
    uint32_t last_sec = 0xFFFFFFFFU;
    char tbuf[16];

    while (AIELIB->is_window_open(win)) {
        int mb = AIELIB->get_clicked_menubar_item ? AIELIB->get_clicked_menubar_item(win) : -1;
        if (mb == mb_file) {
            AIELIB->menu_begin(win, 169, 183);
            AIELIB->menu_add_item(MI_OPEN,   "Open WAV...");
            AIELIB->menu_add_item(MI_RESCAN, "Rescan");
            AIELIB->menu_add_item(0, "-");
            AIELIB->menu_add_item(MI_EXIT,   "Exit");
            AIELIB->menu_show();
        } else if (mb == mb_help) {
            AIELIB->menu_begin(win, 212, 183);
            AIELIB->menu_add_item(MI_ABOUT, "About");
            AIELIB->menu_show();
        }

        int mi = AIELIB->get_clicked_menu_item ? AIELIB->get_clicked_menu_item(win) : -1;
        if (mi == MI_OPEN) {
            char chosen[48];
            for (int i = 0; i < 48; i++) chosen[i] = '\0';

            if (AIECON && AIECON->magic == AIECON_MAGIC && AIECON->open_file &&
                AIECON->open_file("Open WAV", "C:\\", ".WAV", OPENFILER_MODE_OPEN, chosen, sizeof(chosen)) &&
                chosen[0] != '\0') {

                // Extract the file name from the full path
                int slash = -1;
                for (int i = 0; chosen[i]; i++) {
                    if (chosen[i] == '\\' || chosen[i] == '/') slash = i;
                }
                const char* fname = (slash >= 0) ? &chosen[slash + 1] : chosen;

                // Check if this file is already in the list, otherwise add it
                int found = -1;
                for (int i = 0; i < file_cnt; i++) {
                    int eq = 1;
                    for (int k = 0; chosen[k] || paths[i][k]; k++) {
                        if (chosen[k] != paths[i][k]) { eq = 0; break; }
                    }
                    if (eq) { found = i; break; }
                }

                if (found < 0) {
                    int slot = (file_cnt < 16) ? file_cnt++ : 15;
                    int p = 0;
                    for (int k = 0; fname[k] && p < 23; k++) files[slot][p++] = fname[k];
                    files[slot][p] = '\0';

                    p = 0;
                    for (int k = 0; chosen[k] && p < 47; k++) paths[slot][p++] = chosen[k];
                    paths[slot][p] = '\0';
                    found = slot;
                }

                sel = found;
                adpl_stop(&eng);
                if (adpl_load(&eng, paths[sel])) {
                    eng.loop = AIELIB->get_control_checked(win, chk_loop);
                    eng.playing = 1;
                    last_sec = 0xFFFFFFFFU;
                    AIELIB->set_control_text(win, lbl, files[sel]);
                } else {
                    AIELIB->set_control_text(win, lbl, "Load error");
                }
            }
        } else if (mi == MI_RESCAN) {
            adpl_stop(&eng);
            file_cnt = 0;
            sel = 0;
            AIELIB->set_control_text(win, lbl, file_cnt ? files[0] : "No WAV files");
        } else if (mi == MI_EXIT) {
            adpl_stop(&eng);
            AIELIB->close_window(win);
        } else if (mi == MI_ABOUT) {
            AIELIB->set_control_text(win, lbl, "AkrylOS WAV 1.0");
        }

        int clk = AIELIB->get_clicked_control(win);

        if (clk == btn_prev && file_cnt > 0) {
            sel = (sel > 0) ? (sel - 1) : (file_cnt - 1);
            AIELIB->set_control_text(win, lbl, files[sel]);
            if (eng.playing && adpl_load(&eng, paths[sel])) {
                eng.loop = AIELIB->get_control_checked(win, chk_loop);
                eng.playing = 1;
                last_sec = 0xFFFFFFFFU;
            }
        } else if (clk == btn_next && file_cnt > 0) {
            sel = (sel + 1 < file_cnt) ? (sel + 1) : 0;
            AIELIB->set_control_text(win, lbl, files[sel]);
            if (eng.playing && adpl_load(&eng, paths[sel])) {
                eng.loop = AIELIB->get_control_checked(win, chk_loop);
                eng.playing = 1;
                last_sec = 0xFFFFFFFFU;
            }
        } else if (clk == chk_loop) {
            eng.loop = AIELIB->get_control_checked(win, chk_loop);
        } else if (clk == sld && eng.size > 0) {
            int v = AIELIB->get_slider_value(win, sld);
            eng.pos = (eng.size / 100U) * (uint32_t)v;
            last_p = v;
        } else if (clk == btn_play && file_cnt > 0) {
            if (eng.data && !eng.playing && eng.pos > 0 && eng.pos < eng.size) {
                eng.playing = 1;
            } else if (adpl_load(&eng, paths[sel])) {
                eng.loop = AIELIB->get_control_checked(win, chk_loop);
                eng.playing = 1;
                AIELIB->set_control_text(win, lbl, files[sel]);
                last_sec = 0xFFFFFFFFU;
            } else {
                AIELIB->set_control_text(win, lbl, "Load error");
            }
        } else if (clk == btn_pause) {
            adpl_pause(&eng);
        } else if (clk == btn_stop) {
            adpl_stop(&eng);
            AIELIB->set_slider_value(win, sld, 0);
            fmt_time(tbuf, 0, adpl_tot_sec(&eng));
            AIELIB->set_control_text(win, lbl_time, tbuf);
            last_p = 0;
        }

        if (eng.playing) {
            adpl_step(&eng);
            int p = (eng.size > 0) ? (int)((eng.pos / (eng.size / 100U + 1U))) : 0;
            if (p > 100) p = 100;
            if (p != last_p) {
                AIELIB->set_slider_value(win, sld, p);
                last_p = p;
            }
            uint32_t cs = adpl_cur_sec(&eng);
            if (cs != last_sec) {
                fmt_time(tbuf, cs, adpl_tot_sec(&eng));
                AIELIB->set_control_text(win, lbl_time, tbuf);
                last_sec = cs;
            }
        } else {
            __asm__ __volatile__("hlt");
        }
    }

    adpl_stop(&eng);
    return 0;
}
