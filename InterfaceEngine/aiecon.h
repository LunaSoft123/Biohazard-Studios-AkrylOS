#ifndef AIECON_H
#define AIECON_H

#include <stdint.h>
#include "openfiler.h"
#include "dialog.h"
#include "colorchoose.h"
#include "hlprdme.h"
#include "version.h"

#define AIECON_MAGIC      0x41494543 // 'AIEC'
#define AIECON_TABLE_ADDR 0x00000B00

typedef struct {
    uint32_t magic;
    int  (*open_file)(const char* title, const char* initial_dir,
                      const char* ext_filter, int mode,
                      char* out_path, int out_cap);
    int  (*msg_box)(const char* title, const char* text, int buttons);
    int  (*choose_color)(const char* title, uint8_t initial_color, uint8_t* out_color);
    void (*show_help)(const char* title, const char* text);
    void (*show_about)(const char* app_name);
} AieConTable;

#define AIECON ((AieConTable*)AIECON_TABLE_ADDR)

#endif
