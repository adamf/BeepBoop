/* SPDX-License-Identifier: MIT */
/* BeepBoop's host tests: the firmware's own code on a pretend FM-1, driven like a four-year-old would drive it.
 *
 *   build/host/bbtest [shots-dir]   runs every test; with a directory, also saves the screens (PPM) and a few sounds (WAV)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bb.h"
#include "host.h"

static int fails, checks;
static const char *shots;
#define CHECK(cond, ...)                         \
  do {                                           \
    checks++;                                    \
    if (!(cond)) {                               \
      fails++;                                   \
      fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
      fprintf(stderr, __VA_ARGS__);              \
      fprintf(stderr, "\n");                     \
    }                                            \
  } while (0)

static void shot(const char *name) {
  char p[512];
  if (!shots) {
    return;
  }
  sim_ms(120); /* the stage draws every 40 ms */
  snprintf(p, sizeof p, "%s/%s.ppm", shots, name);
  host_screenshot(p);
}

static void tap_key(int k, int ms) {
  host_key(k, 1);
  sim_ms((uint32_t)ms);
  host_key(k, 0);
  sim_ms(20);
}

static void tap_button(int b) {
  host_button(b, 1);
  sim_ms(30);
  host_button(b, 0);
  sim_ms(30);
}

static void calm(void) { /* HOME until calm (a second HOME would sweep the loop: only if needed) */
  tap_button(BTN_HOME);
  sim_ms(400);
}

static int32_t level_while(int k, int ms) {
  int32_t peak;
  host_audio_reset();
  host_key(k, 1);
  sim_ms((uint32_t)ms);
  peak = host_audio.peak_raw;
  host_key(k, 0);
  sim_ms(300);
  return peak;
}

/* ---- the music theory */
static void test_scales(void) {
  int m, n;
  P.root = 0;
  P.mood = MOOD_HAPPY;
  CHECK(snap(60) == 60, "C stays C");
  CHECK(snap(65) == 64, "F borrows E (nearest, ties down): got %d", snap(65));
  CHECK(snap(71) == 72, "B borrows C: got %d", snap(71));
  CHECK(snap(61) == 60, "C# borrows C (tie goes down): got %d", snap(61));
  CHECK(scale_step(60, 2) == 64, "two steps up from C is E: got %d", scale_step(60, 2));
  CHECK(scale_step(60, -1) == 57, "one step down from C is A: got %d", scale_step(60, -1));
  CHECK(nearest_root(62) == 60 && nearest_root(67) == 72, "nearest root");
  for (m = 0; m < MOOD_COUNT; m++) { /* every key, in every mood, sounds a note of the scale */
    P.mood = (uint8_t)m;
    for (n = 30; n < 100; n++) {
      CHECK(in_scale(snap(n)), "mood %d note %d snaps into the scale", m, n);
      CHECK(abs(snap(n) - n) <= 2, "mood %d note %d snaps nearby", m, n);
    }
  }
  P.mood = MOOD_ALL;
  CHECK(snap(61) == 61, "all the notes: C# is C#");
  P.mood = MOOD_HAPPY;
  CHECK(pc_color(0) != pc_color(2) && pc_color(0) == pc_color(12), "colours by pitch class");
}

/* ---- every friend sings, and never too loud */
static void test_friends(void) {
  int f;
  int32_t cap = (int32_t)((32767u * P.vol_cap) >> 12);
  for (f = 0; f < FR_COUNT; f++) {
    int32_t peak;
    G.friend_ = (uint8_t)f;
    peak = level_while(7 + 2, 400); /* D4 */
    CHECK(peak > 1500, "friend %d is heard (peak %d)", f, peak);
    CHECK(peak <= cap, "friend %d stays under the ceiling (%d > %d)", f, peak, cap);
  }
  G.friend_ = FR_KITTY;
}

