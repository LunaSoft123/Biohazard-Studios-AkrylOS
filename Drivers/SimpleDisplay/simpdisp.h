#ifndef DRV_SIMPDISP_H
#define DRV_SIMPDISP_H

#include <stdint.h>

#define DISP_WIDTH  640
#define DISP_HEIGHT 480

#define COL_BLACK       0
#define COL_BLUE        1
#define COL_GREEN       2
#define COL_CYAN        3
#define COL_RED         4
#define COL_MAGENTA     5
#define COL_BROWN       6
#define COL_LIGHT_GRAY  7
#define COL_DARK_GRAY   8
#define COL_LIGHT_BLUE  9
#define COL_LIGHT_GREEN 10
#define COL_LIGHT_CYAN  11
#define COL_LIGHT_RED   12
#define COL_LIGHT_MAG   13
#define COL_YELLOW      14
#define COL_WHITE       15

int  disp_set_graphics_mode(void);
void disp_set_text_mode(void);
void disp_clear(uint8_t color);
void disp_put_pixel(int x, int y, uint8_t color);
void disp_fill_rect(int x, int y, int w, int h, uint8_t color);
void disp_draw_rect(int x, int y, int w, int h, uint8_t color);
void disp_draw_glyph8(int x, int y, const uint8_t* glyph16, uint8_t color,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2);
void disp_draw_bitmap16(int x, int y, const uint16_t* black_mask, const uint16_t* white_mask,
                        int clip_x1, int clip_y1, int clip_x2, int clip_y2);
void disp_flush(void);
int  driver_main(void);

#endif
