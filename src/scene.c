/* SPDX-License-Identifier: MIT */
/* BeepBoop: the screen. No words for the child: pictures, colours and movement.
 *
 *   0..33     the legend: what the knobs do, in the same places as the knobs (speed, friend, drummer on the left;
 *             wobble, bright, echo, long on the right), each with how far it's turned
 *   34..199   the stage: the mood's world, the friend who sings, Boom the drum, notes floating out at the height of
 *             their pitch (a picture of the tune), the loop strip, and a card for whatever was just touched
 *   200..239  the keys, as they are on the FM-1, in their notes' colours; keys outside the scale are dark ("bars off")
 *
 * Drawn only when it changes; the stage at most every 40 ms and only once the last frame has gone to the screen. */
#include "bb.h"
#include "gfx.h"

#define TOP_H 34
#define STAGE_Y 34
#define STAGE_H 166
#define KEYS_Y 200

#define C_PANEL RGB(28, 26, 40)
#define C_INK RGB(30, 24, 40)
#define C_WHITE RGB(255, 255, 255)
#define C_EYE RGB(20, 20, 30)
#define C_MOUTH RGB(120, 30, 50)
#define C_TONGUE RGB(240, 110, 130)

/* each knob owns a colour, here and on its card */
#define K_SPEED RGB(255, 150, 40)
#define K_DRUM RGB(230, 70, 80)
#define K_WOBBLE RGB(90, 220, 110)
#define K_BRIGHT RGB(255, 210, 40)
#define K_ECHO RGB(70, 170, 255)
#define K_LONG RGB(250, 110, 200)

static uint32_t now, last_stage, card_until, bump_until, poof_until, sweep_until, saved_until, sparkle_until;
static uint32_t hop_until, boom_until, bell_until, wake_until, switch_at;
static int switch_dir;
/* the band: every friend in the loop stands on stage and sings its own notes */
#define BAND_MAX 5
static uint8_t band_n, band_friend[BAND_MAX];
static uint32_t band_gen = 0xFFFFFFFFu, band_sing[BAND_MAX];
static uint8_t card, bump_card;
static uint32_t top_hash = 1, keys_hash = 1;
static uint8_t last_beat;
static uint32_t beat_at;

/* ---- particles: notes, stars, bubbles, zzz */
#define NP 32
enum { PK_NOTE, PK_POW, PK_BUBBLE, PK_Z, PK_CONFETTI, PK_ECHO, PK_SPARK };
typedef struct {
  int16_t x, y; /* Q4 */
  int8_t vx, vy;
  uint16_t c;
  uint8_t r, life, kind, live;
} part_t;
static part_t part[NP];
static uint8_t part_next;

static void spawn(int kind, int x, int y, int vx, int vy, int r, uint16_t c, int life) {
  part_t *p = &part[part_next++ % NP];
  p->kind = (uint8_t)kind, p->x = (int16_t)(x * 16), p->y = (int16_t)(y * 16), p->vx = (int8_t)vx, p->vy = (int8_t)vy;
  p->r = (uint8_t)r, p->c = c, p->life = (uint8_t)life, p->live = 1;
}

/* ---- where the friend stands, and how big: OCT- makes them bigger (lower), OCT+ smaller (higher) */
static int friend_x(void) { return 166; }
static int friend_y(void) { return 128; }
static int friend_r(void) { return 38 - 6 * G.octave; }

static int pitch_y(int note) { return CLAMP(188 - (note - 40) * 130 / 56, 60, 188); }

/* a new friend slides in from the side the knob turned towards */
static int slide_in(int dist, int ms) {
  uint32_t t = now - switch_at;
  return t < (uint32_t)ms ? switch_dir * dist * (ms - (int)t) / ms : 0;
}

void scene_friend_switch(int dir) {
  switch_dir = dir;
  switch_at = now = millis();
  hop_until = now + 300;
}

static int friend_of_kit(int kit) {
  int f;
  for (f = FR_FIRST_DRUMS; f < FR_COUNT; f++) {
    if (FRIEND[f].kit == kit) {
      return f;
    }
  }
  return FR_MONKEY;
}

static void band_update(void) {
  int i, k;
  if (band_gen == S.loop_gen) {
    return;
  }
  band_gen = S.loop_gen;
  band_n = 0;
  for (i = 0; i < L.n && band_n < BAND_MAX; i++) {
    int f = L.ev[i].patch == PATCH_DRUM ? friend_of_kit(L.ev[i].len) : L.ev[i].patch;
    if (f >= FR_COUNT) {
      continue;
    }
    for (k = 0; k < band_n && band_friend[k] != f; k++) {
    }
    if (k == band_n) {
      band_sing[band_n] = 0;
      band_friend[band_n++] = (uint8_t)f;
    }
  }
}

static int band_x(int i) { return 72 + i * 26; }
#define BAND_Y (STAGE_Y + STAGE_H - 18)

static int band_find(int f) {
  int k;
  band_update();
  for (k = 0; k < band_n; k++) {
    if (band_friend[k] == f) {
      return k;
    }
  }
  return -1;
}

void scene_note(int note, int patch, int src) {
  uint16_t c = note_color(note);
  if (src == V_SRC_ECHO) {
    spawn(PK_ECHO, 56, 90, 3, -1, 6, c, 70);
    return;
  }
  if (src == V_SRC_LOOP) { /* from the friend who played it, at the height of its pitch */
    int k = band_find(patch);
    if (k >= 0) {
      band_sing[k] = now + 220;
    }
    spawn(PK_NOTE, k >= 0 ? band_x(k) : friend_x() - friend_r() - 6, pitch_y(note), -2, 0, 4, c, 90);
    return;
  }
  if (src == V_SRC_DRONE) {
    return;
  }
  (void)patch;
  spawn(PK_NOTE, friend_x() - friend_r() - 6, pitch_y(note), -2, 0, src == V_SRC_ARP ? 5 : 7, c, 110);
  hop_until = now + 160;
}

void scene_drum_loop(int cls, int kit) {
  int k = band_find(friend_of_kit(kit));
  if (k >= 0) {
    band_sing[k] = now + 160;
    spawn(PK_POW, band_x(k), BAND_Y - 20, 0, -1, 6, drum_color(cls), 10);
  }
  boom_until = now + 100;
}

void scene_drum(int drum) {
  int big = drum == DC_KICK || drum == DC_TOM || drum == DC_FX;
  spawn(PK_POW, friend_x() - 30 + (int)(random32() % 60), 70 + (int)(random32() % 60), 0, -1, big ? 12 : 8,
        drum_color(drum), 14);
  hop_until = now + 140;
  boom_until = now + 120;
}

void scene_card(int what) {
  card = (uint8_t)what;
  card_until = now + 1600;
}

void scene_bump(int what) {
  scene_card(what);
  bump_card = (uint8_t)what;
  bump_until = now + 260;
}

void scene_poof(void) {
  int i;
  poof_until = now + 700;
  for (i = 0; i < 10; i++) {
    spawn(PK_SPARK, friend_x(), friend_y(), (int)(random32() % 9) - 4, (int)(random32() % 9) - 4, 5, C_WHITE, 18);
  }
}

void scene_sparkle(void) {
  int i;
  sparkle_until = now + 1200;
  for (i = 0; i < 16; i++) {
    spawn(PK_CONFETTI, 30 + (int)(random32() % 180), 40, (int)(random32() % 5) - 2, 1 + (int)(random32() % 3), 3,
          pc_color((int)(random32() % 12)), 40);
  }
}

void scene_sweep(void) { sweep_until = now + 700; }
void scene_saved(void) {
  saved_until = now + 1400;
  scene_sparkle();
}

void scene_init(void) {
  memset(part, 0, sizeof part);
  top_hash = keys_hash = 1;
  wake_until = millis() + 1200;
}

/* ================================================================== pictures */

static void eyes(int x, int y, int r, int closed, int look) {
  int dx = r * 2 / 5, er = r / 5 + 2;
  if (closed) {
    crect(x - dx - er, y, er * 2, 2, C_EYE);
    crect(x + dx - er, y, er * 2, 2, C_EYE);
    return;
  }
  fill_circle(x - dx, y, er, C_WHITE);
  fill_circle(x + dx, y, er, C_WHITE);
  fill_circle(x - dx + look, y + 1, er / 2 + 1, C_EYE);
  fill_circle(x + dx + look, y + 1, er / 2 + 1, C_EYE);
}

static void mouth(int x, int y, int r, int open, uint16_t body) {
  int w = r / 3 + 2;
  if (open > 2) {
    fill_ellipse(x, y + open / 2, w, open / 2 + 1, C_MOUTH);
    fill_ellipse(x, y + open - 1, w / 2, 2, C_TONGUE);
  } else {
    fill_ellipse(x, y, w, 4, C_MOUTH); /* a smile: a crescent */
    fill_ellipse(x, y - 2, w + 1, 4, body);
  }
}