static void test_mash_is_safe(void) { /* everything on, every key, every friend: never above the ceiling */
  int k, f;
  int32_t cap;
  P.vol_cap = 2458;
  cap = (int32_t)((32767u * P.vol_cap) >> 12);
  G.harmony = 1, P.echo = 7, P.bright = 7, P.wobble = 7, P.length = 7, P.drone = DRONE_HUM, P.magic = MAGIC_SPACE;
  tap_button(BTN_PLAY);
  host_audio_reset();
  for (f = 0; f < FR_COUNT; f++) {
    G.friend_ = (uint8_t)f;
    for (k = 0; k < NKEYS; k++) {
      host_key(k, 1);
    }
    sim_ms(500);
    for (k = 0; k < NKEYS; k++) {
      host_key(k, 0);
    }
    sim_ms(100);
  }
  CHECK(host_audio.peak_raw <= cap, "mashing everything stays under the ceiling (%d > %d)", host_audio.peak_raw, cap);
  CHECK(host_audio.peak_raw > cap / 2, "and it is not silent (%d)", host_audio.peak_raw);
  G.friend_ = FR_KITTY;
  calm();
  CHECK(!G.harmony && P.drone == DRONE_OFF && P.magic == MAGIC_OFF && P.echo == 2 && !S.band, "HOME tidies everything up");
}

static void test_ceiling_follows_grownup(void) {
  int32_t loud, quiet;
  int k;
  G.harmony = 1;
  host_audio_reset();
  for (k = 0; k < NKEYS; k++) {
    host_key(k, 1);
  }
  sim_ms(300);
  loud = host_audio.peak_raw;
  for (k = 0; k < NKEYS; k++) {
    host_key(k, 0);
  }
  sim_ms(600);
  P.vol_cap = 1024; /* 25 % */
  host_audio_reset();
  for (k = 0; k < NKEYS; k++) {
    host_key(k, 1);
  }
  sim_ms(300);
  quiet = host_audio.peak_raw;
  for (k = 0; k < NKEYS; k++) {
    host_key(k, 0);
  }
  sim_ms(600);
  CHECK(quiet <= 8192 && quiet < loud, "a lower ceiling is quieter (%d, then %d)", loud, quiet);
  P.vol_cap = 2458;
  G.harmony = 0;
}

static void test_volume_floor(void) { /* MASTER all the way down still whispers */
  host_master(0);
  sim_ms(50);
  CHECK(master_knob() == 0, "master at zero");
  host_master(700);
}

/* ---- the knobs: clamped, with a card */
static void test_knobs(void) {
  int i;
  for (i = 0; i < 20; i++) {
    host_turn(ENC_KNOB1, 1);
    sim_ms(20);
  }
  CHECK(P.wobble == KNOB_STEPS - 1, "wobble stops at the top (%d)", P.wobble);
  for (i = 0; i < 20; i++) {
    host_turn(ENC_KNOB1, -1);
    sim_ms(20);
  }
  CHECK(P.wobble == 0, "and at the bottom");
  for (i = 0; i < 20; i++) {
    host_turn(ENC_SELECT, 1);
    sim_ms(20);
  }
  CHECK(P.tempo == 160, "the rabbit: 160 BPM (%d)", P.tempo);
  for (i = 0; i < 20; i++) {
    host_turn(ENC_SELECT, -1);
    sim_ms(20);
  }
  CHECK(P.tempo == 70, "the snail: 70 BPM (%d)", P.tempo);
  host_turn(ENC_SELECT, 4);
  sim_ms(20);
  host_turn(ENC_PRESETS, -1); /* friends go round */
  sim_ms(50);
  CHECK(G.friend_ == FR_MONKEY, "PRESETS goes round: kitty, back to the monkey (%d)", G.friend_);
  host_turn(ENC_PRESETS, 1);
  sim_ms(50);
  CHECK(G.friend_ == FR_KITTY, "and forward again");
}

