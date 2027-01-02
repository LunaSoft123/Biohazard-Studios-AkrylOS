#ifndef BOOTDISP_H
#define BOOTDISP_H

#include <stdint.h>

void bootdisp_init(uint8_t bg_color);
void bootdisp_clear(uint8_t bg_color);
void bootdisp_print(const char* str, uint8_t color);
void bootdisp_set_cursor(int col, int row);
void bootdisp_text_init(void);
void bootdisp_loadscr_init(void);
void bootdisp_bugcheck_init(void);

#endif
