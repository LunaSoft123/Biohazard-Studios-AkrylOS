#ifndef AIERND_H
#define AIERND_H

#include <stdint.h>
#include "aielib.h"

#define BGI_MAX_CHARS 256

typedef struct {
    int            loaded;
    uint8_t        first_char;
    uint16_t       char_count;
    int8_t         org_to_cap;
    int8_t         org_to_dec;
    uint16_t       offsets[BGI_MAX_CHARS];
    uint8_t        widths[BGI_MAX_CHARS];
    const uint8_t* strokes;
    uint32_t       strokes_size;
} BgiChrFont;

int rnd_load_chr_font(const uint8_t* data, uint32_t size);

typedef struct {
    int  (*init)(void);
    void (*set_clip)(int x, int y, int w, int h);
    void (*clear_desktop)(uint8_t color);
    void (*fill_rect)(int x, int y, int w, int h, uint8_t color);
    void (*draw_text)(int x, int y, const char* s, uint8_t color);
    void (*draw_text_centered)(int y, const char* s, uint8_t color);
    void (*draw_window)(const AieWindow* win, int is_active);
    void (*draw_cursor)(int x, int y);
    void (*draw_popup_menu)(const AiePopupMenu* menu);
} AieRndTable;


void aiernd_bind(AieRndTable* tbl);

#endif