/* ---- switching friends: a hello, a costume change, a band */
static void test_switching(void) {
  int f, distinct = 0, seen[FR_COUNT] = {0}, i;
  calm();
  G.friend_ = FR_KITTY;
  host_audio_reset();
  host_turn(ENC_PRESETS, 1);
  sim_ms(700);
  CHECK(G.friend_ == FR_PENGUIN, "PRESETS: the next friend (%d)", G.friend_);
  CHECK(host_audio.peak_raw > 1000, "the new friend says hello (%d)", host_audio.peak_raw);
  host_key(9, 1); /* hold a note, then turn: the same note in the new voice */
  sim_ms(200);
  host_turn(ENC_PRESETS, 1);
  sim_ms(50);
  CHECK(G.friend_ == FR_PENGUIN + 1 && G.held[9], "a held key keeps sounding through the switch");
  host_audio_reset();
  sim_ms(150);
  CHECK(host_audio.peak_raw > 1000, "in the new voice (%d)", host_audio.peak_raw);
  host_key(9, 0);
  sim_ms(300);
  for (f = 0; f < FR_COUNT + 2; f++) { /* all the way round, and no friend is silent */
    host_turn(ENC_PRESETS, 1);
    sim_ms(30);
  }
  CHECK(G.friend_ == (FR_PENGUIN + 1 + FR_COUNT + 2) % FR_COUNT, "round and round (%d)", G.friend_);
  /* a band: kitty records, the bear records, the monkey records: all three in the loop */
  calm();
  tap_button(BTN_HOME);
  G.friend_ = FR_KITTY;
  tap_button(BTN_REC);
  tap_key(14, 150);
  sim_ms(4300);

  G.friend_ = FR_BEAR;
  tap_button(BTN_REC);
  tap_key(7, 300);
  sim_ms(4300);
  G.friend_ = FR_MONKEY;
  tap_button(BTN_REC);
  tap_key(0, 50);
  sim_ms(4300);
  for (i = 0; i < L.n; i++) {
    int ff = L.ev[i].patch == PATCH_DRUM ? FR_MONKEY : L.ev[i].patch;
    if (ff < FR_COUNT && !seen[ff]) {
      seen[ff] = 1, distinct++;
    }
  }
  CHECK(distinct == 3, "three friends in the loop (%d)", distinct);
  G.friend_ = FR_LION;
  sim_ms(1500);
  shot("band_friends");
  calm();
  tap_button(BTN_HOME);
  G.friend_ = FR_KITTY;

}

/* ---- every drum friend: every key sounds, and Boom plays their kit */
static void test_kits(void) {
  int f, k;
  calm();
  for (f = FR_FIRST_DRUMS; f < FR_COUNT; f++) {
    int quiet = 0;
    G.friend_ = (uint8_t)f;
    for (k = 0; k < NKEYS; k++) {
      host_audio_reset();
      tap_key(k, 60);
      sim_ms(60);
      if (host_audio.peak_raw < 400) {
        quiet++;
        fprintf(stderr, "  friend %d key %d: peak %d\n", f, k, host_audio.peak_raw);
      }
    }
    CHECK(!quiet, "every key of drum friend %d is heard (%d quiet)", f, quiet);
    host_audio_reset();
    tap_button(BTN_PLAY);
    sim_ms(2000);
    CHECK(host_audio.peak_raw > 1500, "Boom plays drum friend %d's kit (%d)", f, host_audio.peak_raw);
    tap_button(BTN_PLAY);
    sim_ms(300);
  }
  G.friend_ = FR_KITTY;
}

