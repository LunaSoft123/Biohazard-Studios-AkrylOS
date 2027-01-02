#ifndef ADPLENG_H
#define ADPLENG_H

#include <stdint.h>

#define ADPL_BUF_SIZE (32 * 1024 * 1024)
#define ADPL_WAV_ADDR 0x02000000U

typedef struct {
    int            playing;
    int            loop;
    uint32_t       rate;
    uint16_t       bits;
    uint16_t       channels;
    uint32_t       byte_rate;
    const uint8_t* data;
    uint32_t       size;
    uint32_t       pos;
} AdplEngine;

void     adpl_init(AdplEngine* e);
int      adpl_load(AdplEngine* e, const char* path);
void     adpl_stop(AdplEngine* e);
void     adpl_step(AdplEngine* e);
uint32_t adpl_cur_sec(const AdplEngine* e);
uint32_t adpl_tot_sec(const AdplEngine* e);
void adpl_pause(AdplEngine* e);


#endif
