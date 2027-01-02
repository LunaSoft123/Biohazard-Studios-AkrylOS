#ifndef AIEINP_H
#define AIEINP_H

#include "aieapi.h"

typedef struct {
    int mx, my;
    int prev_mx, prev_my;
    int drag_win_id;
    int drag_off_x, drag_off_y;
    int pressed_win_id;
    int pressed_ctrl_id;
    int pressed_cap_btn;
} AieInputState;

typedef struct {
    int cursor_moved;
    int did_drag;
    int drag_old_x;
    int drag_old_y;
} AieFrameFlags;

void aieinp_init(AieInputState* st);
void aieinp_process(AieDesktopState* desk, AieInputState* st, AieFrameFlags* flags);

#endif
