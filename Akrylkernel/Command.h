#ifndef COMMAND_H
#define COMMAND_H

#include <stdint.h>

#define MAX_LINE  128
#define MAX_ARGS  16
#define MAX_PATH  128

#define TERM_MAX_COLS 80
#define TERM_MAX_ROWS 30
#define TERM_COLS     40
#define TERM_ROWS     12
#define CHAR_W        8
#define CHAR_H        16
#define CANV_W        (TERM_COLS * CHAR_W)
#define CANV_H        (TERM_ROWS * CHAR_H)

void cmd_init_terminal(int win_id, int canv_id);
void cmd_term_clear(void);
void cmd_term_putchar(char c);
void cmd_term_print(const char* str);
void cmd_term_flush(void);
void cmd_get_prompt(char* out);
void cmd_execute_line(char* line, int* should_exit);

#endif
