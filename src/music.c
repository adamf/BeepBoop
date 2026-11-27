/* SPDX-License-Identifier: MIT */
/* BeepBoop: the music theory. Scales ("moods"), snapping keys to the scale (Orff's "bars off"), colours (Boomwhacker),
 * the Monkey's drum keys and the drummer's grooves. Pure functions of P, safe from both threads. */
#include "bb.h"

/* the scale's pitch classes from the root, as bits */
#define B(pc) (1u << (pc))
const uint16_t MOOD_SCALE[MOOD_COUNT] = {
    [MOOD_HAPPY] = B(0) | B(2) | B(4) | B(7) | B(9),                 /* major pentatonic: do re mi sol la */
    [MOOD_RAINY] = B(0) | B(3) | B(5) | B(7) | B(10),                /* minor pentatonic */
    [MOOD_SUNNY] = B(0) | B(2) | B(4) | B(5) | B(7) | B(9) | B(11),  /* major */
    [MOOD_NIGHT] = B(0) | B(2) | B(3) | B(5) | B(7) | B(8) | B(10),  /* natural minor */
    [MOOD_SPOOKY] = B(0) | B(2) | B(3) | B(7) | B(8),                /* hirajoshi */
    [MOOD_DREAMY] = B(0) | B(2) | B(4) | B(6) | B(8) | B(10),        /* whole tone */
    [MOOD_BLUES] = B(0) | B(3) | B(5) | B(6) | B(7) | B(10),         /* blues */
    [MOOD_ALL] = 0x0FFFu,                                            /* every note: the real piano */
};

/* the friend's register: big friends sing low, small ones high (as a tuba and a flute do) */
const int8_t FRIEND_OCT[FR_COUNT] = {[FR_BIRD] = 1, [FR_BEAR] = -1, [FR_WHALE] = -1, [FR_DINO] = -1};

static int pc_rel(int note) { return ((note - (int)P.root) % 12 + 12) % 12; }

int in_scale(int note) { return (MOOD_SCALE[P.mood % MOOD_COUNT] >> pc_rel(note)) & 1; }

int snap(int note) {
  int d;
  if (in_scale(note)) {
    return note;
  }
  for (d = 1; d < 7; d++) { /* the nearest bar; a tie goes down */
    if (in_scale(note - d)) {
      return note - d;
    }
    if (in_scale(note + d)) {
      return note + d;
    }
  }
  return note;
}

int scale_step(int note, int steps) {
  int n = snap(note), guard = 0;
  while (steps > 0 && guard++ < 96) {
    n++;
    if (in_scale(n)) {
      steps--;
    }
  }
  while (steps < 0 && guard++ < 96) {
    n--;
    if (in_scale(n)) {
      steps++;
    }
  }
  return n;
}

int nearest_root(int note) {
  int r = note - pc_rel(note); /* the root at or below */
  return note - r > 6 ? r + 12 : r;
}

/* ---- colours: Chroma-Notes / Boomwhacker order, in words a four-year-old has: C red, D orange, E yellow, F green,
 * G blue, A purple, B pink. A sharp is the blend of its neighbours */
static const uint16_t NATURAL[7] = {RGB(235, 45, 45), RGB(255, 140, 20), RGB(255, 215, 0), RGB(60, 200, 70),
                                    RGB(30, 150, 240), RGB(150, 80, 230), RGB(255, 100, 190)};
static const uint8_t PC_NATURAL[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}; /* the natural at or below */

static uint16_t blend565(uint16_t a, uint16_t b) {
  uint32_t r = ((a >> 11) + (b >> 11)) / 2u, g = (((a >> 5) & 63u) + ((b >> 5) & 63u)) / 2u,
           bl = ((a & 31u) + (b & 31u)) / 2u;
  return (uint16_t)(r << 11 | g << 5 | bl);
}

uint16_t pc_color(int pc) {
  pc = ((pc % 12) + 12) % 12;
  if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10) {
    return blend565(NATURAL[PC_NATURAL[pc]], NATURAL[(PC_NATURAL[pc] + 1) % 7]);
  }
  return NATURAL[PC_NATURAL[pc]];
}

uint16_t note_color(int note) { return pc_color(note); }

/* ---- the Monkey's keys: big, low drums on the left, small, high ones on the right */
static const uint8_t DRUM_KEYS[NKEYS][2] = {
    /* F3  */ {DRUM_KICK, 0},     /* F#3 */ {DRUM_KICK, 6},  /* G3  */ {DRUM_KICK, 3},   /* G#3 */ {DRUM_CONGA, 0},
    /* A3  */ {DRUM_TOM, 0},      /* A#3 */ {DRUM_CONGA, 6}, /* B3  */ {DRUM_TOM, 5},    /* C4  */ {DRUM_TOM, 10},
    /* C#4 */ {DRUM_RIM, 0},      /* D4  */ {DRUM_SNARE, 0}, /* D#4 */ {DRUM_CLAP, 4},   /* E4  */ {DRUM_SNARE, 8},
    /* F4  */ {DRUM_CLAP, 0},     /* F#4 */ {DRUM_HAT, 8},   /* G4  */ {DRUM_HAT, 0},    /* G#4 */ {DRUM_SHAKER, 6},
    /* A4  */ {DRUM_HATO, 0},     /* A#4 */ {DRUM_COWBELL, 8}, /* B4 */ {DRUM_SHAKER, 0}, /* C5 */ {DRUM_TAMB, 0},
    /* C#5 */ {DRUM_WOOD, 12},    /* D5  */ {DRUM_COWBELL, 0}, /* D#5 */ {DRUM_BELL, 0}, /* E5  */ {DRUM_WOOD, 2},
    /* F5  */ {DRUM_WOOD, 8},     /* F#5 */ {DRUM_BELL, 7},  /* G5  */ {DRUM_CRASH, 0},
};

