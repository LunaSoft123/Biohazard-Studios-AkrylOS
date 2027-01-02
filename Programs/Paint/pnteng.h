#ifndef PNTENG_H
#define PNTENG_H

#include <stdint.h>

#define PNTENG_MAGIC      0x504E5445 // 'PNTE'
#define PNTENG_TABLE_ADDR 0x00000C00

#define PNT_CANVAS_W 240
#define PNT_CANVAS_H 128
#define PNT_FILL_MAX 2048

typedef enum {
    PNT_TOOL_PENCIL = 0,
    PNT_TOOL_BRUSH,
    PNT_TOOL_ERASER,
    PNT_TOOL_FILL
} PntTool;

typedef struct {
    int     win_id;
    int     canvas_id;
    uint8_t color;
    PntTool tool;
    int     last_x;
    int     last_y;
    int     drawing;
    uint8_t pixels[PNT_CANVAS_W * PNT_CANVAS_H];
    int16_t fill_x[PNT_FILL_MAX];
    int16_t fill_y[PNT_FILL_MAX];
} PntEngine;

typedef struct {
    uint32_t magic;
    void (*init)(PntEngine* eng, int win_id, int canvas_id);
    void (*clear)(PntEngine* eng, uint8_t bg_col);
    void (*redraw_all)(PntEngine* eng);
    void (*begin_stroke)(PntEngine* eng, int x, int y);
    void (*move_stroke)(PntEngine* eng, int x, int y);
    void (*end_stroke)(PntEngine* eng);
    int  (*save_file)(PntEngine* eng, const char* path);
    int  (*load_file)(PntEngine* eng, const char* path);
} PntEngTable;

#define PNTENG ((PntEngTable*)PNTENG_TABLE_ADDR)

#endif