/* everyone without a drawing of their own: a body, ears, a nose, and what makes them themselves (friends.c) */
static void draw_critter(int f, int x, int y, int r, int open, int closed, int look) {
  const friend_t *fr = &FRIEND[(unsigned)f % FR_COUNT];
  uint32_t ex = fr->extra;
  uint16_t body = fr->body, belly = fr->belly ? fr->belly : fr->body, acc = fr->accent;
  int rx = r, ry = r, i, er = r / 5 + 2, eye_y = y - r / 4;
  if (fr->shape == SH_WIDE) {
    rx = r + r / 5, ry = r * 4 / 5;
  } else if (fr->shape == SH_TALL) {
    rx = r * 5 / 6, ry = r + r / 8;
  } else if (fr->shape == SH_DOME) {
    ry = r * 3 / 4, y -= r / 4;
  }
  /* behind */
  if (ex & EX_SHELL) {
    fill_ellipse(x, y + r / 3, r + r / 3, r * 3 / 4, acc);
    for (i = -1; i <= 1; i++) {
      fill_circle(x + i * r / 2, y + r / 4, r / 5, mix565(acc, C_INK, 60));
    }
  }
  if (ex & EX_WINGS) {
    int flap = (now / 90) & 1 ? 3 : -3;
    fill_ellipse(x - rx - 2, y + flap, r / 3, r / 2, dim565(body, 200));
    fill_ellipse(x + rx + 2, y - flap, r / 3, r / 2, dim565(body, 200));
  }
  if (ex & EX_TENTACLES) {
    int n = fr->shape == SH_DOME ? 5 : 6;
    for (i = 0; i < n; i++) {
      int tx = x - rx + rx * 2 * i / (n - 1), j, px = tx, py = y + ry - 4;
      for (j = 1; j <= 4; j++) {
        int nx = tx + isin((int)(now / 4) + i * 50 + j * 70) * 5 / 256, ny = y + ry - 4 + j * r / 4;
        thick_line(px, py, nx, ny, r / 6 + 2 - j / 2, fr->shape == SH_DOME ? acc : body);
        px = nx, py = ny;
      }
    }
  }
  if (ex & EX_LEGS) {
    for (i = 0; i < 4; i++) {
      int ly = y - r / 3 + i * r / 4, wig = isin((int)(now / 3) + i * 90) * 3 / 256;
      thick_line(x - rx + 4, ly, x - rx - r / 2, ly - 8 + wig, 3, acc);
      thick_line(x - rx - r / 2, ly - 8 + wig, x - rx - r / 2 - 6, ly + 10, 3, acc);
      thick_line(x + rx - 4, ly, x + rx + r / 2, ly - 8 - wig, 3, acc);
      thick_line(x + rx + r / 2, ly - 8 - wig, x + rx + r / 2 + 6, ly + 10, 3, acc);
    }
  }
  if (ex & EX_MANE) {
    for (i = 0; i < 7; i++) {
      int a = 150 + i * 40;
      fill_circle(x + icos(a) * (r - 2) / 256, y + isin(a) * (r - 2) / 256 - r / 6, r / 4,
                  (ex & EX_RAINBOW) ? pc_color(i * 2) : acc);
    }
  }
  if (ex & EX_WOOL) {
    for (i = 0; i < 10; i++) {
      fill_circle(x + icos(i * 36) * r / 256, y + isin(i * 36) * r / 256, r / 3 + 1, acc);
    }
  }
  if (ex & EX_SPIKES) {
    for (i = 0; i < 9; i++) {
      int a = 190 + i * 20, bx = x + icos(a) * (r - 4) / 256, by = y + isin(a) * (r - 4) / 256;
      fill_tri(bx - icos(a + 90) * 6 / 256, by - isin(a + 90) * 6 / 256, bx + icos(a + 90) * 6 / 256, by + isin(a + 90) * 6 / 256,
               x + icos(a) * (r + 10) / 256, y + isin(a) * (r + 10) / 256, acc);
    }
  }
  /* ears */
  switch (fr->ears) {
    case EA_POINTY:
      fill_tri(x - rx + 2, y - ry / 2, x - rx / 2, y - ry - ry / 3, x - rx / 6, y - ry + 4, body);
      fill_tri(x + rx - 2, y - ry / 2, x + rx / 2, y - ry - ry / 3, x + rx / 6, y - ry + 4, body);
      fill_tri(x - rx + 9, y - ry / 2, x - rx / 2, y - ry - ry / 6, x - rx / 4, y - ry + 6, acc ? acc : belly);
      fill_tri(x + rx - 9, y - ry / 2, x + rx / 2, y - ry - ry / 6, x + rx / 4, y - ry + 6, acc ? acc : belly);
      break;
    case EA_ROUND:
    case EA_SMALL: {
      int er2 = fr->ears == EA_SMALL ? r / 5 + 1 : r / 3 + 2;
      fill_circle(x - rx * 2 / 3, y - ry * 3 / 4, er2, body);
      fill_circle(x + rx * 2 / 3, y - ry * 3 / 4, er2, body);
      fill_circle(x - rx * 2 / 3, y - ry * 3 / 4, er2 / 2, belly);
      fill_circle(x + rx * 2 / 3, y - ry * 3 / 4, er2 / 2, belly);
      break;
    }
    case EA_BIG:
      fill_circle(x - rx * 3 / 4, y - ry * 3 / 4, r / 2, body);
      fill_circle(x + rx * 3 / 4, y - ry * 3 / 4, r / 2, body);
      fill_circle(x - rx * 3 / 4, y - ry * 3 / 4, r / 3, acc);
      fill_circle(x + rx * 3 / 4, y - ry * 3 / 4, r / 3, acc);
      break;
    case EA_FLOPPY:
      break; /* (after the head: they hang over it) */
    case EA_HORNS:
      fill_tri(x - rx / 2 - 5, y - ry + 6, x - rx / 2 + 5, y - ry + 4, x - rx / 2 - 4, y - ry - 12, RGB(250, 240, 210));
      fill_tri(x + rx / 2 - 5, y - ry + 4, x + rx / 2 + 5, y - ry + 6, x + rx / 2 + 4, y - ry - 12, RGB(250, 240, 210));
      break;
    case EA_ANTLERS:
      for (i = -1; i <= 1; i += 2) {
        int bx = x + i * rx / 2, by = y - ry + 4;
        thick_line(bx, by, bx + i * 8, by - 18, 3, acc);
        thick_line(bx + i * 4, by - 9, bx + i * 14, by - 12, 3, acc);
        thick_line(bx + i * 7, by - 15, bx + i * 2, by - 24, 3, acc);
      }
      break;
    case EA_TUFTS:
      fill_tri(x - rx + 2, y - ry / 2, x - rx / 3, y - ry, x - rx - 4, y - ry - 10, body);
      fill_tri(x + rx - 2, y - ry / 2, x + rx / 3, y - ry, x + rx + 4, y - ry - 10, body);
      break;
    case EA_OSSICONES:
      for (i = -1; i <= 1; i += 2) {
        thick_line(x + i * rx / 3, y - ry + 4, x + i * rx / 3, y - ry - 12, 4, body);
        fill_circle(x + i * rx / 3, y - ry - 13, 4, acc);
      }
      break;
  }
  /* the head */
  fill_ellipse(x, y, rx, ry, body);
  if (fr->belly && fr->belly != body && !(ex & EX_WOOL)) {
    fill_ellipse(x, y + ry / 3, rx * 2 / 3, ry / 2, belly);
  }
  if (fr->ears == EA_FLOPPY) {
    fill_ellipse(x - rx + 2, y - ry / 4, r / 4, r / 2, (ex & EX_WOOL) ? body : acc);
    fill_ellipse(x + rx - 2, y - ry / 4, r / 4, r / 2, (ex & EX_WOOL) ? body : acc);
  }
  if (ex & EX_SPOTS) {
    static const int8_t SPOT[5][3] = {{-5, -4, 3}, {4, -6, 2}, {6, 2, 3}, {-7, 3, 2}, {1, -9, 2}};
    for (i = 0; i < 5; i++) {
      fill_circle(x + SPOT[i][0] * rx / 10, y + SPOT[i][1] * ry / 10, SPOT[i][2] * r / 14 + 1, acc);
    }
  }
  if (ex & EX_MASK) {
    fill_ellipse(x, eye_y, rx * 3 / 4, r / 5 + 2, acc);
  }
  if (ex & EX_CHEEKS) {
    fill_circle(x - rx * 2 / 3, y + r / 6, r / 4, mix565(body, acc, 140));
    fill_circle(x + rx * 2 / 3, y + r / 6, r / 4, mix565(body, acc, 140));
  }
  /* eyes */
  if (ex & EX_BIGEYES) {
    int dx = r * 2 / 5, be = r / 4 + 3;
    if (fr->extra & EX_WINGS) { /* the owl's rings */
      fill_circle(x - dx, eye_y, be + 3, belly);
      fill_circle(x + dx, eye_y, be + 3, belly);
    }
    if (closed) {
      crect(x - dx - be, eye_y, be * 2, 3, C_EYE);
      crect(x + dx - be, eye_y, be * 2, 3, C_EYE);
    } else {
      fill_circle(x - dx, eye_y, be, f == FR_ALIEN ? C_EYE : C_WHITE);
      fill_circle(x + dx, eye_y, be, f == FR_ALIEN ? C_EYE : C_WHITE);
      fill_circle(x - dx + look, eye_y + 1, be / 2, f == FR_ALIEN ? C_WHITE : C_EYE);
      fill_circle(x + dx + look, eye_y + 1, be / 2, f == FR_ALIEN ? C_WHITE : C_EYE);
    }
  } else {
    eyes(x, eye_y, r, closed, look);
  }
  if (ex & EX_SHADES) {
    fill_rrect(x - r * 2 / 5 - er - 2, eye_y - er, er * 2 + 4, er * 2, 3, acc);
    fill_rrect(x + r * 2 / 5 - er - 2, eye_y - er, er * 2 + 4, er * 2, 3, acc);
    crect(x - r * 2 / 5 + er, eye_y - 2, r * 4 / 5 - er * 2, 3, acc);
  }
  /* nose and mouth */
  switch (fr->nose) {
    case NO_SNOUT:
      fill_ellipse(x, y + r / 8, r / 4 + 2, r / 6 + 1, acc);
      fill_circle(x - 4, y + r / 8, 2, C_INK);
      fill_circle(x + 4, y + r / 8, 2, C_INK);
      mouth(x, y + r / 2, r, open, body);
      break;
    case NO_MUZZLE:
      fill_ellipse(x, y + r / 3, r / 2, r / 3, belly);
      fill_circle(x - 5, y + r / 4, 2, C_INK);
      fill_circle(x + 5, y + r / 4, 2, C_INK);
      mouth(x, y + r / 2, r * 3 / 4, open, belly);
      break;
    case NO_BILL:
      if (open > 2) {
        fill_ellipse(x, y + r / 6 + open / 4, r / 2, r / 6 + 1, acc);
        fill_ellipse(x, y + r / 6 + open / 8, r / 3, open / 4 + 1, C_MOUTH);
      }
      fill_ellipse(x, y + r / 6, r / 2, r / 6, acc);
      break;
    case NO_BEAK:
      fill_tri(x - 6, y, x + 6, y, x, y + 8 + open / 3, acc ? acc : RGB(255, 170, 40));
      if (open > 2) {
        fill_tri(x - 4, y + 2, x + 4, y + 2, x, y + 4 + open / 4, C_MOUTH);
      }
      break;
    case NO_POINT:
      fill_tri(x - r / 4, y, x + r / 4, y, x, y + r / 3, belly);
      fill_circle(x, y + r / 3 - 1, 3, C_INK);
      mouth(x, y + r / 2, r * 3 / 4, open, body);
      break;
    case NO_DOT:
      fill_ellipse(x, y + r / 10, 4, 3, acc ? acc : C_INK);
      mouth(x, y + r / 3, r, open, belly);
      break;
    default:
      mouth(x, y + r / 4, r, open, body);
  }
  if (ex & EX_WHISKERS) {
    thick_line(x - r - 4, y + 2, x - r / 2, y + 4, 2, C_INK);
    thick_line(x + r + 4, y + 2, x + r / 2, y + 4, 2, C_INK);
    thick_line(x - r - 2, y + 9, x - r / 2, y + 7, 2, C_INK);
    thick_line(x + r + 2, y + 9, x + r / 2, y + 7, 2, C_INK);
  }
  /* on top */
  if (ex & EX_CREST) {
    for (i = -1; i <= 1; i++) {
      fill_tri(x + i * 5 - 3, y - ry + 3, x + i * 5 + 3, y - ry + 3, x + i * 7, y - ry - 9, acc ? acc : body);
    }
  }
  if (ex & EX_ANTENNAE) {
    int bob = isin((int)(now / 3)) * 3 / 256;
    thick_line(x - r / 3, y - ry + 2, x - r / 2, y - ry - 14 + bob, 2, body);
    thick_line(x + r / 3, y - ry + 2, x + r / 2, y - ry - 14 - bob, 2, body);
    fill_circle(x - r / 2, y - ry - 15 + bob, 4, RGB(255, 220, 60));
    fill_circle(x + r / 2, y - ry - 15 - bob, 4, RGB(255, 220, 60));
  }
  if (ex & EX_HORN) { /* the unicorn's */
    fill_tri(x - 6, y - ry + 4, x + 6, y - ry + 4, x, y - ry - r * 2 / 3, acc);
    thick_line(x - 4, y - ry - 2, x + 4, y - ry - 6, 1, RGB(255, 255, 255));
    thick_line(x - 3, y - ry - 10, x + 3, y - ry - 14, 1, RGB(255, 255, 255));
  }
  if (ex & EX_PHONES) { /* the DJ's headphones */
    for (i = 0; i <= 8; i++) {
      int a = 180 + i * 180 / 8;
      fill_circle(x + icos(a) * (rx + 3) / 256, y + isin(a) * (ry + 3) / 256, 3, RGB(60, 60, 70));
    }
    fill_rrect(x - rx - 6, y - 8, 10, 18, 4, RGB(230, 60, 80));
    fill_rrect(x + rx - 4, y - 8, 10, 18, 4, RGB(230, 60, 80));
  }
}

