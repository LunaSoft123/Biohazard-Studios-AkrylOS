#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "aievnt.h"

static int cur_x = 320;
static int cur_y = 240;
static uint8_t prev_buttons = 0;

void aievnt_init(void) {
    cur_x = 320;
    cur_y = 240;
    prev_buttons = 0;
}

void aievnt_get_mouse(int* x, int* y, uint8_t* buttons) {
    if (x) *x = cur_x;
    if (y) *y = cur_y;
    if (buttons) *buttons = prev_buttons;
}

int aievnt_poll(AieEvent* out_evt) {
    if (!out_evt) return 0;

    out_evt->type           = AIE_EVT_NONE;
    out_evt->mouse_x        = cur_x;
    out_evt->mouse_y        = cur_y;
    out_evt->mouse_buttons  = prev_buttons;
    out_evt->changed_button = 0;
    out_evt->key_scancode   = 0;
    out_evt->key_char       = 0;

    if (!SYS_TABLE) {
        return 0;
    }

    if (SYS_TABLE->mouse_poll) {
        int nx = cur_x;
        int ny = cur_y;
        uint8_t nb = prev_buttons;

        if (SYS_TABLE->mouse_poll(&nx, &ny, &nb)) {
            out_evt->mouse_x       = nx;
            out_evt->mouse_y       = ny;
            out_evt->mouse_buttons = nb;

            uint8_t diff = nb ^ prev_buttons;
            if (diff) {
                out_evt->changed_button = diff;
                out_evt->type = (nb & diff) ? AIE_EVT_MOUSE_DOWN : AIE_EVT_MOUSE_UP;
                cur_x = nx;
                cur_y = ny;
                prev_buttons = nb;
                return 1;
            }

            if (nx != cur_x || ny != cur_y) {
                out_evt->type = AIE_EVT_MOUSE_MOVE;
                cur_x = nx;
                cur_y = ny;
                return 1;
            }
        }
    }

    if (SYS_TABLE->kbd_poll) {
        char ch = SYS_TABLE->kbd_poll();
        if (ch != 0) {
            out_evt->type = AIE_EVT_KEY_DOWN;
            out_evt->key_char = ch;
            return 1;
        }
    }

    return 0;
}