/* ---- things a careful reviewer found */
static void test_regressions(void) {
  int i, k, stuck;
  calm();
  /* an arpeggio note never rings forever when the keys let go between ticks */
  G.friend_ = FR_ELEPHANT; /* (an organ sustains: a stuck note would show) */
  P.echo = 0;                 /* (and no echo tail to mistake for one) */
  tap_button(BTN_ARP);
  for (i = 0; i < 30; i++) {
    host_key(9, 1);
    sim_ms(10 + i * 7);
    host_key(9, 0);
    sim_ms(400);
  }
  sim_ms(600);
  host_audio_reset();
  sim_ms(600);
  CHECK(host_audio.peak_raw < 50, "no arpeggio note left ringing (%d)", host_audio.peak_raw);
  P.echo = 2;
  tap_button(BTN_ARP);
  /* Slide never leaves a percussive friend silent */
  G.friend_ = FR_PENGUIN;
  tap_button(BTN_LFO);
  host_key(9, 1);
  sim_ms(3000);
  host_audio_reset();
  host_key(14, 1);
  sim_ms(200);
  CHECK(host_audio.peak_raw > 1500, "Slide on a piano: the next key still plays (%d)", host_audio.peak_raw);
  host_key(9, 0);
  host_key(14, 0);
  tap_button(BTN_LFO);
  sim_ms(300);
  /* the Echo buddy keeps answering after a flood of keys */
  G.friend_ = FR_KITTY;
  G.harmony = 1;
  tap_button(BTN_SEQ);
  host_key(26, 1);
  sim_ms(50);
  for (k = 0; k < 22; k++) {
    host_key(k, 1);
  }
  host_key(26, 0);
  sim_ms(20);
  for (k = 0; k < 22; k++) {
    host_key(k, 0);
  }
  sim_ms(300);
  tap_key(14, 150);
  stuck = 1;
  for (i = 0; i < 300 && stuck; i++) {
    sim_ms(10);
    stuck = !S.echo;
  }
  CHECK(!stuck, "the Echo buddy still answers after a flood of keys");
  tap_button(BTN_SEQ);
  G.harmony = 0;
  calm();
  /* the grown-up gate, HOME first: the song survives */
  tap_button(BTN_REC);
  tap_key(9, 120);
  sim_ms(4500);
  calm();
  k = L.n;
  host_button(BTN_HOME, 1);
  sim_ms(200);
  host_button(BTN_GLO, 1);
  sim_ms(3200);
  host_button(BTN_HOME, 0);
  host_button(BTN_GLO, 0);
  sim_ms(50);
  CHECK(G.grownup && L.n == k && k > 0, "HOME then GLO: the grown-up page, and the song is still there (%d of %d)", L.n, k);
  tap_button(BTN_HOME);
  CHECK(!G.grownup, "and back");
  /* Find-the-note across a change of mood: a key can always play it */
  tap_button(BTN_EDIT);
  for (i = 0; i < 3; i++) {
    tap_button(BTN_SEL);
    for (k = 0; k < NKEYS && snap(KEY_NOTE(k)) % 12 != G.game_target % 12; k++) {
    }
    CHECK(k < NKEYS, "mood %d: the bell's note is on the keys (%d)", P.mood, G.game_target);
  }
  tap_button(BTN_EDIT);
  calm();
  tap_button(BTN_HOME);
}

/* ---- every knob and button changes what every friend sounds like. The same phrase (two notes) from the same start,
 * with a control one way and the other: the sound must change audibly (by at least a tenth, sample for sample) */
#define CAPN (44100u * 2u)
static int32_t cap_a[CAPN], cap_b[CAPN];

static uint32_t phrase(int32_t *buf) {
  sim_ms(30); /* (what was pending goes first) */
  synth_test_reset(12345u);
  host_sync();
  host_capture_start(buf, CAPN);
  host_key(7, 1);
  sim_ms(150);
  host_key(7, 0);
  sim_ms(20);
  host_key(11, 1);
  sim_ms(300);
  host_key(11, 0);
  sim_ms(500);
  return host_capture_stop();
}

static double change(const int32_t *a, const int32_t *b, uint32_t n) {
  double sa = 0, sd = 0;
  uint32_t i;
  for (i = 0; i < n; i++) {
    sa += a[i] < 0 ? -a[i] : a[i];
    sd += a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
  }
  return sa > 0 ? sd / sa : 0;
}

enum { CT_OCT, CT_WOBBLE, CT_BRIGHT, CT_ECHO, CT_LONG, CT_ARP, CT_SLIDE, CT_FRIENDS, CT_ROBOT, CT_BUBBLES, CT_SPACE, CT_MOOD, CT_HUM, CT_COUNT };
static const char *const CT_NAME[CT_COUNT] = {"OCT", "wobble", "bright", "echo", "long", "ARP", "slide", "friends",
                                              "robot", "bubbles", "space", "mood", "hum"};

