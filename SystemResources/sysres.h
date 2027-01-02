#ifndef SYSRES_H
#define SYSRES_H

#include <stdint.h>

#define SYSRES_MAGIC 0x53525953 // 'SYSR'
#define SYSRES_ADDR  0x10F00

enum {
    SYS_ICON_NONE = 0,
    SYS_ICON_AKR,
    SYS_ICON_DSK,
    SYS_ICON_FILE,
    SYS_ICON_HDD,
    SYS_ICON_LBA,
    SYS_ICON_LGO,
    SYS_ICON_PRG,
    SYS_ICON_TEXT,
    SYS_ICON_UNI,
    SYS_DLG_STP,
    SYS_DLG_WHT,
    SYS_DLG_WRN,
    SYS_CUR_ARROW,
    SYS_CUR_CLICK,
    SYS_CUR_WAIT,
    SYS_RES_COUNT
};

typedef struct {
    int loaded;
    int width;
    int height;
    uint8_t pixels[32 * 32]; // Up to 32x32 pixels (VGA indices 0..15, 0xFF = transparent)
} SysSprite;

typedef struct {
    uint32_t         magic;
    const SysSprite* (*get_sprite)(int res_id);
    void             (*draw_sprite)(int res_id, int x, int y, int clip_x1, int clip_y1, int clip_x2, int clip_y2);
} SysResTable;

#define SYSRES ((SysResTable*)SYSRES_ADDR)

#endif
