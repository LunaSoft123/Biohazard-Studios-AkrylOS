#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#define PIT_CH0_DATA 0x40
#define PIT_CH2_DATA 0x42
#define PIT_CMD_PORT 0x43
#define KBD_PORT_B   0x61
#define PIT_BASE_HZ  1193182

static int speaker_enabled = 0;

void speaker_set_enabled(int enabled) {
    speaker_enabled = enabled ? 1 : 0;
    if (!speaker_enabled) {
        outb(KBD_PORT_B, inb(KBD_PORT_B) & 0xFC);
    }
}

void speaker_play(uint32_t freq_hz) {
    if (!speaker_enabled || freq_hz < 20 || freq_hz > 20000) return;

    uint32_t div = PIT_BASE_HZ / freq_hz;

    uint8_t port_b = inb(KBD_PORT_B);
    outb(KBD_PORT_B, (port_b & 0xFC) | 0x01);
    io_wait();

    outb(PIT_CMD_PORT, 0xB6);
    io_wait();
    outb(PIT_CH2_DATA, (uint8_t)(div & 0xFF));
    io_wait();
    outb(PIT_CH2_DATA, (uint8_t)((div >> 8) & 0xFF));
    io_wait();

    outb(KBD_PORT_B, (port_b & 0xFC) | 0x03);
}

void speaker_stop(void) {
    outb(KBD_PORT_B, inb(KBD_PORT_B) & 0xFC);
}

void speaker_beep(uint32_t freq_hz, uint32_t delay_loops) {
    if (!speaker_enabled) return;
    speaker_play(freq_hz);
    for (volatile uint32_t i = 0; i < delay_loops; i++) {
        __asm__ __volatile__("pause");
    }
    speaker_stop();
}

// Read the current counter of channel 0 PIT for precise synchronization of the WAV sample rate
static inline uint16_t pit_read_ch0(void) {
    outb(PIT_CMD_PORT, 0x00); // Latch counter 0
    uint8_t lo = inb(PIT_CH0_DATA);
    uint8_t hi = inb(PIT_CH0_DATA);
    return (uint16_t)((hi << 8) | lo);
}

// Play PCM data (.WAV) via 1-bit PWM (Mode 0) on PC Speaker
void speaker_play_pcm(const uint8_t* data, uint32_t num_samples,
                      uint32_t sample_rate, uint16_t bits_per_sample,
                      uint16_t channels) {
    if (!speaker_enabled || !data || num_samples == 0 || sample_rate == 0) return;
    if (bits_per_sample != 8 && bits_per_sample != 16) return;
    if (channels != 1 && channels != 2) return;

    // Number of PIT ticks (1.193182 MHz) per audio sample
    uint32_t ticks_per_sample = PIT_BASE_HZ / sample_rate;
    if (ticks_per_sample < 16) ticks_per_sample = 16;

    // Maximum PWM pulse width (limited to ~54 ticks = ~22 kHz carrier)
    uint32_t max_pwm = (ticks_per_sample > 54) ? 54 : (ticks_per_sample - 2);
    if (max_pwm < 4) max_pwm = 4;

    uint32_t bytes_per_sample = (bits_per_sample / 8) * channels;
    uint8_t base_port = (inb(KBD_PORT_B) & 0xFC) | 0x03;

    // Set PIT channel 2 to Mode 0 (One-Shot, low byte only)
    outb(PIT_CMD_PORT, 0x90);
    outb(KBD_PORT_B, base_port);

    uint16_t prev_cnt = pit_read_ch0();
    uint32_t acc_ticks = 0;

    for (uint32_t i = 0; i < num_samples; i++) {
        const uint8_t* frame = data + i * bytes_per_sample;
        uint8_t pcm8 = 128;

        if (bits_per_sample == 8) {
            if (channels == 1) {
                pcm8 = frame[0];
            } else {
                pcm8 = (uint8_t)(((uint16_t)frame[0] + (uint16_t)frame[1]) >> 1);
            }
        } else {
            // 16-bit signed little-endian -> unsigned 8-bit [0..255]
            int16_t s0 = (int16_t)((uint16_t)frame[0] | ((uint16_t)frame[1] << 8));
            int32_t mixed = s0;
            if (channels == 2) {
                int16_t s1 = (int16_t)((uint16_t)frame[2] | ((uint16_t)frame[3] << 8));
                mixed = (mixed + s1) >> 1;
            }
            pcm8 = (uint8_t)((mixed + 32768) >> 8);
        }

        // Calculate the pulse duration (1 .. max_pwm)
        uint8_t pulse = (uint8_t)(1 + ((uint32_t)pcm8 * (max_pwm - 1)) / 255);

        // Start a PWM pulse on channel 2
        outb(PIT_CH2_DATA, pulse);

        // Wait for the end of the current sample period according to the PIT timer
        while (acc_ticks < ticks_per_sample) {
            uint16_t cur_cnt = pit_read_ch0();
            uint16_t delta = (prev_cnt >= cur_cnt)
                             ? (prev_cnt - cur_cnt)
                             : (uint16_t)(prev_cnt + (65536U - cur_cnt));
            prev_cnt = cur_cnt;
            acc_ticks += delta;
        }
        acc_ticks -= ticks_per_sample;
    }

    speaker_stop();
}

int driver_main(void) {
    speaker_stop();
    speaker_enabled = 1;
    SYS_TABLE->speaker_set_enabled = speaker_set_enabled;
    SYS_TABLE->speaker_beep        = speaker_beep;
    SYS_TABLE->speaker_play        = speaker_play;
    SYS_TABLE->speaker_stop        = speaker_stop;
    SYS_TABLE->speaker_play_pcm    = speaker_play_pcm;
    return 1;
}