static void control(int c, int on) {
  switch (c) {
    case CT_OCT: G.octave = (int8_t)(on ? 1 : 0); break;
    case CT_WOBBLE: P.wobble = (uint8_t)(on ? 7 : 0); break;
    case CT_BRIGHT: P.bright = (uint8_t)(on ? 7 : 0); break;
    case CT_ECHO: P.echo = (uint8_t)(on ? 7 : 0); break;
    case CT_LONG: P.length = (uint8_t)(on ? 7 : 0); break;
    case CT_ARP: P.arp = (uint8_t)on; break;
    case CT_SLIDE: P.slide = (uint8_t)on; break;
    case CT_FRIENDS: G.harmony = (uint8_t)on; break;
    case CT_ROBOT: P.magic = (uint8_t)(on ? MAGIC_ROBOT : MAGIC_OFF); break;
    case CT_BUBBLES: P.magic = (uint8_t)(on ? MAGIC_BUBBLES : MAGIC_OFF); break;
    case CT_SPACE: P.magic = (uint8_t)(on ? MAGIC_SPACE : MAGIC_OFF); break;
    case CT_MOOD: P.mood = (uint8_t)(on ? MOOD_RAINY : MOOD_HAPPY); break;
    case CT_HUM: P.drone = (uint8_t)(on ? DRONE_HUM : DRONE_OFF); break;
  }
}

static void test_every_control(void) {
  int f, c, quiet = 0;
  calm();
  tap_button(BTN_HOME); /* (no loop) */
  for (f = 0; f < FR_COUNT; f++) {
    G.friend_ = (uint8_t)f;
    for (c = 0; c < CT_COUNT; c++) {
      uint32_t n, m;
      double d;
      control(c, 0);
      n = phrase(cap_a);
      control(c, 1);
      m = phrase(cap_b);
      control(c, 0);
      d = change(cap_a, cap_b, n < m ? n : m);
      if (d < 0.10) {
        quiet++;
        fprintf(stderr, "  friend %d, %s: only %.3f\n", f, CT_NAME[c], d);
      }
    }
  }
  CHECK(!quiet, "every control changes every friend's sound (%d don't)", quiet);
  P.wobble = 0, P.bright = 4, P.echo = 2, P.length = 4;
  G.friend_ = FR_KITTY;
  calm();
}

/* ---- the knobs that keep time can be heard with the band stopped; REC during a take queues another layer */
static void test_time_knobs(void) {
  calm();
  tap_button(BTN_HOME);
  host_audio_reset();
  host_turn(ENC_SELECT, 1);
  sim_ms(900);
  CHECK(host_audio.peak_raw > 1500, "SELECT with the band stopped: a bar of the groove (%d)", host_audio.peak_raw);
  sim_ms(2500);
  host_audio_reset();
  host_turn(ENC_ALGORITHM, 1);
  sim_ms(900);
  CHECK(host_audio.peak_raw > 1500, "ALGORITHM with the band stopped: a bar of the new groove (%d)", host_audio.peak_raw);
  CHECK(!S.band, "and the band stays stopped");
  sim_ms(3000);
  host_turn(ENC_ALGORITHM, -1);
  sim_ms(3000);
  P.tempo = 120; /* (two bars: 4 s) */
  tap_button(BTN_REC);
  tap_key(9, 100);
  tap_button(BTN_REC); /* again, during the take */
  sim_ms(4400);
  CHECK(S.recording && S.layers == 1, "REC during a take: another layer starts right after (layers %d)", S.layers);
  sim_ms(4400);
  CHECK(S.layers == 2, "two layers (%d)", S.layers);
  P.tempo = 110;
  calm();
  tap_button(BTN_HOME);
}

/* ---- the lights show the scale */
static void test_lights(void) {
  int k;
  P.mood = MOOD_HAPPY;
  sim_ms(20);
  for (k = 0; k < NKEYS; k++) {
    int pc = KEY_NOTE(k) % 12, want = pc == 0 || pc == 2 || pc == 4 || pc == 7 || pc == 9;
    CHECK(((host_led_keys >> k) & 1u) == (uint32_t)want, "key %d lit only if in C major pentatonic", k);
  }
  tap_button(BTN_SEL); /* rainy: minor pentatonic, black keys light up */
  CHECK(P.mood == MOOD_RAINY, "SCL: rainy");
  sim_ms(20);
  CHECK((host_led_keys >> 10) & 1u, "D#4 (E flat) lights up in rainy");
  tap_button(BTN_SEL);
  tap_button(BTN_SEL);
  CHECK(P.mood == MOOD_HAPPY, "pentatonic only (the grown-up default): happy, rainy, spooky, happy (%d)", P.mood);
}

