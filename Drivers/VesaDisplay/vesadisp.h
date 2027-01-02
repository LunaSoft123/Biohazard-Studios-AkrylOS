#ifndef DRV_VESADISP_H
#define DRV_VESADISP_H

#include <stdint.h>

#define VESA_DEF_WIDTH  1024
#define VESA_DEF_HEIGHT 768
#define VESA_BPP        32

#define VESA_COL_BLACK      0
#define VESA_COL_BLUE       1
#define VESA_COL_GREEN      2
#define VESA_COL_CYAN       3
#define VESA_COL_RED        4
#define VESA_COL_MAGENTA    5
#define VESA_COL_BROWN      6
#define VESA_COL_LIGHT_GRAY 7
#define VESA_COL_DARK_GRAY  8
#define VESA_COL_LIGHT_BLUE 9
#define VESA_COL_LIGHT_GRN  10
#define VESA_COL_LIGHT_CYAN 11
#define VESA_COL_LIGHT_RED  12
#define VESA_COL_LIGHT_MAG  13
#define VESA_COL_YELLOW     14
#define VESA_COL_WHITE      15

int  vesa_set_graphics_mode(void);
void vesa_set_text_mode(void);
int  vesa_set_resolution(uint32_t width, uint32_t height);
void vesa_clear(uint8_t color);
void vesa_put_pixel(int x, int y, uint8_t color);
void vesa_fill_rect(int x, int y, int w, int h, uint8_t color);
void vesa_draw_rect(int x, int y, int w, int h, uint8_t color);
void vesa_draw_glyph8(int x, int y, const uint8_t* glyph16, uint8_t color,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2);
void vesa_draw_bitmap16(int x, int y, const uint16_t* black_mask, const uint16_t* white_mask,
                        int clip_x1, int clip_y1, int clip_x2, int clip_y2);
void vesa_blit_canvas(int dst_x, int dst_y, int w, int h, const uint8_t* src,
                      int clip_x1, int clip_y1, int clip_x2, int clip_y2);
int  driver_main(void);

#endif
