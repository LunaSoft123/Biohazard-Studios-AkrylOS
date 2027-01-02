#ifndef AIELIB_H
#define AIELIB_H

#include <stdint.h>
#include "aieapi.h"

void aielib_draw_progressbar(int win_id, int canvas_id, int x, int y, int w, int h, int percent);
void aielib_draw_listview(int win_id, int canvas_id, int x, int y, int w, int h,
                          const char** items, int count, int selected_idx, int scroll_offset);

#endif