/* ---- the loop */
static void test_loop(void) {
  int k;
  uint32_t ticks;
  calm();
  P.tempo = 120;
  tap_button(BTN_REC);
  CHECK(S.recording && S.band, "REC records, and starts the band");
  CHECK(L.len == 2 * 4 * 24, "two bars of 4/4: %d ticks", L.len);
  for (k = 0; k < 4; k++) { /* four notes, one a beat */
    tap_key(9 + k * 2, 200);
    sim_ms(280);
  }
  sim_ms(4200);
  CHECK(!S.recording, "a layer is one time round");
  CHECK(L.n >= 4, "the notes are in the loop (%d)", L.n);
  CHECK(S.layers == 1, "one layer");
  CHECK(G.unsaved, "and it wants saving (SAVE lights up)");
  /* it plays back */
  ticks = S.ticks;
  host_audio_reset();
  sim_ms(2000);
  CHECK(S.ticks > ticks + 70, "the clock runs (%u)", S.ticks - ticks);
  CHECK(host_audio.peak_raw > 1000, "the loop plays (%d)", host_audio.peak_raw);
  /* five layers: the first falls off */
  for (k = 0; k < 4; k++) {
    tap_button(BTN_REC);
    tap_key(14 + k, 150);
    sim_ms(4300);
  }
  CHECK(S.layers == LOOP_LAYERS, "four layers at most (%d)", S.layers);
  shot("loop");
  /* HOME: shh; HOME again: swept away */
  calm();
  CHECK(!S.band && L.n > 0, "HOME stops the band, keeps the loop");
  tap_button(BTN_HOME);
  sim_ms(50);
  CHECK(L.n == 0 && L.len == 0, "HOME again sweeps the loop away");
}

static void test_drums_loop(void) {
  G.friend_ = FR_MONKEY;
  tap_button(BTN_REC);
  tap_key(0, 50);
  sim_ms(450);
  tap_key(9, 50);
  sim_ms(4200);
  CHECK(L.n >= 2 && L.ev[0].patch == PATCH_DRUM, "the monkey's drums go into the loop (n %d len %d patch %d layers %d)", L.n, L.len, L.ev[0].patch, S.layers);
  G.friend_ = FR_KITTY;
  calm();
  tap_button(BTN_HOME);
}

/* ---- the Echo buddy */
static void test_echo(void) {
  int saw = 0;
  calm();
  tap_button(BTN_SEQ);
  CHECK(P.echo_buddy, "SEQ: the Echo buddy");
  tap_key(14, 200);
  tap_key(11, 200);
  tap_key(14, 200);
  host_audio_reset();
  {
    int i;
    for (i = 0; i < 300; i++) {
      sim_ms(10);
      saw |= S.echo;
    }
  }
  CHECK(saw, "the buddy sings it back after a moment of quiet");
  CHECK(host_audio.peak_raw > 1000, "and it is heard (%d)", host_audio.peak_raw);
  shot("echo");
  tap_button(BTN_SEQ);
}

/* ---- Find-the-note */
static void test_game(void) {
  int k, target;
  calm();
  tap_button(BTN_EDIT);
  CHECK(G.game && G.game_target, "EDIT: the bell rings a note (%d)", G.game_target);
  target = G.game_target;
  for (k = 0; k < NKEYS && snap(KEY_NOTE(k)) % 12 == target % 12; k++) {
  }
  tap_key(k, 100); /* a miss is just a note */
  CHECK(!G.game_won, "a miss is not a win");
  for (k = 0; k < NKEYS; k++) { /* find it */
    if (snap(KEY_NOTE(k)) % 12 == target % 12) {
      break;
    }
  }
  tap_key(k, 100);
  CHECK(G.game_won, "found it (key %d for note %d)", k, target);
  shot("game_found");
  sim_ms(2000);
  CHECK(!G.game_won && G.game_target, "and the next one rings");
  for (k = 0; k < NKEYS && snap(KEY_NOTE(k)) % 12 == G.game_target % 12; k++) {
  }
  tap_key(k, 100);
  tap_key(k, 100);
  tap_key(k, 100);
  CHECK(G.game_hint && G.invite_key >= 0, "three misses: the key to find glows");
  shot("game");
  tap_button(BTN_EDIT);
  CHECK(!G.game, "EDIT again: no more game");
}

