/* SPDX-License-Identifier: MIT */
#ifndef BB_HOST_H
#define BB_HOST_H
#include <stdint.h>

#include "fm1.h"

typedef struct {
  int32_t peak_raw; /* the app's output before MASTER: must stay under the ceiling */
  uint64_t sum_abs, samples;
  uint32_t blocks;
} host_audio_t;
extern host_audio_t host_audio;
extern uint32_t host_led_keys, host_led_buttons;

void host_boot(void);
void sim_ms(uint32_t ms);
void host_key(int k, int down);
void host_button(int b, int down);
void host_turn(int e, int n);
void host_master(uint32_t v);
void host_audio_reset(void);
void host_screenshot(const char *path);
void host_wav_start(const char *path);
void host_wav_stop(void);
void host_forget_settings(void);
uint16_t host_pixel(int x, int y);
void host_capture_start(int32_t *buf, uint32_t max); /* the app's sound (L + R, before MASTER) */
uint32_t host_capture_stop(void);
void synth_test_reset(uint32_t seed);
void host_sync(void);

#endif