/* the friends: one round body, and what makes each one itself */
static void draw_friend(int f, int x, int y, int r, int open, int closed, int look) {
  uint16_t body, belly;
  switch (f) {
    case FR_KITTY:
      body = RGB(255, 170, 90), belly = RGB(255, 225, 190);
      fill_tri(x - r + 2, y - r / 2, x - r / 2, y - r - r / 3, x - r / 6, y - r + 4, body);
      fill_tri(x + r - 2, y - r / 2, x + r / 2, y - r - r / 3, x + r / 6, y - r + 4, body);
      fill_tri(x - r + 9, y - r / 2, x - r / 2, y - r - r / 6, x - r / 4, y - r + 6, RGB(255, 140, 170));
      fill_tri(x + r - 9, y - r / 2, x + r / 2, y - r - r / 6, x + r / 4, y - r + 6, RGB(255, 140, 170));
      fill_circle(x, y, r, body);
      fill_ellipse(x, y + r / 3, r * 2 / 3, r / 2, belly);
      thick_line(x - r - 6, y + 2, x - r / 2, y + 4, 2, C_INK);
      thick_line(x + r + 6, y + 2, x + r / 2, y + 4, 2, C_INK);
      eyes(x, y - r / 5, r, closed, look);
      fill_tri(x - 3, y + 2, x + 3, y + 2, x, y + 6, RGB(240, 90, 120));
      mouth(x, y + r / 3, r, open, belly);
      return;
    case FR_FROG:
      body = RGB(90, 200, 80), belly = RGB(190, 240, 150);
      fill_circle(x - r / 2, y - r * 3 / 4, r / 3 + 2, body);
      fill_circle(x + r / 2, y - r * 3 / 4, r / 3 + 2, body);
      fill_ellipse(x, y, r + r / 5, r * 4 / 5, body);
      fill_ellipse(x, y + r / 3, r * 3 / 4, r / 3, belly);
      if (closed) {
        crect(x - r / 2 - 6, y - r * 3 / 4, 12, 2, C_EYE);
        crect(x + r / 2 - 6, y - r * 3 / 4, 12, 2, C_EYE);
      } else {
        fill_circle(x - r / 2, y - r * 3 / 4, r / 4 + 1, C_WHITE);
        fill_circle(x + r / 2, y - r * 3 / 4, r / 4 + 1, C_WHITE);
        fill_circle(x - r / 2 + look, y - r * 3 / 4, r / 8 + 1, C_EYE);
        fill_circle(x + r / 2 + look, y - r * 3 / 4, r / 8 + 1, C_EYE);
      }
      if (open > 2) {
        fill_ellipse(x, y + open / 3, r * 2 / 3, open / 3 + 2, C_MOUTH);
      } else {
        crect(x - r * 2 / 3, y + 2, r * 4 / 3, 3, C_MOUTH);
      }
      return;
    case FR_BIRD:
      body = RGB(80, 170, 255), belly = RGB(200, 235, 255);
      fill_tri(x - 4, y - r + 2, x + 2, y - r - 14, x + 8, y - r + 4, RGB(255, 200, 60));
      fill_circle(x, y, r, body);
      fill_ellipse(x - r + 4, y + r / 4, r / 3, r / 2, RGB(50, 130, 220));
      fill_ellipse(x, y + r / 3, r / 2, r / 2, belly);
      eyes(x, y - r / 4, r, closed, look);
      fill_tri(x - 9, y + 2, x + 9, y + 2, x, y + 10 + open / 3, RGB(255, 170, 40));
      if (open > 2) {
        fill_tri(x - 7, y + 4, x + 7, y + 4, x, y + 6 + open / 3, C_MOUTH);
      }
      return;
    case FR_BEAR:
      body = RGB(165, 105, 60), belly = RGB(225, 180, 130);
      fill_circle(x - r * 2 / 3, y - r * 2 / 3, r / 3 + 2, body);
      fill_circle(x + r * 2 / 3, y - r * 2 / 3, r / 3 + 2, body);
      fill_circle(x - r * 2 / 3, y - r * 2 / 3, r / 6 + 1, belly);
      fill_circle(x + r * 2 / 3, y - r * 2 / 3, r / 6 + 1, belly);
      fill_circle(x, y, r, body);
      fill_ellipse(x, y + r / 4, r / 2, r / 3 + 2, belly);
      eyes(x, y - r / 4, r, closed, look);
      fill_ellipse(x, y + r / 10, 5, 4, C_INK);
      mouth(x, y + r / 3, r, open, belly);
      return;
    case FR_ROBOT:
      body = RGB(175, 185, 205), belly = RGB(120, 130, 155);
      thick_line(x, y - r, x, y - r - 12, 3, belly);
      fill_circle(x, y - r - 14, 5, (now / 300) & 1 ? RGB(255, 80, 80) : RGB(255, 200, 80));
      fill_rrect(x - r, y - r, 2 * r, 2 * r, r / 3, body);
      fill_rrect(x - r + 6, y - r + 8, 2 * r - 12, r - 4, 6, belly);
      if (closed) {
        crect(x - r / 2 - 5, y - r / 2, 10, 3, RGB(120, 255, 200));
        crect(x + r / 2 - 5, y - r / 2, 10, 3, RGB(120, 255, 200));
      } else {
        crect(x - r / 2 - 5 + look, y - r / 2 - 5, 10, 10, RGB(120, 255, 200));
        crect(x + r / 2 - 5 + look, y - r / 2 - 5, 10, 10, RGB(120, 255, 200));
      }
      {
        int i, w = r - 4;
        for (i = 0; i < 5; i++) {
          int h = open > 2 ? 3 + (open * ((i * 7 + (int)(now / 60)) % 5)) / 8 : 3;
          crect(x - w / 2 + i * w / 5, y + r / 2 - h / 2, w / 5 - 2, h, C_INK);
        }
      }
      return;
    case FR_GHOST: {
      int i, k = r / 3, wob = isin((int)(now / 4)) * 3 / 256;
      body = RGB(235, 235, 255);
      fill_circle(x, y - r / 4, r, body);
      crect(x - r, y - r / 4, 2 * r + 1, r, body);
      for (i = 0; i < 3; i++) {
        fill_circle(x - r + k + i * 2 * k + wob, y + r * 3 / 4, k, body);
      }
      eyes(x, y - r / 3, r, closed, look);
      fill_ellipse(x, y + r / 6, 4 + open / 4, 3 + open / 3, C_INK);
      return;
    }
    case FR_WHALE:
      body = RGB(70, 120, 210), belly = RGB(190, 215, 250);
      fill_tri(x + r, y, x + r + 18, y - 16, x + r + 18, y + 12, body);
      fill_ellipse(x, y, r + r / 4, r * 4 / 5, body);
      fill_ellipse(x - 4, y + r / 3, r, r / 3, belly);
      if (open > 6) {
        thick_line(x - 4, y - r * 4 / 5, x - 10, y - r - 10, 3, RGB(160, 220, 255));
        thick_line(x - 4, y - r * 4 / 5, x + 2, y - r - 10, 3, RGB(160, 220, 255));
      }
      eyes(x - r / 3, y - r / 4, r * 3 / 4, closed, look);
      mouth(x - r / 3, y + r / 6, r, open, body);
      return;
    case FR_BUNNY:
      body = RGB(250, 235, 245), belly = RGB(255, 160, 200);
      fill_ellipse(x - r / 3, y - r - r / 2, r / 5 + 2, r * 2 / 3, body);
      fill_ellipse(x + r / 3, y - r - r / 2, r / 5 + 2, r * 2 / 3, body);
      fill_ellipse(x - r / 3, y - r - r / 2, r / 10 + 1, r / 2, belly);
      fill_ellipse(x + r / 3, y - r - r / 2, r / 10 + 1, r / 2, belly);
      fill_circle(x, y, r, body);
      eyes(x, y - r / 4, r, closed, look);
      fill_ellipse(x, y + 2, 4, 3, belly);
      mouth(x, y + r / 3, r, open, body);
      crect(x - 4, y + r / 3 + 2, 3, 6, C_WHITE);
      crect(x + 1, y + r / 3 + 2, 3, 6, C_WHITE);
      return;
    case FR_ELEPHANT: {
      int sw = isin((int)(now / 3)) * 4 / 256;
      body = RGB(150, 160, 195), belly = RGB(220, 170, 190);
      fill_ellipse(x - r, y - 2, r * 2 / 3, r * 3 / 4, body);
      fill_ellipse(x + r, y - 2, r * 2 / 3, r * 3 / 4, body);
      fill_ellipse(x - r, y - 2, r / 2 - 2, r / 2, belly);
      fill_ellipse(x + r, y - 2, r / 2 - 2, r / 2, belly);
      fill_circle(x, y, r, body);
      eyes(x, y - r / 3, r, closed, look);
      thick_line(x, y, x + sw, y + r * 3 / 4, 10, body);
      thick_line(x + sw, y + r * 3 / 4, x + sw - 8 - open / 2, y + r - open / 2, 10, body);
      return;
    }
    case FR_PENGUIN: /* the piano player: tuxedo */
      body = RGB(40, 45, 70), belly = RGB(250, 250, 255);
      fill_ellipse(x - r + 2, y + r / 4, r / 4, r / 2, body); /* flippers */
      fill_ellipse(x + r - 2, y + r / 4, r / 4, r / 2, body);
      fill_ellipse(x, y, r * 4 / 5, r, body);
      fill_ellipse(x, y + r / 5, r / 2 + 2, r * 3 / 4, belly);
      fill_ellipse(x - r / 3, y + r - 2, r / 4, 4, RGB(255, 160, 40));
      fill_ellipse(x + r / 3, y + r - 2, r / 4, 4, RGB(255, 160, 40));
      eyes(x, y - r / 3, r, closed, look);
      fill_tri(x - 7, y - 4, x + 7, y - 4, x, y + 4 + open / 3, RGB(255, 160, 40));
      if (open > 2) {
        fill_tri(x - 5, y - 2, x + 5, y - 2, x, y + 1 + open / 4, C_MOUTH);
      }
      fill_tri(x - 6, y + r / 3, x - 6, y + r / 3 + 8, x, y + r / 3 + 4, RGB(230, 50, 70)); /* a bow tie */
      fill_tri(x + 6, y + r / 3, x + 6, y + r / 3 + 8, x, y + r / 3 + 4, RGB(230, 50, 70));
      return;
    case FR_BEE: { /* the violinist: stripes, wings that buzz */
      int dy, flap = (now / 40) & 1 ? 2 : -2;
      body = RGB(255, 205, 40);
      fill_ellipse(x - r / 2, y - r + flap, r / 2, r / 3, RGB(200, 235, 255));
      fill_ellipse(x + r / 2, y - r - flap, r / 2, r / 3, RGB(200, 235, 255));
      thick_line(x - r / 4, y - r + 4, x - r / 2, y - r - 14, 2, C_INK);
      thick_line(x + r / 4, y - r + 4, x + r / 2, y - r - 14, 2, C_INK);
      fill_circle(x - r / 2, y - r - 15, 3, C_INK);
      fill_circle(x + r / 2, y - r - 15, 3, C_INK);
      fill_circle(x, y, r, body);
      for (dy = r / 5; dy < r; dy += r / 2) { /* stripes, inside the round body */
        int j;
        for (j = 0; j < r / 5; j++) {
          int yy = dy + j, hw = isqrt(r * r - yy * yy);
          crect(x - hw, y + yy, 2 * hw + 1, 1, C_INK);
        }
      }
      eyes(x, y - r / 3, r, closed, look);
      mouth(x, y, r, open, body);
      return;
    }
    case FR_LION: { /* the trumpeter: a big mane */
      int i;
      body = RGB(250, 190, 70), belly = RGB(255, 230, 170);
      for (i = 0; i < 12; i++) {
        fill_circle(x + icos(i * 30) * (r + 2) / 256, y + isin(i * 30) * (r + 2) / 256, r / 3 + 1, RGB(200, 100, 40));
      }
      fill_circle(x, y, r, body);
      fill_circle(x - r * 2 / 3, y - r * 2 / 3, r / 5 + 1, body);
      fill_circle(x + r * 2 / 3, y - r * 2 / 3, r / 5 + 1, body);
      fill_ellipse(x, y + r / 4, r / 2, r / 3 + 2, belly);
      eyes(x, y - r / 4, r, closed, look);
      fill_tri(x - 5, y + 1, x + 5, y + 1, x, y + 6, RGB(150, 70, 50));
      mouth(x, y + r / 3, r, open, belly);
      return;
    }
    case FR_DINO: { /* the growly bass: spikes, and teeth when it roars */
      int i;
      body = RGB(110, 200, 120), belly = RGB(200, 240, 170);
      for (i = -2; i <= 2; i++) {
        int sx = x + i * r / 3, sy = y - r + (i < 0 ? -i : i) * r / 8;
        fill_tri(sx - 7, sy + 6, sx + 7, sy + 6, sx, sy - 9, RGB(240, 120, 60));
      }
      fill_circle(x, y, r, body);
      fill_ellipse(x, y + r / 3, r * 2 / 3, r / 2, belly);
      eyes(x, y - r / 3, r, closed, look);
      fill_circle(x - 5, y + 1, 2, C_INK);
      fill_circle(x + 5, y + 1, 2, C_INK);
      if (open > 2) {
        fill_ellipse(x, y + r / 3 + open / 3, r / 2, open / 3 + 2, C_MOUTH);
        for (i = -2; i <= 2; i++) {
          fill_tri(x + i * r / 6 - 3, y + r / 3, x + i * r / 6 + 3, y + r / 3, x + i * r / 6, y + r / 3 + 5, C_WHITE);
        }
      } else {
        mouth(x, y + r / 3, r, open, belly);
      }
      return;
    }
    case FR_MONKEY: { /* the Monkey: the drummer friend */
      body = RGB(140, 90, 50), belly = RGB(235, 200, 160);
      fill_circle(x - r, y - r / 6, r / 3 + 2, body);
      fill_circle(x + r, y - r / 6, r / 3 + 2, body);
      fill_circle(x - r, y - r / 6, r / 6 + 1, belly);
      fill_circle(x + r, y - r / 6, r / 6 + 1, belly);
      fill_circle(x, y, r, body);
      fill_ellipse(x, y + r / 6, r * 3 / 4, r * 3 / 5, belly);
      eyes(x, y - r / 5, r * 4 / 5, closed, look);
      mouth(x, y + r / 3, r, open, belly);
      thick_line(x - r - 4, y + r / 2, x - r - 18, y - r / 3 - (open > 2 ? 6 : 0), 4, RGB(240, 220, 160));
      thick_line(x + r + 4, y + r / 2, x + r + 18, y - r / 3 - (open > 2 ? 0 : 6), 4, RGB(240, 220, 160));
      return;
    }
    default:
      draw_critter(f, x, y, r, open, closed, look);
  }
}

