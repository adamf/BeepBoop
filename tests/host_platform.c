/* SPDX-License-Identifier: MIT */
/* BeepBoop's host tests: fm1.h on a computer. Time moves only when a test says so (sim_ms): one pass of loop() a
 * millisecond, audio() every 256 frames, as on the FM-1. The screen is the platform's own framebuffer and drawing
 * (platform/common.c), so what the tests save as pictures is what the FM-1 shows. */
#include "host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint8_t h;
  uint8_t pad;
  uint8_t first, last;
  const uint8_t *adv;
  const uint8_t *bw;
  const uint16_t *off;
  const uint8_t *data;
} felucca_font_t;
#include "felucca_font.h"

static void fmt_int(char *b, int32_t v) { snprintf(b, 12, "%d", (int)v); }
#include "common.c"

static uint32_t now_ms, now_us;
static uint32_t h_keys, h_kp, h_kr, h_btn, h_bp, h_br, taps_k, taps_b, cur_k, cur_b;
static int32_t h_enc[ENC_COUNT], pend_enc[ENC_COUNT];
static uint32_t h_master = 700, h_floor;
uint32_t host_led_keys, host_led_buttons;
host_audio_t host_audio;

uint32_t millis(void) { return now_ms; }
uint32_t micros(void) { return now_us; }
uint32_t keys(void) { return h_keys; }
int key_held(int k) { return (unsigned)k < KEY_COUNT && (h_keys >> k & 1u); }
int key_pressed(int k) { return (unsigned)k < KEY_COUNT && (h_kp >> k & 1u); }
int key_released(int k) { return (unsigned)k < KEY_COUNT && (h_kr >> k & 1u); }
uint32_t buttons(void) { return h_btn; }
int button_held(int b) { return (unsigned)b < BTN_COUNT && (h_btn >> b & 1u); }
int button_pressed(int b) { return (unsigned)b < BTN_COUNT && (h_bp >> b & 1u); }
int button_released(int b) { return (unsigned)b < BTN_COUNT && (h_br >> b & 1u); }
int32_t encoder(int e) { return (unsigned)e < ENC_COUNT ? h_enc[e] : 0; }
uint32_t master_knob(void) { return h_master; }
void master_floor(uint32_t q12) { h_floor = q12; }
void led_key(int k, int on) {
  if ((unsigned)k < KEY_COUNT) {
    host_led_keys = on ? host_led_keys | 1u << k : host_led_keys & ~(1u << k);
  }
}
void led_button(int b, int on) {
  if ((unsigned)b < BTN_COUNT) {
    host_led_buttons = on ? host_led_buttons | 1u << b : host_led_buttons & ~(1u << b);
  }
}
void led_backlight(int level) { (void)level; }
int screen_pending(void) { return 0; }
int midi_read(uint8_t *s, uint8_t *d1, uint8_t *d2) { return (void)s, (void)d1, (void)d2, 0; }
void midi_send(uint8_t s, uint8_t d1, uint8_t d2) { (void)s, (void)d1, (void)d2; }
void midi_frame(uint32_t at) { (void)at; }
void print(const char *s) { fprintf(stderr, "%s\n", s); }

static uint8_t store[SETTINGS_MAX];
static int32_t store_len = -1;
int settings_load(void *p, uint32_t n) {
  if (store_len < 0 || (uint32_t)store_len != n) {
    return -1;
  }
  memcpy(p, store, n);
  return 0;
}
int settings_save(const void *p, uint32_t n) {
  if (n > sizeof store) {
    return -1;
  }
  memcpy(store, p, n);
  store_len = (int32_t)n;
  return 0;
}
void host_forget_settings(void) { store_len = -1; }

/* ---- input */
void host_key(int k, int down) {
  if (down) {
    taps_k |= 1u << k;
    cur_k |= 1u << k;
  } else {
    cur_k &= ~(1u << k);
  }
}
void host_button(int b, int down) {
  if (down) {
    taps_b |= 1u << b;
    cur_b |= 1u << b;
  } else {
    cur_b &= ~(1u << b);
  }
}
void host_turn(int e, int n) { pend_enc[e] += n; }
void host_master(uint32_t v) { h_master = v > 1023 ? 1023 : v; }