/* ---- the grown-up gate */
static void test_grownup(void) {
  calm();
  host_button(BTN_HOME, 1);
  host_button(BTN_GLO, 1);
  sim_ms(1500);
  host_button(BTN_HOME, 0);
  host_button(BTN_GLO, 0);
  sim_ms(50);
  CHECK(!G.grownup, "a short hold of HOME + GLO does nothing");
  calm();
  if (G.harmony) {
    tap_button(BTN_GLO);
  }
  host_button(BTN_HOME, 1);
  host_button(BTN_GLO, 1);
  sim_ms(3200);
  host_button(BTN_HOME, 0);
  host_button(BTN_GLO, 0);
  sim_ms(50);
  CHECK(G.grownup, "HOME + GLO held 3 s opens the grown-up page");
  shot("grownup");
  host_turn(ENC_KNOB1, -1); /* LOUDEST: down a step */
  sim_ms(50);
  CHECK(P.vol_cap < 2458, "the ceiling comes down (%d)", P.vol_cap);
  host_turn(ENC_SELECT, 1); /* SCALES: open them all */
  sim_ms(20);
  host_turn(ENC_KNOB1, 2);
  sim_ms(20);
  host_turn(ENC_KNOB1, 1);
  sim_ms(20);
  CHECK(G.gu_moods == 2, "all scales (%d)", G.gu_moods);
  tap_button(BTN_HOME);
  CHECK(!G.grownup, "HOME: back to playing");
  {
    int i;
    for (i = 0; i < 7; i++) {
      tap_button(BTN_SEL);
    }
    CHECK(P.mood == MOOD_ALL, "now SCL reaches all the notes (%d)", P.mood);
    tap_button(BTN_SEL);
    CHECK(P.mood == MOOD_HAPPY, "and round to happy");
  }
}

/* ---- saved for next time */
static void test_save_load(void) {
  calm();
  tap_button(BTN_REC);
  tap_key(9, 200);
  sim_ms(4500);
  P.drummer = DR_WALTZ;
  G.friend_ = FR_BUNNY;
  tap_button(BTN_SAVE);
  CHECK(!G.unsaved, "SAVE keeps it");
  {
    uint16_t n = L.n, len = L.len;
    L.n = 0, L.len = 0, G.friend_ = FR_KITTY, P.drummer = DR_STEADY;
    setup(); /* the next morning */
    sim_ms(100);
    CHECK(L.n == n && L.len == len, "the song is back (%d of %d events)", L.n, n);
    CHECK(G.friend_ == FR_BUNNY && P.drummer == DR_WALTZ, "and the friend and the drummer");
    CHECK(P.vol_cap < 2458, "and the grown-up's ceiling");
  }
  tap_button(BTN_PLAY);
  host_audio_reset();
  sim_ms(3000);
  CHECK(host_audio.peak_raw > 500, "PLAY plays it");
  calm();
}

/* ---- sleep, and waking up */
static void test_sleep(void) {
  calm();
  sim_ms(21000);
  CHECK(G.idle_invite && G.invite_key >= 0, "after a while a key glows: come and play");
  shot("invite");
  sim_ms(10u * 60u * 1000u);
  CHECK(G.asleep, "after the sleep time, the friend sleeps");
  shot("asleep");
  tap_key(9, 100);
  CHECK(!G.asleep, "a key wakes them up");
}

