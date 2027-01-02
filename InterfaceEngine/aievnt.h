#ifndef AIEVNT_H
#define AIEVNT_H

#include <stdint.h>

typedef enum {
    AIE_EVT_NONE = 0,
    AIE_EVT_MOUSE_MOVE,
    AIE_EVT_MOUSE_DOWN,
    AIE_EVT_MOUSE_UP,
    AIE_EVT_KEY_DOWN,
    AIE_EVT_KEY_UP
} AieEventType;


typedef struct {
    AieEventType type;
    int mouse_x;
    int mouse_y;
    uint8_t mouse_buttons;
    uint8_t changed_button;
    uint8_t key_scancode;
    char    key_char;
} AieEvent;

void aievnt_init(void);
int  aievnt_poll(AieEvent* out_evt);
void aievnt_get_mouse(int* x, int* y, uint8_t* buttons);

#endif