static void snapshot(void) {
  int e;
  h_kp = taps_k | (cur_k & ~h_keys);
  h_kr = h_keys & ~cur_k;
  h_keys = cur_k;
  h_bp = taps_b | (cur_b & ~h_btn);
  h_br = h_btn & ~cur_b;
  h_btn = cur_b;
  taps_k = taps_b = 0;
  for (e = 0; e < ENC_COUNT; e++) {
    h_enc[e] = pend_enc[e];
    pend_enc[e] = 0;
  }
}

/* ---- time */
static int32_t blk[512];
static uint32_t owed;
static FILE *wav;
static uint32_t wav_frames;

static void wav_header(FILE *f, uint32_t frames) {
  uint32_t data = frames * 4u, v;
  fseek(f, 0, SEEK_SET);
  fwrite("RIFF", 1, 4, f);
  v = 36u + data;
  fwrite(&v, 4, 1, f);
  fwrite("WAVEfmt ", 1, 8, f);
  v = 16;
  fwrite(&v, 4, 1, f);
  {
    uint16_t fmt = 1, ch = 2, bits = 16, align = 4;
    uint32_t rate = 44100, bps = 44100u * 4u;
    fwrite(&fmt, 2, 1, f);
    fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f);
    fwrite(&bps, 4, 1, f);
    fwrite(&align, 2, 1, f);
    fwrite(&bits, 2, 1, f);
  }
  fwrite("data", 1, 4, f);
  fwrite(&data, 4, 1, f);
}

void host_wav_start(const char *path) {
  wav = fopen(path, "wb");
  wav_frames = 0;
  if (wav) {
    wav_header(wav, 0);
  }
}
void host_wav_stop(void) {
  if (wav) {
    wav_header(wav, wav_frames);
    fclose(wav);
    wav = 0;
  }
}

static int32_t *cap_buf;
static uint32_t cap_max, cap_n;
void host_capture_start(int32_t *buf, uint32_t max) { cap_buf = buf, cap_max = max, cap_n = 0; }
uint32_t host_capture_stop(void) {
  cap_buf = 0;
  return cap_n;
}

static void audio_block(void) {
  uint32_t i, q12 = h_floor + ((((h_master * h_master) >> 8) * (4096u - h_floor)) >> 12);
  memset(blk, 0, sizeof blk);
  audio(blk, 256);
  for (i = 0; cap_buf && i < 256u && cap_n < cap_max; i++) {
    cap_buf[cap_n++] = blk[2u * i] + blk[2u * i + 1u];
  }
  for (i = 0; i < 512u; i++) {
    int32_t raw = blk[i], v = (raw * (int32_t)q12) >> 12, a = raw < 0 ? -raw : raw;
    v = v > 32767 ? 32767 : v < -32767 ? -32767 : v;
    if (a > host_audio.peak_raw) {
      host_audio.peak_raw = a;
    }
    host_audio.sum_abs += (uint64_t)a;
    host_audio.samples++;
    if (wav) {
      int16_t s = (int16_t)v;
      fwrite(&s, 2, 1, wav);
    }
  }
  if (wav) {
    wav_frames += 256;
  }
  host_audio.blocks++;
}

void sim_ms(uint32_t ms) {
  while (ms--) {
    now_ms++;
    now_us += 1000u;
    snapshot();
    loop();
    fb_y0 = SCREEN_H, fb_y1 = 0;
    owed += 44100u;
    while (owed >= 1000u * 256u) {
      owed -= 1000u * 256u;
      audio_block();
    }
  }
}

void host_boot(void) {
  setup();
  fb_y0 = SCREEN_H, fb_y1 = 0;
}

void host_audio_reset(void) { memset(&host_audio, 0, sizeof host_audio); }
void host_sync(void) { owed = 0; } /* the audio blocks start now: the same timing every run */

/* ---- pictures: the framebuffer as a PPM (tools/ppm2png.py makes PNGs) */
void host_screenshot(const char *path) {
  FILE *f = fopen(path, "wb");
  int i;
  if (!f) {
    return;
  }
  fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
  for (i = 0; i < SCREEN_W * SCREEN_H; i++) {
    uint16_t c = fb_swap(fb[i]);
    uint8_t rgb[3] = {(uint8_t)(((c >> 11) & 31u) * 255u / 31u), (uint8_t)(((c >> 5) & 63u) * 255u / 63u), (uint8_t)((c & 31u) * 255u / 31u)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

uint16_t host_pixel(int x, int y) { return fb_swap(fb[y * SCREEN_W + x]); }
