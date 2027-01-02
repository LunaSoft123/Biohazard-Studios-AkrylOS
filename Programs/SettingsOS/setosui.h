#ifndef SETOSUI_H
#define SETOSUI_H

#include <stdint.h>

#define SETOSUI_MAGIC      0x53455455 // 'SETU'
#define SETOSUI_TABLE_ADDR 0x00000F00

#define SETOS_WIN_W 376
#define SETOS_WIN_H 410

typedef enum {
    SETOS_EVT_NONE = 0,
    SETOS_EVT_TAB,
    SETOS_EVT_OK,
    SETOS_EVT_CANCEL,
    SETOS_EVT_APPLY,
    SETOS_EVT_CLOSE
} SetOsEvent;

typedef struct {
    int win;
    int tabs_id;
    int btn_ok;
    int btn_cancel;
    int btn_apply;
    int active_tab;
    int apply_enabled;
    int clicked_ctrl;
} SetOsSheet;

typedef struct {
    uint32_t magic;
    int  (*create)(SetOsSheet* s, const char* title, const char** tabs, int tab_count);
    void (*enable_apply)(SetOsSheet* s, int enabled);
    int  (*poll)(SetOsSheet* s);
    void (*close)(SetOsSheet* s);
} SetOsUiTable;

#define SETOSUI ((SetOsUiTable*)SETOSUI_TABLE_ADDR)

#endif