/* Boom the drum, who keeps the beat: a different hat for every groove */
static void draw_boom(int d, int x, int y, int s, int awake, int hit) {
  int w = s, h = s * 3 / 4, i;
  uint16_t shell = RGB(220, 60, 70), head = RGB(250, 240, 215), rim = RGB(255, 205, 60);
  y -= hit ? 3 : 0;
  crect(x - w / 2, y - h / 2, w, h, shell);
  for (i = 0; i < 4; i++) { /* the zigzag */
    thick_line(x - w / 2 + i * w / 4, y - h / 2 + 3, x - w / 2 + i * w / 4 + w / 8, y + h / 2 - 3, 2, rim);
    thick_line(x - w / 2 + i * w / 4 + w / 8, y + h / 2 - 3, x - w / 2 + (i + 1) * w / 4, y - h / 2 + 3, 2, rim);
  }
  fill_ellipse(x, y + h / 2, w / 2, h / 6, shell);
  fill_ellipse(x, y - h / 2, w / 2, h / 5, hit ? C_WHITE : head);
  fill_rrect(x - w / 3, y - h / 4, w * 2 / 3, h / 2 + 2, 4, head);
  eyes(x, y - h / 10, w * 2 / 3, !awake, 0);
  mouth(x, y + h / 8, w * 2 / 3, hit ? 6 : 0, head);
  switch (d) { /* the hat */
    case DR_ROCK:
      for (i = -2; i <= 2; i++) {
        fill_tri(x + i * w / 6 - 4, y - h / 2 - 2, x + i * w / 6 + 4, y - h / 2 - 2, x + i * w / 5, y - h / 2 - 14, RGB(120, 60, 200));
      }
      break;
    case DR_MARCH:
      crect(x - w / 4, y - h / 2 - 22, w / 2, 20, RGB(40, 40, 120));
      crect(x - w / 4 - 2, y - h / 2 - 4, w / 2 + 4, 3, rim);
      fill_circle(x, y - h / 2 - 25, 5, RGB(255, 60, 60));
      break;
    case DR_WALTZ:
      crect(x - w / 5, y - h / 2 - 18, w * 2 / 5, 16, C_INK);
      crect(x - w / 3, y - h / 2 - 3, w * 2 / 3, 3, C_INK);
      fill_tri(x - 9, y + h / 2 - 4, x - 9, y + h / 2 + 6, x, y + h / 2 + 1, RGB(255, 80, 150));
      fill_tri(x + 9, y + h / 2 - 4, x + 9, y + h / 2 + 6, x, y + h / 2 + 1, RGB(255, 80, 150));
      break;
    case DR_DISCO:
      for (i = 0; i < 5; i++) {
        fill_circle(x - w / 3 + i * w / 6, y - h / 2 - 6, 7, RGB(60, 30, 20));
      }
      crect(x - w / 3, y - h / 10 - 3, w * 2 / 3, 6, C_INK);
      break;
    case DR_BOSSA:
      for (i = 0; i < 5; i++) {
        fill_circle(x + w / 3 + icos(i * 72) * 5 / 256, y - h / 2 - 4 + isin(i * 72) * 5 / 256, 4, RGB(255, 120, 180));
      }
      fill_circle(x + w / 3, y - h / 2 - 4, 3, rim);
      break;
    case DR_HIPHOP:
      fill_ellipse(x, y - h / 2 - 2, w / 2 - 2, 8, RGB(40, 160, 220));
      crect(x - w / 2 - 10, y - h / 2 - 2, 14, 4, RGB(40, 160, 220));
      break;
    case DR_TICKTOCK:
      fill_circle(x - w / 3, y - h / 2 - 8, 6, rim);
      fill_circle(x + w / 3, y - h / 2 - 8, 6, rim);
      break;
    default:
      break;
  }
  /* the sticks */
  thick_line(x - w / 2 - 2, y + h / 3, x - w / 2 - 10, y - h / 2 - (hit ? 0 : 8), 3, RGB(240, 220, 160));
  thick_line(x + w / 2 + 2, y + h / 3, x + w / 2 + 10, y - h / 2 - (hit ? 8 : 0), 3, RGB(240, 220, 160));
}

