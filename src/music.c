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

/* ---- drum families' colours: big drums warm, small ones cool */
uint16_t drum_color(int cls) {
  static const uint16_t COL[DC_COUNT] = {RGB(200, 40, 50),  RGB(235, 130, 40), RGB(250, 210, 60), RGB(80, 200, 230),
                                         RGB(120, 170, 255), RGB(110, 200, 90), RGB(200, 120, 230), RGB(255, 110, 180)};
  return COL[(unsigned)cls % DC_COUNT];
}

/* ---- grooves: what Boom plays (PLAY), written as steps (x = hit) for the kit's roles. Each has its own kit,
 * unless a drum friend is singing: then Boom plays theirs */
typedef struct {
  uint8_t len, swing, meter, kit;
  struct {
    uint8_t role, vel;
    const char *steps;
  } lane[5];
} groove_src_t;
static const groove_src_t GROOVE_SRC[DR_COUNT] = {
    [DR_STEADY] = {16, 0, 4, KIT_ACOUSTIC, {{ROLE_KICK, 100, "x...x...x...x..."}, {ROLE_HAT, 35, "..x...x...x...x."}}},
    [DR_ROCK] = {16, 0, 4, KIT_ACOUSTIC, {{ROLE_KICK, 110, "x.......x.x....."}, {ROLE_SNARE, 100, "....x.......x..."}, {ROLE_HAT, 40, "x.x.x.x.x.x.x.x."}}},
    [DR_MARCH] = {16, 0, 4, KIT_ORCHESTRA, {{ROLE_KICK, 105, "x.......x......."}, {ROLE_SNARE, 90, "....x.x.....x.xx"}, {ROLE_SNARE, 50, "..x.......x....."}}},
    [DR_WALTZ] = {12, 0, 3, KIT_ACOUSTIC, {{ROLE_KICK, 110, "x..........."}, {ROLE_RIM, 70, "....x...x..."}, {ROLE_SHAKER, 35, "..x...x...x."}}},
    [DR_DISCO] = {16, 0, 4, KIT_808, {{ROLE_KICK, 110, "x...x...x...x..."}, {ROLE_CLAP, 85, "....x.......x..."}, {ROLE_HATO, 45, "..x...x...x...x."}, {ROLE_HAT, 35, "x...x...x...x..."}}},
    [DR_BOSSA] = {16, 0, 4, KIT_WORLD, {{ROLE_KICK, 95, "x..xx..xx..xx..x"}, {ROLE_RIM, 80, "x..x..x...x..x.."}, {ROLE_SHAKER, 35, "xxxxxxxxxxxxxxxx"}}},
    [DR_HIPHOP] = {16, 2, 4, KIT_808, {{ROLE_KICK, 115, "x......x..x....."}, {ROLE_SNARE, 100, "....x.......x..."}, {ROLE_HAT, 40, "x.x.x.x.x.x.x.x."}}},
    [DR_TICKTOCK] = {16, 0, 4, KIT_WORLD, {{ROLE_WOOD, 85, "x...x...x...x..."}, {ROLE_WOOD2, 70, "..x...x...x...x."}}},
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
    g->kit = src->kit;
    for (l = 0; l < 5 && src->lane[l].steps; l++) {
      g->role[l] = src->lane[l].role;
      g->vel[l] = src->lane[l].vel;
      for (s = 0; s < 16 && src->lane[l].steps[s]; s++) {
        if (src->lane[l].steps[s] == 'x') {
          g->bits[l] |= (uint16_t)(1u << s);
        }
      }
      g->lanes = (uint8_t)(l + 1);
    }
  }
}
