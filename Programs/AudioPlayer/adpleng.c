#include "adpleng.h"
#include "../../Akrylkernel/systable.h"
#include "../../Akrylkernel/hal/io.h"

static uint8_t* const wav_buf = (uint8_t*)ADPL_WAV_ADDR;

static void spk_off(void) {
    outb(0x61, inb(0x61) & 0xFC);
}

static void delay_ticks(uint32_t loops) {
    for (volatile uint32_t i = 0; i < loops; i++) {
        __asm__ __volatile__("pause");
    }
}

void adpl_init(AdplEngine* e) {
    e->playing   = 0;
    e->loop      = 0;
    e->rate      = 8000;
    e->bits      = 8;
    e->channels  = 1;
    e->byte_rate = 8000;
    e->data      = 0;
    e->size      = 0;
    e->pos       = 0;
    spk_off();
}

int adpl_load(AdplEngine* e, const char* path) {
    adpl_stop(e);
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file) return 0;

    uint32_t fsize = 0;
    if (!SYS_TABLE->fs_read_file(path, wav_buf, ADPL_BUF_SIZE, &fsize) || fsize <= 44) {
        return 0;
    }

    e->channels  = (uint16_t)(wav_buf[22] | (wav_buf[23] << 8));
    e->rate      = (uint32_t)(wav_buf[24] | (wav_buf[25] << 8) | (wav_buf[26] << 16) | (wav_buf[27] << 24));
    e->byte_rate = (uint32_t)(wav_buf[28] | (wav_buf[29] << 8) | (wav_buf[30] << 16) | (wav_buf[31] << 24));
    e->bits      = (uint16_t)(wav_buf[34] | (wav_buf[35] << 8));

    if (e->rate == 0) e->rate = 8000;
    if (e->bits != 8 && e->bits != 16) e->bits = 8;
    if (e->channels != 1 && e->channels != 2) e->channels = 1;
    if (e->byte_rate == 0) e->byte_rate = e->rate * (e->bits / 8) * e->channels;

    uint32_t off = 12;
    uint32_t data_pos = 44;
    uint32_t data_sz  = fsize - 44;
    while (off + 8 <= fsize) {
        uint32_t csz = (uint32_t)(wav_buf[off + 4] | (wav_buf[off + 5] << 8) |
                                  (wav_buf[off + 6] << 16) | (wav_buf[off + 7] << 24));
        if (wav_buf[off] == 'd' && wav_buf[off + 1] == 'a' &&
            wav_buf[off + 2] == 't' && wav_buf[off + 3] == 'a') {
            data_pos = off + 8;
            data_sz  = (data_pos + csz <= fsize) ? csz : (fsize - data_pos);
            break;
        }
        off += 8 + csz + (csz & 1U);
    }

    e->data = wav_buf + data_pos;
    e->size = data_sz;
    e->pos  = 0;
    return 1;
}

void adpl_pause(AdplEngine* e) {
    e->playing = 0;
    spk_off();
}

void adpl_stop(AdplEngine* e) {
    e->playing = 0;
    e->pos     = 0;
    spk_off();
}

uint32_t adpl_cur_sec(const AdplEngine* e) {
    return (e->byte_rate > 0) ? (e->pos / e->byte_rate) : 0;
}

uint32_t adpl_tot_sec(const AdplEngine* e) {
    return (e->byte_rate > 0) ? (e->size / e->byte_rate) : 0;
}

void adpl_step(AdplEngine* e) {
    if (!e->playing || !e->data || e->size == 0 || e->pos >= e->size) {
        if (e->loop && e->data && e->size > 0) {
            e->pos = 0;
        } else {
            adpl_stop(e);
            return;
        }
    }

    uint32_t step = (e->bits / 8) * e->channels;
    if (step == 0) step = 1;

    uint32_t count = e->rate / 25U;
    if (count < 128) count = 128;

    uint32_t crossings = 0;
    uint32_t peak = 0;
    int prev = 0;
    uint32_t n = 0;

    for (; n < count && e->pos + step <= e->size; n++, e->pos += step) {
        int s = (e->bits == 8) ? ((int)e->data[e->pos] - 128)
                               : ((int)((int8_t)e->data[e->pos + 1]));
        uint32_t a = (uint32_t)(s < 0 ? -s : s);
        if (a > peak) peak = a;
        if (n > 0 && ((prev < 0 && s >= 0) || (prev >= 0 && s < 0))) {
            crossings++;
        }
        prev = s;
    }

    if (n > 0 && peak > 1 && crossings >= 1) {
        uint32_t freq = (crossings * e->rate) / (2U * n);
        if (freq < 80) freq = 80;
        if (freq > 3500) freq = 3500;

        if (SYS_TABLE && SYS_TABLE->speaker_play) {
            SYS_TABLE->speaker_play(freq);
        } else {
            uint32_t div = 1193182U / freq;
            outb(0x43, 0xB6);
            outb(0x42, (uint8_t)(div & 0xFF));
            outb(0x42, (uint8_t)((div >> 8) & 0xFF));
            uint8_t p = inb(0x61);
            if ((p & 3) != 3) outb(0x61, p | 3);
        }
    } else {
        if (SYS_TABLE && SYS_TABLE->speaker_stop) {
            SYS_TABLE->speaker_stop();
        } else {
            spk_off();
        }
    }

    __asm__ __volatile__("hlt");

    if (e->pos >= e->size) {
        if (e->loop) {
            e->pos = 0;
        } else {
            adpl_stop(e);
        }
    }
}