static void draw_bell(int x, int y, int s, uint16_t c, int ringing) {
  int sw = ringing ? isin((int)(now * 2)) * 4 / 256 : 0;
  fill_ellipse(x + sw, y - s / 3, s / 2, s / 2, c);
  crect(x - s / 2 + sw, y - s / 3, s + 1, s / 2, c);
  fill_ellipse(x + sw, y + s / 6, s * 2 / 3, s / 6, c);
  fill_circle(x + sw * 2, y + s / 4 + 2, s / 7 + 1, dim565(c, 150));
  fill_circle(x + sw, y - s / 3 - s / 2 - 2, 3, dim565(c, 180));
  if (ringing) {
    int i;
    for (i = 1; i <= 2; i++) {
      thick_line(x - s / 2 - 6 * i, y - s / 3, x - s / 2 - 6 * i - 4, y - s / 2, 2, C_WHITE);
      thick_line(x + s / 2 + 6 * i, y - s / 3, x + s / 2 + 6 * i + 4, y - s / 2, 2, C_WHITE);
    }
  }
}

static void draw_parrot(int x, int y, int singing) {
  fill_circle(x, y, 13, RGB(60, 200, 90));
  fill_ellipse(x - 4, y + 9, 9, 10, RGB(60, 200, 90));
  fill_tri(x - 2, y - 13, x + 6, y - 24, x + 6, y - 11, RGB(255, 80, 60));
  fill_circle(x + 4, y - 3, 3, C_WHITE);
  fill_circle(x + 5, y - 3, 1, C_EYE);
  fill_tri(x + 10, y - 2, x + 18, y + 2 + (singing ? 4 : 0), x + 10, y + 6, RGB(255, 200, 60));
  if (singing) {
    fill_tri(x + 10, y + 3, x + 16, y + 5, x + 10, y + 6, C_MOUTH);
  }
  fill_ellipse(x - 8, y + 10, 5, 9, RGB(40, 150, 220));
}

static void draw_snail(int x, int y, uint16_t c) {
  fill_ellipse(x, y + 6, 12, 4, c);
  ring(x + 2, y - 1, 8, 3, dim565(c, 170));
  fill_circle(x + 2, y - 1, 3, dim565(c, 170));
  thick_line(x - 10, y + 4, x - 12, y - 6, 2, c);
  fill_circle(x - 12, y - 7, 2, C_EYE);
}

static void draw_rabbit(int x, int y, uint16_t c) {
  fill_ellipse(x - 3, y + 3, 10, 7, c);
  fill_circle(x + 7, y - 3, 6, c);
  fill_ellipse(x + 5, y - 13, 2, 7, c);
  fill_ellipse(x + 10, y - 13, 2, 7, c);
  fill_circle(x + 9, y - 4, 1, C_EYE);
  fill_circle(x - 13, y + 1, 3, C_WHITE);
}

static void draw_sun(int x, int y, int r, int rays, uint16_t c) {
  int i;
  for (i = 0; i < rays; i++) {
    int a = i * 360 / (rays ? rays : 1) + (int)(now / 40);
    thick_line(x + icos(a) * (r + 3) / 256, y + isin(a) * (r + 3) / 256, x + icos(a) * (r + 8) / 256, y + isin(a) * (r + 8) / 256, 2, c);
  }
  fill_circle(x, y, r, c);
}

static void draw_moon(int x, int y, int r, uint16_t c, uint16_t bg) {
  fill_circle(x, y, r, c);
  fill_circle(x + r / 2, y - r / 3, r * 4 / 5, bg);
}

static void draw_cloud(int x, int y, int s, uint16_t c) {
  fill_circle(x - s, y, s * 2 / 3, c);
  fill_circle(x, y - s / 3, s, c);
  fill_circle(x + s, y, s * 2 / 3, c);
  crect(x - s, y, 2 * s, s * 2 / 3, c);
}

static void draw_speaker(int x, int y, int waves, uint16_t c) {
  int i;
  crect(x - 12, y - 6, 8, 12, c);
  fill_tri(x - 4, y - 6, x + 6, y - 14, x + 6, y + 14, c);
  fill_tri(x - 4, y + 6, x + 6, y - 14, x + 6, y + 14, c);
  for (i = 0; i < waves; i++) {
    ring(x + 6, y, 10 + i * 7, 3, c);
    crect(x - 20 - i * 7, y - 30, 26 + i * 7, 60, RGB(255, 252, 245)); /* only the right half of each ring */
  }
}

/* ---- the knob icons, for the legend and the cards */
static void icon(int what, int x, int y, int s, int v) {
  int i;
  switch (what) {
    case CARD_SPEED:
      if (P.tempo < 110) {
        draw_snail(x, y + 2, K_SPEED);
      } else {
        draw_rabbit(x, y + 2, K_SPEED);
      }
      break;
    case CARD_WOBBLE: {
      int amp = 1 + v * s / 24, px = x - s, py = y;
      for (i = -s; i <= s; i += 2) {
        int ny = y + isin(i * 360 / s + (int)(now / 3)) * amp / 256;
        thick_line(px, py, x + i, ny, 3, K_WOBBLE);
        px = x + i, py = ny;
      }
      break;
    }
    case CARD_BRIGHT:
      if (v < 3) {
        draw_moon(x, y, s / 2, K_BRIGHT, C_PANEL);
      } else {
        draw_sun(x, y, s / 3 + 1, 3 + v, K_BRIGHT);
      }
      break;
    case CARD_ECHO:
      fill_circle(x - s / 2, y, 3, K_ECHO);
      for (i = 0; i < 1 + v / 2; i++) {
        thick_line(x - s / 2 + 6 + i * s / 4, y - s / 2 + i, x - s / 2 + 6 + i * s / 4, y + s / 2 - i, 2, dim565(K_ECHO, 256 - i * 40));
      }
      break;
    case CARD_LENGTH:
      fill_circle(x - s / 2 + 2, y, 4, K_LONG);
      if (v) {
        thick_line(x - s / 2 + 2, y, x - s / 2 + 2 + v * s / 7, y, 4, K_LONG);
      }
      break;
  }
}

static void meter(int x, int y, int w, int steps, int v, uint16_t c) {
  int i, bw = w / steps;
  for (i = 0; i < steps; i++) {
    crect(x + i * bw, y, bw - 1, 4, i <= v ? c : RGB(70, 68, 85));
  }
}

/* ================================================================== the legend */

static void draw_top(void) {
  int i;
  clip_rows(0, TOP_H);
  static const int K_CARDS[4] = {CARD_WOBBLE, CARD_BRIGHT, CARD_ECHO, CARD_LENGTH};
  static const uint16_t K_COL[4] = {K_WOBBLE, K_BRIGHT, K_ECHO, K_LONG};
  int kv[4] = {P.wobble, P.bright, P.echo, P.length};
  crect(0, 0, SCREEN_W, TOP_H, C_PANEL);
  /* left: speed, friend, drummer (SELECT, PRESETS, ALGORITHM) */
  icon(CARD_SPEED, 16, 14, 14, 0);
  meter(4, 28, 28, 10, (P.tempo - 70) / 10, K_SPEED);
  draw_friend(G.friend_, 52, 16, 9, 0, 0, 0);
  draw_boom(P.drummer, 88, 18, 18, S.band, 0);
  /* right: KNOB1..4, in a row like the knobs */
  for (i = 0; i < 4; i++) {
    int x = 136 + i * 26;
    icon(K_CARDS[i], x, 13, 10, kv[i]);
    meter(x - 11, 28, 24, KNOB_STEPS, kv[i], K_COL[i]);
  }
}

/* ================================================================== the keys */