int drum_of_key(int k, uint8_t *pitch) {
  k = CLAMP(k, 0, NKEYS - 1);
  if (pitch) {
    *pitch = DRUM_KEYS[k][1];
  }
  return DRUM_KEYS[k][0];
}

uint16_t drum_color(int drum) {
  switch (drum) {
    case DRUM_KICK:
      return RGB(200, 40, 50);
    case DRUM_TOM:
    case DRUM_CONGA:
      return RGB(235, 130, 40);
    case DRUM_SNARE:
    case DRUM_RIM:
    case DRUM_CLAP:
      return RGB(250, 210, 60);
    case DRUM_HAT:
    case DRUM_HATO:
    case DRUM_SHAKER:
    case DRUM_TAMB:
      return RGB(80, 200, 230);
    case DRUM_COWBELL:
    case DRUM_WOOD:
      return RGB(110, 200, 90);
    default:
      return RGB(200, 120, 230);
  }
}

/* ---- grooves: what Boom plays (PLAY). Written as steps, x = hit */
typedef struct {
  uint8_t len, swing, meter;
  struct {
    uint8_t drum, vel, pitch;
    const char *steps;
  } lane[5];
} groove_src_t;
static const groove_src_t GROOVE_SRC[DR_COUNT] = {
    [DR_STEADY] = {16, 0, 4, {{DRUM_KICK, 100, 3, "x...x...x...x..."}, {DRUM_HAT, 35, 0, "..x...x...x...x."}}},
    [DR_ROCK] = {16, 0, 4, {{DRUM_KICK, 110, 3, "x.......x.x....."}, {DRUM_SNARE, 100, 0, "....x.......x..."}, {DRUM_HAT, 40, 0, "x.x.x.x.x.x.x.x."}}},
    [DR_MARCH] = {16, 0, 4, {{DRUM_KICK, 105, 3, "x.......x......."}, {DRUM_SNARE, 90, 4, "....x.x.....x.xx"}, {DRUM_SNARE, 50, 4, "..x.......x....."}}},
    [DR_WALTZ] = {12, 0, 3, {{DRUM_KICK, 110, 0, "x..........."}, {DRUM_RIM, 70, 0, "....x...x..."}, {DRUM_SHAKER, 35, 0, "..x...x...x."}}},
    [DR_DISCO] = {16, 0, 4, {{DRUM_KICK, 110, 3, "x...x...x...x..."}, {DRUM_CLAP, 85, 0, "....x.......x..."}, {DRUM_HATO, 45, 0, "..x...x...x...x."}, {DRUM_HAT, 35, 0, "x...x...x...x..."}}},
    [DR_BOSSA] = {16, 0, 4, {{DRUM_KICK, 95, 0, "x..xx..xx..xx..x"}, {DRUM_RIM, 80, 0, "x..x..x...x..x.."}, {DRUM_SHAKER, 35, 0, "xxxxxxxxxxxxxxxx"}}},
    [DR_HIPHOP] = {16, 2, 4, {{DRUM_KICK, 115, 3, "x......x..x....."}, {DRUM_SNARE, 100, 2, "....x.......x..."}, {DRUM_HAT, 40, 0, "x.x.x.x.x.x.x.x."}}},
    [DR_TICKTOCK] = {16, 0, 4, {{DRUM_WOOD, 85, 12, "x...x...x...x..."}, {DRUM_WOOD, 70, 4, "..x...x...x...x."}}},
};
groove_t GROOVE[DR_COUNT];

void music_init(void) {
  int d, l, s;
  for (d = 0; d < DR_COUNT; d++) {
    groove_t *g = &GROOVE[d];
    const groove_src_t *src = &GROOVE_SRC[d];
    memset(g, 0, sizeof *g);
    g->len = src->len;
    g->swing = src->swing;
    g->meter = src->meter;
    for (l = 0; l < 5 && src->lane[l].steps; l++) {
      g->drum[l] = src->lane[l].drum;
      g->vel[l] = src->lane[l].vel;
      g->pitch[l] = src->lane[l].pitch;
      for (s = 0; s < 16 && src->lane[l].steps[s]; s++) {
        if (src->lane[l].steps[s] == 'x') {
          g->bits[l] |= (uint16_t)(1u << s);
        }
      }
      g->lanes = (uint8_t)(l + 1);
    }
  }
}
