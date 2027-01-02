#include <stdint.h>
#include "systable.h"

static void put_str(const char* s, uint8_t col) {
    if (SYS_TABLE && SYS_TABLE->bootdisp_print) {
        SYS_TABLE->bootdisp_print(s, col);
    }
}

static void put_ch(char c, uint8_t col) {
    char buf[2] = { c, '\0' };
    put_str(buf, col);
}

static int str_eq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) {
        char ca = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] + 32) : a[i];
        char cb = (b[i] >= 'A' && b[i] <= 'Z') ? (char)(b[i] + 32) : b[i];
        if (ca != cb) return 0;
        i++;
    }
    return a[i] == '\0' && b[i] == '\0';
}

int prog_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC || !SYS_TABLE->kbd_getchar) {
        return 1;
    }

    SYS_TABLE->bootdisp_disabled = 0;
    if (SYS_TABLE->disp_set_text) SYS_TABLE->disp_set_text();
    if (SYS_TABLE->bootdisp_text_init) SYS_TABLE->bootdisp_text_init();
    if (SYS_TABLE->bootdisp_clear) SYS_TABLE->bootdisp_clear(0x00);

    put_str("AkrylOS Native Shell\nType 'win' to start GUI, 'help' for commands.\n\n", 0x07);

    char cmd[64];
    int pos = 0;
    put_str("C:\\> ", 0x0F);

    while (1) {
        char ch = SYS_TABLE->kbd_getchar();
        if (ch == 0) {
            __asm__ __volatile__("hlt");
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            cmd[pos] = '\0';
            put_ch('\n', 0x07);

            if (pos > 0) {
                if (str_eq(cmd, "win") || str_eq(cmd, "gui") || str_eq(cmd, "startgui")) {
                    return 0;
                } else if (str_eq(cmd, "help")) {
                    put_str("Commands: win, ver, cls, reboot\n", 0x07);
                } else if (str_eq(cmd, "ver")) {
                    put_str("AkrylOS 0.6e Native Mode\n", 0x0B);
                } else if (str_eq(cmd, "cls")) {
                    if (SYS_TABLE->bootdisp_clear) SYS_TABLE->bootdisp_clear(0x00);
                } else if (str_eq(cmd, "reboot")) {
                    if (SYS_TABLE->hal_reboot) SYS_TABLE->hal_reboot();
                } else {
                    put_str("Unknown command. Type 'win' to start GUI.\n", 0x0C);
                }
            }

            pos = 0;
            put_str("C:\\> ", 0x0F);
        } else if ((ch == '\b' || ch == 127) && pos > 0) {
            pos--;
            put_str("\b \b", 0x07);
        } else if ((uint8_t)ch >= 32 && (uint8_t)ch <= 126 && pos < 62) {
            cmd[pos++] = ch;
            put_ch(ch, 0x0F);
        }
    }
}