static const uint8_t WHITE_OF[NKEYS] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static int is_black(int k) {
  int pc = (KEY_NOTE(k)) % 12;
  return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

static uint16_t key_color(int k) {
  if (IS_DRUMS(G.friend_)) {
    return drum_color(KIT[FRIEND[G.friend_].kit].key[k].cls);
  }
  return note_color(KEY_NOTE(k));
}

static void draw_key(int k) {
  int black = is_black(k), w = black ? 10 : 14, h = black ? 15 : 24;
  int x = black ? (WHITE_OF[k] + 1) * 15 - 5 : WHITE_OF[k] * 15, y = black ? KEYS_Y + 1 : KEYS_Y + 15;
  int lit = key_lit(k), down = G.held[k] != 0;
  uint16_t c = key_color(k);
  if (!lit) {
    uint16_t dark = black ? RGB(30, 30, 38) : RGB(62, 62, 76);
    fill_rrect(x, y, w, h, 3, dark);
    if (!IS_DRUMS(G.friend_)) { /* which bar it borrows: a dot of that colour */
      fill_circle(x + w / 2, y + h / 2 + (black ? 0 : 4), 2, note_color(snap(KEY_NOTE(k))));
    }
  } else {
    fill_rrect(x, y, w, h, 3, black ? dim565(c, 190) : c);
  }
  if (down) {
    fill_rrect(x + 2, y + 2, w - 4, h - 4, 2, C_WHITE);
    fill_rrect(x + 3, y + 3, w - 6, h - 6, 2, lit ? c : note_color(snap(KEY_NOTE(k))));
  }
  if ((G.game && G.game_hint && k == G.invite_key) || (G.idle_invite && k == G.invite_key)) {
    if ((now / 500) & 1) {
      ring(x + w / 2, y + h / 2, (h > w ? h : w) / 2 + 2, 2, C_WHITE);
    }
  }
}

static void draw_keys(void) {
  int k;
  clip_rows(KEYS_Y, SCREEN_H);
  crect(0, KEYS_Y, SCREEN_W, SCREEN_H - KEYS_Y, RGB(18, 16, 26));
  for (k = 0; k < NKEYS; k++) {
    if (!is_black(k)) {
      draw_key(k);
    }
  }
  for (k = 0; k < NKEYS; k++) {
    if (is_black(k)) {
      draw_key(k);
    }
  }
}

/* ================================================================== the stage */

static uint16_t sky_top, sky_bottom;

static void draw_world(void) {
  int i, mood = G.asleep ? MOOD_NIGHT : P.mood; /* asleep: night falls */
  uint32_t t = now;
  if (P.magic == MAGIC_SPACE && !G.asleep) { /* the magic changes the whole world */
    sky_top = RGB(5, 5, 25), sky_bottom = RGB(30, 15, 60);
    vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
    for (i = 0; i < 24; i++) {
      int x = (int)((i * 97u + 13u) % 240u), y = STAGE_Y + (int)((i * 57u + 7u) % 160u);
      crect(x, y, 2, 2, ((t / 300 + (uint32_t)i) % 5) ? C_WHITE : RGB(150, 150, 200));
    }
    fill_circle(40, 80, 16, RGB(240, 160, 80));
    ring(40, 80, 26, 3, RGB(200, 200, 255));
    fill_circle(40, 80, 16, RGB(240, 160, 80));
    return;
  }
  if (P.magic == MAGIC_BUBBLES && !G.asleep) {
    sky_top = RGB(60, 160, 230), sky_bottom = RGB(15, 60, 140);
    vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
    for (i = 0; i < 6; i++) {
      int x = 20 + i * 40, h = 30 + (i * 13) % 30;
      thick_line(x, STAGE_Y + STAGE_H, x + isin((int)(t / 8) + i * 60) * 6 / 256, STAGE_Y + STAGE_H - h, 4, RGB(40, 170, 90));
    }
    return;
  }
  switch (mood) {
    case MOOD_RAINY:
      sky_top = RGB(90, 105, 140), sky_bottom = RGB(150, 165, 195);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      draw_cloud(50, 60, 18, RGB(200, 205, 220));
      draw_cloud(200, 54, 14, RGB(190, 195, 215));
      for (i = 0; i < 14; i++) {
        int x = (int)((i * 41u) % 240u), y = STAGE_Y + 20 + (int)(((t / 12) + (uint32_t)i * 37u) % 140u);
        crect(x, y, 2, 7, RGB(120, 170, 255));
      }
      break;
    case MOOD_SUNNY:
      sky_top = RGB(80, 190, 255), sky_bottom = RGB(255, 240, 200);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      for (i = 0; i < 6; i++) {
        ring(60, STAGE_Y + STAGE_H + 30, 110 - i * 8, 8, pc_color(i * 2));
      }
      vgrad(0, STAGE_Y + STAGE_H - 30, SCREEN_W, 30, RGB(120, 220, 90), RGB(60, 170, 60));
      draw_sun(32, 62, 12, 8, RGB(255, 220, 40));
      break;
    case MOOD_NIGHT:
      sky_top = RGB(10, 15, 55), sky_bottom = RGB(45, 45, 110);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      for (i = 0; i < 18; i++) {
        int x = (int)((i * 83u + 5u) % 240u), y = STAGE_Y + 6 + (int)((i * 29u) % 120u);
        crect(x, y, ((t / 400 + (uint32_t)i) % 4) ? 2 : 3, 2, RGB(255, 250, 200));
      }
      draw_moon(40, 66, 16, RGB(255, 245, 180), sky_top);
      break;
    case MOOD_SPOOKY:
      sky_top = RGB(45, 15, 70), sky_bottom = RGB(110, 60, 120);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      fill_circle(42, 70, 20, RGB(255, 230, 150));
      for (i = 0; i < 2; i++) { /* bats */
        int bx = (int)((t / 20 + (uint32_t)i * 120u) % 280u) - 20, by = STAGE_Y + 30 + i * 30 + isin((int)(t / 5)) * 6 / 256;
        fill_tri(bx - 10, by - 4, bx, by + 2, bx - 2, by - 2, RGB(20, 10, 30));
        fill_tri(bx + 10, by - 4, bx, by + 2, bx + 2, by - 2, RGB(20, 10, 30));
        fill_circle(bx, by, 3, RGB(20, 10, 30));
      }
      vgrad(0, STAGE_Y + STAGE_H - 22, SCREEN_W, 22, RGB(60, 30, 60), RGB(30, 15, 35));
      break;
    case MOOD_DREAMY:
      sky_top = RGB(255, 175, 215), sky_bottom = RGB(255, 230, 245);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      draw_cloud((int)((t / 50) % 300u) - 30, 66, 14, C_WHITE);
      draw_cloud((int)((t / 70 + 150u) % 300u) - 30, 150, 12, RGB(255, 245, 250));
      draw_cloud(40, 110, 10, RGB(255, 240, 250));
      break;
    case MOOD_BLUES:
      sky_top = RGB(15, 30, 90), sky_bottom = RGB(50, 80, 160);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      fill_tri(30, STAGE_Y, 70, STAGE_Y, 110, STAGE_Y + STAGE_H, RGB(40, 60, 130)); /* a spotlight */
      fill_circle(40, 70, 4, RGB(120, 160, 255));
      thick_line(44, 70, 44, 52, 2, RGB(120, 160, 255));
      break;
    case MOOD_ALL:
      sky_top = RGB(250, 240, 220), sky_bottom = RGB(235, 215, 185);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      for (i = 0; i < 12; i++) { /* every colour */
        fill_circle(12 + i * 19, STAGE_Y + 10, 5, pc_color(i));
      }
      break;
    default: /* MOOD_HAPPY */
      sky_top = RGB(110, 190, 255), sky_bottom = RGB(200, 235, 255);
      vgrad(0, STAGE_Y, SCREEN_W, STAGE_H, sky_top, sky_bottom);
      fill_ellipse(60, STAGE_Y + STAGE_H + 20, 120, 50, RGB(110, 210, 90));
      fill_ellipse(200, STAGE_Y + STAGE_H + 30, 110, 50, RGB(90, 190, 80));
      draw_sun(34, 62, 12, 8, RGB(255, 215, 40));
      draw_cloud(120, 58, 10, C_WHITE);
      break;
  }
}

static void draw_loop_strip(void) {
  int i, x0 = 8, w = 224, y = STAGE_Y + 3, h = 16;
  uint16_t len = L.len;
  if (!len) {
    return;
  }
  fill_rrect(x0 - 2, y - 2, w + 4, h + 4, 5, S.recording ? RGB(255, 70, 70) : RGB(40, 36, 60));
  crect(x0, y, w, h, RGB(25, 22, 40));
  if (S.recording) { /* the part recorded so far fills red */
    int a = S.rec_start * w / len, b = S.loop_pos * w / len;
    if (b >= a) {
      crect(x0 + a, y, b - a, h, RGB(110, 30, 40));
    } else {
      crect(x0 + a, y, w - a, h, RGB(110, 30, 40));
      crect(x0, y, b, h, RGB(110, 30, 40));
    }
  }
  for (i = 0; i < L.n; i++) {
    const loop_ev_t *e = &L.ev[i];
    int x = x0 + e->tick * w / len;
    if (e->patch == PATCH_DRUM) {
      crect(x, y + h - 4, 3, 3, drum_color(KIT[e->len % KIT_COUNT].key[e->note % NKEYS].cls));
    } else {
      int ny = y + h - 4 - CLAMP((e->note - 40) * (h - 6) / 50, 0, h - 6);
      crect(x, ny, CLAMP(e->len * w / len, 2, 30), 3, note_color(e->note));
    }
  }
  crect(x0 + S.loop_pos * w / len, y - 2, 2, h + 4, C_WHITE);
  for (i = 0; i < S.layers; i++) { /* the layers, as dots */
    fill_circle(x0 + w - 4 - i * 7, y - 6, 2, C_WHITE);
  }
}

static void draw_particles(int steps) {
  int i;
  for (i = 0; i < NP; i++) {
    part_t *p = &part[i];
    int x, y;
    if (!p->live) {
      continue;
    }
    p->x = (int16_t)(p->x + p->vx * 16 * steps);
    p->y = (int16_t)(p->y + p->vy * 16 * steps);
    p->life = (uint8_t)(p->life > steps ? p->life - steps : 0);
    if (!p->life) {
      p->live = 0;
      continue;
    }
    x = p->x / 16, y = p->y / 16;
    if (y < STAGE_Y + 2 || y > STAGE_Y + STAGE_H - 2 || x < -10 || x > 250) {
      p->live = 0;
      continue;
    }
    switch (p->kind) {
      case PK_NOTE:
      case PK_ECHO:
        fill_circle(x, y, p->r, p->c);
        fill_circle(x - p->r / 3, y - p->r / 3, p->r / 3, mix565(p->c, C_WHITE, 160));
        if (p->kind == PK_ECHO) {
          ring(x, y, p->r + 2, 1, C_WHITE);
        }
        break;
      case PK_POW: {
        int k, r = p->r + (14 - p->life);
        for (k = 0; k < 8; k++) {
          int a = k * 45;
          thick_line(x + icos(a) * r / 512, y + isin(a) * r / 512, x + icos(a) * r / 256, y + isin(a) * r / 256, 3, p->c);
        }
        break;
      }
      case PK_BUBBLE:
        ring(x, y, p->r, 1, RGB(220, 240, 255));
        break;
      case PK_Z:
        thick_line(x, y, x + 8, y, 2, C_WHITE);
        thick_line(x + 8, y, x, y + 8, 2, C_WHITE);
        thick_line(x, y + 8, x + 8, y + 8, 2, C_WHITE);
        break;
      case PK_CONFETTI:
        crect(x, y, 4, 4, p->c);
        p->vx = (int8_t)(isin((int)(now / 3) + i * 40) * 2 / 256);
        break;
      default:
        fill_circle(x, y, p->r * p->life / 18 + 1, p->c);
    }
  }
}

/* a card: what was just touched, big, with how far it's turned */
static void draw_card(void) {
  int x = 26, y = STAGE_Y + 22, w = 188, h = 112, cx = 120, cy = y + 50, i;
  uint16_t bg = RGB(255, 252, 245), c = C_INK;
  int v = 0, steps = 0;
  if (bump_card == card && now < bump_until) { /* the end of the range: a bump */
    x += isin((int)(now * 3)) * 6 / 256;
    cx = x + w / 2;
  }
  switch (card) {
    case CARD_SPEED:
      c = K_SPEED, v = (P.tempo - 70) / 10, steps = 10;
      break;
    case CARD_FRIEND:
      c = RGB(120, 120, 140);
      break;
    case CARD_DRUMMER:
      c = K_DRUM;
      break;
    case CARD_WOBBLE:
      c = K_WOBBLE, v = P.wobble, steps = KNOB_STEPS;
      break;
    case CARD_BRIGHT:
      c = K_BRIGHT, v = P.bright, steps = KNOB_STEPS;
      break;
    case CARD_ECHO:
      c = K_ECHO, v = P.echo, steps = KNOB_STEPS;
      break;
    case CARD_LENGTH:
      c = K_LONG, v = P.length, steps = KNOB_STEPS;
      break;
    case CARD_VOLUME:
      c = RGB(160, 160, 180), v = (int)(master_knob() * 7 / 1023), steps = 8;
      break;
    case CARD_OCTAVE:
      c = RGB(150, 110, 230), v = G.octave + 2, steps = 5;
      break;
    default:
      c = RGB(150, 150, 170);
  }
  fill_rrect(x - 4, y - 4, w + 8, h + 8, 16, c);
  fill_rrect(x, y, w, h, 12, bg);
  switch (card) {
    case CARD_SPEED: { /* snail .. rabbit, and a dot running at the tempo */
      int pos = x + 30 + v * (w - 60) / 9, hop = isin((int)(now * (uint32_t)P.tempo * 6u / 1000u)) * 8 / 256;
      draw_snail(x + 22, cy, K_SPEED);
      draw_rabbit(x + w - 22, cy, K_SPEED);
      thick_line(x + 40, cy + 22, x + w - 40, cy + 22, 3, RGB(220, 210, 200));
      fill_circle(pos, cy + 22 - (hop < 0 ? -hop : hop), 7, K_SPEED);
      break;
    }
    case CARD_FRIEND: { /* a carousel: who was before, who's singing, who's next */
      int prev = (G.friend_ + FR_COUNT - 1) % FR_COUNT, next = (G.friend_ + 1) % FR_COUNT;
      draw_friend(prev, x + 30, cy + 10, 14, 0, 1, 0);
      draw_friend(next, x + w - 30, cy + 10, 14, 0, 1, 0);
      fill_tri(x + 6, cy + 10, x + 13, cy + 3, x + 13, cy + 17, c);
      fill_tri(x + w - 6, cy + 10, x + w - 13, cy + 3, x + w - 13, cy + 17, c);
      draw_friend(G.friend_, cx + slide_in(60, 260), cy + 6, 32, (now / 180) & 1 ? 10 : 0, 0, 0);
      break;
    }
    case CARD_DRUMMER: { /* Boom, and the groove as dots: big = kick, middle = snare, small = the rest */
      const groove_t *g = &GROOVE[P.drummer];
      int l, s, sw = (w - 24) / g->len;
      draw_boom(P.drummer, cx, y + 44, 30, 1, (now / 250) & 1);
      for (l = 0; l < g->lanes; l++) {
        for (s = 0; s < g->len; s++) {
          if (g->bits[l] >> s & 1u) {
            int role = g->role[l], kit = P.band_kit < KIT_COUNT ? P.band_kit : g->kit;
            int r = role == ROLE_KICK ? 4 : (role == ROLE_SNARE || role == ROLE_CLAP) ? 3 : 2;
            fill_circle(x + 12 + s * sw + sw / 2, y + 74 + l * 8, r, drum_color(KIT[kit].role[role].cls));
          }
        }
      }
      break;
    }
    case CARD_WOBBLE: { /* still .. wobbly: the friend wobbles as much as the knob says */
      int k, px = x + 44, py = cy + 30, sh = isin((int)(now * 2)) * v / 128;
      thick_line(x + 10, cy, x + 34, cy, 3, K_WOBBLE);
      for (k = 0; k <= 24; k += 3) {
        thick_line(x + w - 34 + k, cy + isin(k * 45) * 6 / 256, x + w - 31 + k, cy + isin((k + 3) * 45) * 6 / 256, 3, K_WOBBLE);
      }
      draw_friend(G.friend_, cx + sh, cy - 8, 24, 0, 0, 0);
      for (k = x + 44; k <= x + w - 44; k += 4) {
        int ny = cy + 30 + isin(k * 9 + (int)(now / 2)) * (1 + v * 2) / 256;
        thick_line(px, py, k, ny, 3, K_WOBBLE);
        px = k, py = ny;
      }
      break;
    }
    case CARD_BRIGHT: /* moon .. sun: the sky in the middle as bright as the sound */
      draw_moon(x + 24, cy, 12, RGB(200, 200, 230), bg);
      draw_sun(x + w - 24, cy, 9, 8, K_BRIGHT);
      fill_circle(cx, cy + 4, 30, mix565(RGB(30, 40, 110), RGB(255, 230, 120), v * 256 / 7));
      draw_sun(cx, cy + 4, 8 + v * 2, v + 2, v > 3 ? RGB(255, 200, 30) : RGB(250, 240, 200));
      break;
    case CARD_ECHO: { /* one .. many: a dot and its echoes */
      int k, t = (int)(now / 8 % 40u);
      fill_circle(x + 22, cy, 5, K_ECHO);
      for (k = 0; k < 4; k++) {
        fill_circle(x + w - 40 + k * 8, cy, 5 - k, dim565(K_ECHO, 256 - k * 50));
      }
      fill_circle(cx, cy + 4, 8, K_ECHO);
      for (k = 0; k < v; k++) {
        int rr = 12 + k * 6 + t / 3;
        if (rr < 50) {
          ring(cx, cy + 4, rr, 2, dim565(K_ECHO, 256 - k * 28));
        }
      }
      break;
    }
    case CARD_LENGTH: /* short .. long: a note and how long it rings */
      fill_circle(x + 22, cy, 5, K_LONG);
      fill_circle(x + w - 46, cy, 5, K_LONG);
      thick_line(x + w - 46, cy, x + w - 14, cy, 4, K_LONG);
      fill_circle(cx - 40, cy + 4, 10, K_LONG);
      if (v) {
        thick_line(cx - 40, cy + 4, cx - 40 + v * 12, cy + 4, 8, mix565(K_LONG, bg, 100));
      }
      break;
    case CARD_VOLUME:
      draw_speaker(cx - 10, cy - 2, CLAMP(v / 2 + 1, 1, 4), RGB(120, 120, 150));
      break;
    case CARD_OCTAVE: /* big friend: low; small friend: high */
      for (i = 0; i < 5; i++) {
        int r = 20 - i * 3;
        draw_friend(G.friend_, x + 22 + i * 36, cy + 20 - r, r, 0, i != v, 0);
      }
      break;
    case CARD_MOOD:
      if (P.mood == MOOD_RAINY) {
        draw_cloud(cx, cy - 6, 22, RGB(150, 160, 190));
        for (i = 0; i < 5; i++) {
          crect(cx - 30 + i * 15, cy + 18 + (int)((now / 20 + (uint32_t)i * 7u) % 14u), 3, 9, RGB(80, 140, 255));
        }
      } else if (P.mood == MOOD_NIGHT) {
        draw_moon(cx, cy, 28, RGB(255, 225, 120), bg);
      } else if (P.mood == MOOD_SPOOKY) {
        draw_friend(FR_GHOST, cx, cy, 26, 6, 0, 0);
      } else if (P.mood == MOOD_DREAMY) {
        draw_cloud(cx, cy, 22, RGB(255, 180, 220));
      } else if (P.mood == MOOD_BLUES) {
        fill_circle(cx - 10, cy + 16, 10, RGB(40, 80, 200));
        thick_line(cx, cy + 16, cx, cy - 26, 4, RGB(40, 80, 200));
        thick_line(cx, cy - 26, cx + 16, cy - 16, 4, RGB(40, 80, 200));
      } else if (P.mood == MOOD_SUNNY) {
        for (i = 0; i < 6; i++) {
          ring(cx, cy + 30, 50 - i * 6, 6, pc_color(i * 2));
        }
        crect(x + 4, cy + 30, w - 8, 30, bg);
      } else if (P.mood == MOOD_ALL) {
        for (i = 0; i < 12; i++) {
          fill_rrect(x + 10 + i * 14, cy - 20, 12, 40, 3, pc_color(i));
        }
      } else {
        draw_sun(cx, cy, 22, 10, RGB(255, 200, 30));
      }
      break;
    case CARD_MAGIC:
      if (P.magic == MAGIC_ROBOT) {
        draw_friend(FR_ROBOT, cx, cy + 6, 28, 8, 0, 0);
      } else if (P.magic == MAGIC_BUBBLES) {
        for (i = 0; i < 6; i++) {
          ring(cx - 40 + i * 16, cy + 20 - (i * 9) % 40, 6 + i % 3 * 3, 2, RGB(60, 150, 230));
        }
      } else if (P.magic == MAGIC_SPACE) {
        fill_circle(cx, cy, 20, RGB(240, 160, 80));
        ring(cx, cy, 32, 4, RGB(130, 130, 220));
        fill_circle(cx, cy, 20, RGB(240, 160, 80));
      } else {
        draw_friend(G.friend_, cx, cy + 6, 28, 0, 0, 0);
      }
      break;
    case CARD_DRONE:
      draw_friend(FR_WHALE, cx, cy, 24, P.drone ? 10 : 0, !P.drone, 0);
      if (P.drone) {
        for (i = 0; i < 2; i++) {
          int px = x + 12, py = cy + 38 + i * 8;
          int k;
          for (k = x + 12; k < x + w - 12; k += 4) {
            int ny = cy + 38 + i * 8 + isin(k * 6 + (int)(now / 2) + (P.drone == DRONE_ROCK ? i * 180 : 0)) * 4 / 256;
            thick_line(px, py, k, ny, 2, note_color(P.root + i * 7));
            px = k, py = ny;
          }
        }
      }
      break;
    case CARD_SLIDE:
      thick_line(x + 20, y + 26, x + w - 20, y + h - 20, 6, RGB(255, 150, 60));
      draw_friend(G.friend_, P.slide ? x + 50 + (int)((now / 8) % 90u) : cx, P.slide ? y + 12 + (int)((now / 8) % 90u) * 7 / 12 : cy, 16, 0, 0, 0);
      break;
    case CARD_HARMONY:
      if (G.harmony) {
        draw_friend(G.friend_, cx - 46, cy + 10, 18, 8, 0, 0);
        draw_friend(G.friend_, cx + 46, cy + 10, 18, 8, 0, 0);
      }
      draw_friend(G.friend_, cx, cy, 26, G.harmony ? 10 : 0, 0, 0);
      break;
    case CARD_ARP: {
      int b = (int)((now / 120) % 4u);
      for (i = 0; i < 4; i++) {
        fill_rrect(x + 28 + i * 36, cy + 20 - i * 10, 28, 8 + i * 10, 3, pc_color(i * 2));
      }
      if (P.arp) {
        fill_circle(x + 42 + b * 36, cy + 8 - b * 10 - (int)((now / 15) % 8u), 7, C_WHITE);
        ring(x + 42 + b * 36, cy + 8 - b * 10 - (int)((now / 15) % 8u), 7, 2, C_INK);
      }
      break;
    }
    case CARD_ECHOBUDDY:
      draw_parrot(cx - 10, cy + 4, P.echo_buddy && (now / 200) & 1);
      if (!P.echo_buddy) {
        thick_line(cx - 24, cy - 24, cx + 20, cy + 24, 4, RGB(200, 200, 210));
      }
      break;
    case CARD_GAME:
      draw_bell(cx, cy + 6, 42, G.game ? RGB(170, 160, 150) : RGB(220, 220, 225), G.game);
      break;
  }
  if (steps) {
    meter(x + 20, y + h - 14, w - 40, steps, v, c);
  }
}

static void draw_stage(int steps) {
  int fx = friend_x() + slide_in(100, 320), fy = friend_y(), r = friend_r(), open = 0, closed = 0, look = -2;
  int i, hop = now < hop_until ? (int)(hop_until - now) / 30 : 0;
  clip_rows(STAGE_Y, STAGE_Y + STAGE_H);
  draw_world();
  draw_loop_strip();
  /* the drone: a hum along the ground */
  if (P.drone) {
    int px = 0, py = STAGE_Y + STAGE_H - 8, k;
    for (k = 0; k <= SCREEN_W; k += 6) {
      int ny = STAGE_Y + STAGE_H - 8 + isin(k * 4 + (int)(now / 3)) * (P.drone == DRONE_ROCK ? 5 : 3) / 256;
      thick_line(px, py, k, ny, 3, note_color(P.root));
      px = k, py = ny;
    }
  }
  /* Boom, bottom left: asleep until PLAY */
  draw_boom(P.drummer, 34, STAGE_Y + STAGE_H - 30, 34, S.band || S.preview,
            now < boom_until || ((S.band || S.preview) && now - beat_at < 120));
  /* the band: the friends in the loop */
  band_update();
  for (i = 0; i < band_n && L.n; i++) {
    int singing = now < band_sing[i];
    draw_friend(band_friend[i], band_x(i), BAND_Y - (singing ? 4 : 0), 10, singing ? 8 : 0, !S.band, 0);
  }
  /* the Echo buddy */
  if (P.echo_buddy) {
    draw_parrot(36, 92, S.echo && ((now / 150) & 1));
  }
  /* Find-the-note's bell */
  if (G.game) {
    uint16_t bc = G.game_won && now - G.game_at < 1500 ? note_color(G.game_target) : RGB(170, 160, 150);
    draw_bell(88, 104, 34, bc, now < bell_until);
  }
  /* the friend */
  if (G.asleep) {
    closed = 1;
  } else {
    int lv = S.level;
    open = CLAMP(lv / 900, 0, 16);
    closed = ((now / 100) % 45) == 0; /* a blink now and then */
    if (G.idle_invite) {
      look = 0;
    }
  }
  if (now < wake_until) { /* waking up: a stretch */
    r += isin((int)(wake_until - now) / 3) * 4 / 256;
  }
  if (G.harmony) {
    draw_friend(G.friend_, fx - r - 10, fy + r / 2, r / 2, open / 2, closed, look);
    draw_friend(G.friend_, fx + r + 10, fy + r / 2, r / 2, open / 2, closed, look);
  }
  if (P.slide) { /* roller skates */
    fill_circle(fx - r / 2, fy + r + 4, 5, RGB(255, 120, 40));
    fill_circle(fx + r / 2, fy + r + 4, 5, RGB(255, 120, 40));
  }
  draw_friend(G.friend_, fx, fy - hop + (G.asleep ? 4 : 0), r + (G.asleep ? 0 : isin((int)(now / 6)) * 1 / 256), open, closed, look);
  if (P.magic == MAGIC_ROBOT && G.friend_ != FR_ROBOT) { /* a robot helmet antenna */
    thick_line(fx, fy - r, fx, fy - r - 10, 3, RGB(160, 170, 190));
    fill_circle(fx, fy - r - 12, 4, (now / 250) & 1 ? RGB(255, 80, 80) : RGB(120, 255, 200));
  }
  if (P.arp) { /* the arpeggio's ball, bouncing on every note */
    int ph = (int)(S.ticks % 6u), b = (ph * (6 - ph)) * 2;
    fill_circle(fx, fy - r - 18 - b, 6, C_WHITE);
    ring(fx, fy - r - 18 - b, 6, 2, C_INK);
  }
  if (P.magic == MAGIC_BUBBLES && (now / 300) % 2 == 0 && (random32() & 3u) == 0) {
    spawn(PK_BUBBLE, 10 + (int)(random32() % 220), STAGE_Y + STAGE_H - 6, 0, -2, 3 + (int)(random32() % 4), 0, 80);
  }
  if (G.asleep && (random32() % 4u) == 0) {
    spawn(PK_Z, fx + r / 2, fy - r, 1, -1, 4, 0, 30);
  }
  draw_particles(steps);
  if (now < poof_until) { /* HOME: tidied up */
    for (i = 0; i < 6; i++) {
      int a = i * 60 + (int)(now / 4), d = 20 + (int)(poof_until - now) / 20;
      fill_circle(fx + icos(a) * (r + d) / 256, fy + isin(a) * (r + d) / 256, 6, RGB(255, 255, 255));
    }
  }
  if (now < sweep_until) { /* HOME again: the loop swept away */
    int sx = 240 - (int)(sweep_until - now) * 300 / 700;
    thick_line(sx, STAGE_Y + 4, sx - 30, STAGE_Y + 40, 5, RGB(190, 130, 60));
    fill_tri(sx - 30, STAGE_Y + 40, sx - 46, STAGE_Y + 56, sx - 16, STAGE_Y + 56, RGB(240, 200, 80));
  }
  if (now < saved_until) { /* SAVE: a heart to keep */
    int s = 10 + (int)(1400 - (saved_until - now)) / 60;
    fill_circle(120 - s / 2, 70, s / 2 + 1, RGB(255, 80, 130));
    fill_circle(120 + s / 2, 70, s / 2 + 1, RGB(255, 80, 130));
    fill_tri(120 - s - 1, 72, 120 + s + 1, 72, 120, 72 + s + 4, RGB(255, 80, 130));
  }
  if (card && now < card_until) {
    draw_card();
  } else {
    card = CARD_NONE;
  }
}

/* ================================================================== */

static uint32_t hash_add(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

void scene_frame(void) {
  uint32_t h;
  int k;
  now = millis();
  if (S.beat != last_beat || (S.band && now - beat_at > 2000)) {
    last_beat = S.beat;
    beat_at = now;
  }
  /* the legend: only when it changes */
  h = 2166136261u;
  h = hash_add(h, P.tempo), h = hash_add(h, G.friend_), h = hash_add(h, P.drummer), h = hash_add(h, S.band);
  h = hash_add(h, P.wobble), h = hash_add(h, P.bright), h = hash_add(h, P.echo), h = hash_add(h, P.length);
  h = hash_add(h, P.wobble ? (now / 120) : 0); /* the wobble icon wobbles */
  if (h != top_hash) {
    top_hash = h;
    draw_top();
  }
  /* the keys */
  h = 2166136261u;
  for (k = 0; k < NKEYS; k++) {
    h = hash_add(h, (uint32_t)G.held[k] << 1 | (uint32_t)key_lit(k));
  }
  h = hash_add(h, P.mood), h = hash_add(h, P.root), h = hash_add(h, G.friend_);
  h = hash_add(h, (uint32_t)((G.game && G.game_hint) || G.idle_invite) * (1u + (now / 500) % 2u) + (uint32_t)G.invite_key * 7u);
  if (h != keys_hash) {
    keys_hash = h;
    draw_keys();
  }
  /* the stage: once the last frame is out */
  if (screen_pending() == 0 && now - last_stage >= (G.asleep ? 250u : 40u)) {
    int steps = (int)((now - last_stage) / 40u);
    last_stage = now;
    draw_stage(CLAMP(steps, 1, 4));
  }
}

void scene_bell(void) { bell_until = now + 900; }
void scene_wake(void) { wake_until = now + 1200; }
void scene_beat(void) { beat_at = now; }