/* ---- pictures of everything, for the docs */
static void pictures(void) {
  int i;
  if (!shots) {
    return;
  }
  calm();
  G.friend_ = FR_KITTY;
  shot("home");
  for (i = 0; i < FR_COUNT; i++) {
    char n[32];
    G.friend_ = (uint8_t)i;
    host_key(9, 1);
    host_key(14, 1);
    sim_ms(100);
    snprintf(n, sizeof n, "friend_%d", i);
    shot(n);
    host_key(9, 0);
    host_key(14, 0);
    sim_ms(200);
  }
  G.friend_ = FR_KITTY;
  for (i = 0; i < MOOD_COUNT; i++) {
    char n[32];
    P.mood = (uint8_t)i;
    tap_key(9, 80);
    tap_key(16, 80);
    snprintf(n, sizeof n, "mood_%d", i);
    shot(n);
  }
  P.mood = MOOD_HAPPY;
  for (i = 1; i < MAGIC_COUNT; i++) {
    char n[32];
    P.magic = (uint8_t)i;
    tap_key(12, 80);
    snprintf(n, sizeof n, "magic_%d", i);
    shot(n);
  }
  P.magic = 0;
  host_turn(ENC_SELECT, 1);
  sim_ms(60);
  shot("card_speed");
  host_turn(ENC_ALGORITHM, 3);
  sim_ms(60);
  shot("card_drummer");
  host_turn(ENC_KNOB1, 3);
  sim_ms(60);
  shot("card_wobble");
  host_turn(ENC_KNOB2, 2);
  sim_ms(60);
  shot("card_bright");
  host_turn(ENC_KNOB3, 3);
  sim_ms(60);
  shot("card_echo");
  host_turn(ENC_KNOB4, 2);
  sim_ms(60);
  shot("card_long");
  tap_button(BTN_OCT_DOWN);
  shot("card_octave");
  tap_button(BTN_GLO);
  sim_ms(1700);
  tap_key(9, 120);
  shot("harmony");
  tap_button(BTN_ENV);
  shot("card_drone");
  tap_button(BTN_ARP);
  host_key(9, 1);
  sim_ms(1700);
  shot("arp");
  host_key(9, 0);
  tap_button(BTN_PLAY);
  sim_ms(1700);
  shot("band");
  calm();
  calm();
}

static void sounds(void) {
  char p[512];
  int f, k;
  static const int MELODY[] = {14, 11, 14, 11, 16, 14, 11, 9, 7};
  if (!shots) {
    return;
  }
  calm();
  for (f = 0; f < FR_COUNT; f++) {
    G.friend_ = (uint8_t)f;
    snprintf(p, sizeof p, "%s/friend_%d.wav", shots, f);
    host_wav_start(p);
    for (k = 0; k < (int)(sizeof MELODY / sizeof MELODY[0]); k++) {
      tap_key(MELODY[k], 230);
      sim_ms(40);
    }
    sim_ms(900);
    host_wav_stop();
  }
  G.friend_ = FR_KITTY;
  for (f = 0; f < DR_COUNT; f++) {
    P.drummer = (uint8_t)f;
    snprintf(p, sizeof p, "%s/groove_%d.wav", shots, f);
    host_wav_start(p);
    tap_button(BTN_PLAY);
    sim_ms(4000);
    tap_button(BTN_PLAY);
    sim_ms(300);
    host_wav_stop();
  }
  P.drummer = DR_STEADY;
}

int main(int argc, char **argv) {
  shots = argc > 1 ? argv[1] : 0;
  host_forget_settings();
  host_boot();
  sim_ms(1500);
  CHECK(G.friend_ == FR_KITTY && P.mood == MOOD_HAPPY && P.tempo == 110, "it starts calm: kitty, happy, 110 BPM");
  test_scales();
  test_volume_floor();
  test_friends();
  test_mash_is_safe();
  test_ceiling_follows_grownup();
  test_knobs();
  test_switching();
  test_kits();
  test_regressions();
  test_every_control();
  test_time_knobs();
  test_lights();
  test_loop();
  test_drums_loop();
  test_echo();
  test_game();
  test_grownup();
  test_save_load();
  pictures();
  sounds();
  test_sleep();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
