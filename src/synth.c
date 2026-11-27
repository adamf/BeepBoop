/* SPDX-License-Identifier: MIT */
/* BeepBoop: the sound, and everything that keeps time. Runs in audio(): integers only, no waiting, no flash writes.
 *
 *   voices   12 notes at once: recordings (4-bit ADPCM, pitched and looped), FM with one or two modulators, organ,
 *            squarish chip, pad, flute, theremin, formant voices, plucked strings, a detuned lead
 *   drums    8 at once: recordings, or synthesised models (acoustic, 808, chip, kitchen metal, space noises); a kit gives
 *            each key and each groove role one
 *   time     a clock at 24 ticks a beat: the band (Boom's groove and the loop), the arpeggio, the rocking drone
 *   loop     layers recorded from the keys; the oldest falls off when a fifth comes
 *   echo     the Echo buddy: listens to a phrase, sings it back (every other time, as an answer that goes home)
 *   effects  echo (ping-pong), robot, bubbles (auto-wah), space (reverb); a gentle treble roll-off and a limiter
 *            at the grown-up's volume ceiling, so no pile of notes is ever louder than that */
#include "bb.h"
#include "samples.h"
#include "tables.h"

params_t P;
status_t S;
loop_t L;

/* ---- the rings. Commands: note-ons are dropped first when it fills, so note-offs and stops always get through */
#define CMD_RING 256u
#define CMD_ROOM_FOR_ONS 192u
static cmd_t cmd_ring[CMD_RING];
static volatile uint32_t cmd_w, cmd_r;

void cmd_send(uint8_t cmd, uint8_t tag, uint8_t note, uint8_t patch, uint8_t flags, uint16_t gate_ms) {
  cmd_t *c;
  uint32_t pending = cmd_w - cmd_r;
  if (pending >= CMD_RING || ((cmd == C_NOTE_ON || cmd == C_DRUM) && pending >= CMD_ROOM_FOR_ONS)) {
    return; /* full: drop (never block the panel) */
  }
  c = &cmd_ring[cmd_w % CMD_RING];
  c->cmd = cmd, c->tag = tag, c->note = note, c->patch = patch, c->flags = flags, c->vel = 100, c->gate_ms = gate_ms;
  BARRIER();
  cmd_w++;
}

#define VIS_RING 64u
static vis_t vis_ring[VIS_RING];
static volatile uint32_t vis_w, vis_r;

static void vis_post(uint8_t ev, uint8_t a, uint8_t b, uint8_t c) {
  vis_t *v;
  if (vis_w - vis_r >= VIS_RING) {
    return;
  }
  v = &vis_ring[vis_w % VIS_RING];
  v->ev = ev, v->a = a, v->b = b, v->c = c;
  BARRIER();
  vis_w++;
}

int vis_read(vis_t *v) {
  if (vis_r == vis_w) {
    return 0;
  }
  *v = vis_ring[vis_r % VIS_RING];
  BARRIER();
  vis_r++;
  return 1;
}

/* ---- helpers */
static uint32_t rnd_state = 0x2545F491u;
static inline uint32_t rnd(void) {
  rnd_state ^= rnd_state << 13;
  rnd_state ^= rnd_state >> 17;
  rnd_state ^= rnd_state << 5;
  return rnd_state;
}
static inline int32_t sat16(int32_t v) { return v > 32767 ? 32767 : v < -32767 ? -32767 : v; }
static inline int32_t tri(uint32_t ph) { return (int32_t)(((ph >> 31) ? ~ph : ph) >> 15) - 32768; }
static uint32_t pitch_inc(int32_t q6) { /* 1/64 semitone -> phase step */
  if (q6 < 0) {
    q6 = 0;
  }
  if (q6 > 127 * 64) {
    q6 = 127 * 64;
  }
  return (uint32_t)(((uint64_t)note_inc(q6 >> 6) * PITCH_FRAC[q6 & 63]) >> 16);
}
#define HZ(f) ((uint32_t)(f) * 97392u) /* Hz -> phase step at 44.1 kHz */
#define LFO_STEP 8570470u              /* 5.5 Hz vibrato, per control step (16 samples) */

/* ---- recordings: 4-bit IMA ADPCM, decoded as they play, pitched by stepping through them (linear interpolation),
 * looped where they sustain (the decoder's state at the loop start is stored with the sample) */
static const uint16_t ADPCM_STEP[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,    31,    34,    37,
    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,
    230,   253,   279,   307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,   1060,  1166,
    1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
    7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t ADPCM_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

typedef struct {
  const sample_t *s;
  const uint8_t *b;
  uint32_t dpos, frac, step; /* the next sample to decode; Q16 position between s0 and s1; Q16 step */
  int32_t pred, s0, s1;
  uint8_t idx, done;
} splay_t;

static int32_t sp_decode(splay_t *p) {
  const sample_t *s = p->s;
  uint32_t i = p->dpos, nib, step, diff;
  if (i >= s->loop_end) {
    if (s->loop_start == 0xFFFFFFFFu) {
      p->done = 1;
      return 0;
    }
    i = s->loop_start; /* round again, from the stored state */
    p->pred = s->loop_pred;
    p->idx = s->loop_idx;
  }
  nib = (uint32_t)(p->b[i >> 1] >> ((i & 1u) << 2)) & 15u;
  step = ADPCM_STEP[p->idx];
  diff = step >> 3;
  if (nib & 4u) {
    diff += step;
  }
  if (nib & 2u) {
    diff += step >> 1;
  }
  if (nib & 1u) {
    diff += step >> 2;
  }
  p->pred += (nib & 8u) ? -(int32_t)diff : (int32_t)diff;
  p->pred = p->pred > 32767 ? 32767 : p->pred < -32768 ? -32768 : p->pred;
  {
    int idx = (int)p->idx + ADPCM_IDX[nib & 7u];
    p->idx = (uint8_t)(idx < 0 ? 0 : idx > 88 ? 88 : idx);
  }
  p->dpos = i + 1u;
  return p->pred;
}

static uint32_t sp_step(const sample_t *s, int32_t q6) { /* sounding at q6 (1/64 semitone): the Q16 step */
  int32_t d = q6 - (int32_t)s->root * 64, oct, rem;
  uint64_t st;
  oct = d >= 0 ? d / 768 : -((-d + 767) / 768);
  rem = d - oct * 768;
  st = ((uint64_t)((uint32_t)(((uint64_t)SEMI_Q16[rem >> 6] * PITCH_FRAC[rem & 63]) >> 16)) * s->rate_q16) >> 16;
  oct = CLAMP(oct, -8, 4);
  st = oct >= 0 ? st << oct : st >> -oct;
  return st > 0x60000u ? 0x60000u : st < 1u ? 1u : (uint32_t)st; /* at most 6 samples a sample */
}

static const sample_t *sp_zone(int set, int note) { /* the recording made nearest the note */
  const sample_set_t *ss = &SAMPLE_SET[(unsigned)set % SS_COUNT];
  int i, best = ss->first, bd = 999;
  for (i = ss->first; i < ss->first + ss->count; i++) {
    int d = note - SAMPLE[i].root;
    d = d < 0 ? -d : d;
    if (d < bd) {
      bd = d, best = i;
    }
  }
  return &SAMPLE[best];
}

static void sp_start(splay_t *p, const sample_t *s, uint32_t step) {
  p->s = s;
  p->b = (const uint8_t *)SAMPLE_WORDS + s->offset;
  p->dpos = 0, p->frac = 0, p->step = step, p->done = 0;
  p->pred = s->first, p->idx = 0;
  p->s0 = sp_decode(p);
  p->s1 = sp_decode(p);
}

static inline int32_t sp_next(splay_t *p) {
  p->frac += p->step;
  while (p->frac >= 65536u && !p->done) {
    p->frac -= 65536u;
    p->s0 = p->s1;
    p->s1 = sp_decode(p);
  }
  return p->s0 + (((p->s1 - p->s0) * (int32_t)((p->frac & 65535u) >> 1)) >> 15);
}

/* ---- patches: how each friend sounds */
enum { A_NONE, A_FM, A_FM3, A_ORGAN, A_SQUARE, A_DUAL, A_PAD, A_FLUTE, A_PLUCK, A_THEREMIN, A_FORMANT, A_SAMPLE };
typedef struct {
  uint8_t alg, ratio2, ratio3; /* FM: modulators' ratios to the carrier, x2 */
  uint16_t index, index2;      /* FM: peak modulation (326 is about 1 radian); kept low: no shrill treble */
  uint8_t idx_sus, idx_t, idx2_t; /* what's left of the first (of 255) and how fast both go (time indices) */
  uint8_t att, dec, rel, sus;     /* time indices (tables.h T_MS); sustain of 255 */
  uint8_t cutoff, vib, gain, glide; /* low-pass 0..31; own vibrato (1/64 semitone); level of 255; own glide */
  uint8_t x; /* A_SAMPLE: the recording (SS_*); A_FORMANT: the vowel; A_PLUCK: how long the string rings */
} patch_t;

#define SMPC(set, rel_, gain_, cut_) .alg = A_SAMPLE, .x = SS_##set, .dec = 31, .rel = rel_, .sus = 255, .cutoff = cut_, .gain = gain_
#define SMP(set, rel_, gain_) SMPC(set, rel_, gain_, 28)
static const patch_t PATCH[PATCH_COUNT] = {
    [FR_KITTY] = {.alg = A_FM, .ratio2 = 8, .index = 300, .idx_t = 22, .dec = 25, .rel = 21, .cutoff = 27, .gain = 215},
    [FR_PENGUIN] = {SMP(PIANO, 16, 225)},
    [FR_FOX] = {.alg = A_FM3, .ratio2 = 2, .index = 200, .idx_sus = 30, .idx_t = 20, .ratio3 = 28, .index2 = 240, .idx2_t = 9,
                .dec = 25, .rel = 16, .cutoff = 25, .gain = 225}, /* electric piano: a body and a tine */
    [FR_OWL] = {SMPC(HARPSI, 12, 225, 25)},
    [FR_FROG] = {SMP(MARIMBA, 18, 225)},
    [FR_TURTLE] = {SMP(XYLO, 16, 225)},
    [FR_MOUSE] = {SMP(GLOCK, 20, 225)},
    [FR_SEAL] = {SMP(VIBES, 20, 225)},
    [FR_HEDGEHOG] = {SMP(KALIMBA, 18, 225)},
    [FR_DEER] = {SMP(CHIMES, 21, 225)},
    [FR_JELLYFISH] = {SMP(GLASS, 20, 225), .att = 14},
    [FR_UNICORN] = {.alg = A_FM3, .ratio2 = 7, .index = 260, .idx_sus = 60, .idx_t = 24, .ratio3 = 18, .index2 = 150,
                    .idx2_t = 18, .att = 6, .dec = 26, .rel = 22, .sus = 60, .cutoff = 27, .vib = 6, .gain = 190}, /* sparkles */
    [FR_BUNNY] = {.alg = A_PLUCK, .x = 80, .att = 0, .dec = 27, .rel = 15, .cutoff = 22, .gain = 255}, /* guitar */
    [FR_GIRAFFE] = {SMP(HARP, 20, 225)},
    [FR_BEE] = {SMP(STRINGS, 17, 255), .att = 5},
    [FR_SPIDER] = {SMP(PIZZ, 14, 225)},
    [FR_HORSE] = {.alg = A_PLUCK, .x = 10, .att = 0, .dec = 25, .rel = 13, .cutoff = 25, .gain = 240}, /* banjo */
    [FR_BIRD] = {SMP(FLUTE, 14, 225), .att = 3},
    [FR_DUCK] = {SMP(CLARINET, 13, 225), .att = 2},
    [FR_CHICK] = {SMP(OCARINA, 13, 225), .att = 2},
    [FR_PIG] = {SMP(HARMONICA, 12, 225), .att = 2},
    [FR_COOLCAT] = {SMP(SAX, 13, 225), .att = 2},
    [FR_LION] = {SMP(TRUMPET, 13, 225), .att = 2},
    [FR_BEAR] = {.alg = A_FM, .ratio2 = 2, .index = 360, .idx_sus = 110, .idx_t = 19, .att = 8, .dec = 20, .rel = 14, .sus = 200,
                 .cutoff = 18, .gain = 235}, /* tuba */
    [FR_ELEPHANT] = {.alg = A_ORGAN, .att = 3, .dec = 10, .rel = 11, .sus = 255, .cutoff = 25, .gain = 150},
    [FR_SHEEP] = {.alg = A_FORMANT, .x = 0, .att = 13, .dec = 22, .rel = 18, .sus = 230, .cutoff = 22, .vib = 14, .gain = 230},
    [FR_COW] = {.alg = A_FORMANT, .x = 1, .att = 12, .dec = 22, .rel = 18, .sus = 230, .cutoff = 20, .vib = 10, .gain = 240},
    [FR_ROBOT] = {.alg = A_SQUARE, .att = 1, .dec = 22, .rel = 10, .sus = 160, .cutoff = 20, .gain = 175},
    [FR_GHOST] = {.alg = A_THEREMIN, .att = 13, .dec = 20, .rel = 19, .sus = 230, .cutoff = 22, .vib = 18, .gain = 200, .glide = 17},
    [FR_WHALE] = {.alg = A_PAD, .att = 14, .dec = 24, .rel = 22, .sus = 210, .cutoff = 16, .gain = 230},
    [FR_DINO] = {.alg = A_FM, .ratio2 = 1, .index = 400, .idx_sus = 150, .idx_t = 18, .att = 3, .dec = 21, .rel = 13, .sus = 180,
                 .cutoff = 17, .gain = 240}, /* growl: the modulator an octave under */
    [FR_DRAGON] = {.alg = A_DUAL, .att = 1, .dec = 22, .rel = 14, .sus = 200, .cutoff = 23, .vib = 6, .gain = 165},
    [PATCH_HUM] = {.alg = A_PAD, .att = 22, .dec = 24, .rel = 22, .sus = 230, .cutoff = 13, .gain = 150},
    [PATCH_BELL] = {.alg = A_FM, .ratio2 = 2, .index = 140, .idx_sus = 20, .idx_t = 21, .dec = 25, .rel = 20, .cutoff = 26, .gain = 225},
    [PATCH_CHIRP] = {.alg = A_FM, .ratio2 = 4, .index = 120, .idx_t = 15, .att = 1, .dec = 17, .rel = 12, .cutoff = 24, .gain = 110},
};

/* the vowels: two formants each, as SVF_F indices (tables.h) */
static const uint8_t VOWEL[3][2] = {{16, 20}, {8, 17}, {7, 26}}; /* "aah", "ooh", "eeh" */

/* ---- voices */
#define NV 12
#define KS_MAX 1100 /* the lowest string, ~40 Hz */
enum { V_FREE, V_ATTACK, V_DECAY, V_RELEASE };
typedef struct {
  uint8_t state, tag, patch, flags;
  uint16_t gate_ticks; /* > 0: let go after this many ticks */
  uint32_t gate_smp;   /* > 0: let go after this many samples */
  uint32_t age;
  int32_t pitch, target, glide_step; /* 1/64 semitone */
  uint32_t ph, ph2, ph3, inc, inc2, inc3, lfo;
  int32_t env, env_prev, idx_env, idx, idx2_env, idx2, lp, breath;
  int32_t f1l, f1b, f2l, f2b; /* the formants' filters */
  uint16_t lpa;
  uint8_t sub, note;
  uint16_t ks_len, ks_pos;
  splay_t sp;
} voice_t;
static voice_t voice[NV];
static int16_t ks_buf[NV][KS_MAX] POOL;
static uint32_t voice_age;
static int slide_v = -1;       /* the voice Slide is gliding */
static int32_t slide_from = -1; /* the last note played (1/64 semitone): Slide scoops from it */

static int length_shift(int t, int amount) { return CLAMP(t + ((int)P.length - 4) * amount, 0, 31); }

static void voice_ctrl(voice_t *v) {
  const patch_t *p = &PATCH[v->patch];
  int32_t vib, pm;
  int c;
  if (v->pitch != v->target) { /* glide */
    int32_t d = v->target - v->pitch;
    if (d > v->glide_step) {
      v->pitch += v->glide_step;
    } else if (d < -v->glide_step) {
      v->pitch -= v->glide_step;
    } else {
      v->pitch = v->target;
    }
  }
  vib = p->vib + P.wobble * 7; /* Wobble: up to two thirds of a semitone */
  v->lfo += LFO_STEP;
  pm = v->pitch + ((sine(v->lfo) * vib) >> 15);
  if (p->alg == A_SAMPLE) {
    v->sp.step = sp_step(v->sp.s, pm);
  } else {
    v->inc = pitch_inc(pm);
    v->inc2 = (uint32_t)(((uint64_t)v->inc * p->ratio2) >> 1);
    v->inc3 = (uint32_t)(((uint64_t)v->inc * p->ratio3) >> 1);
  }
  if (p->alg == A_PLUCK && v->ks_len) { /* the string's length follows the pitch: it can slide and wobble */
    uint32_t len = v->inc ? 0xFFFFFFFFu / v->inc : KS_MAX;
    len = len > KS_MAX - 1 ? KS_MAX - 1 : len < 4 ? 4 : len;
    if (len > v->ks_len) {
      int16_t *b = ks_buf[v - voice];
      uint32_t i;
      for (i = v->ks_len; i < len; i++) {
        b[i] = b[v->ks_len - 1u];
      }
    }
    v->ks_len = (uint16_t)len;
    if (v->ks_pos >= v->ks_len) {
      v->ks_pos = 0;
    }
  }
  v->env_prev = v->env;
  switch (v->state) {
    case V_ATTACK:
      v->env += (int32_t)ATT_INC[p->att];
      if (v->env >= (1 << 24)) {
        v->env = 1 << 24;
        v->state = V_DECAY;
      }
      break;
    case V_DECAY: {
      int32_t sus = (int32_t)p->sus << 16;
      v->env = sus + (int32_t)(((int64_t)(v->env - sus) * ENV_COEF[length_shift(p->dec, 2)]) >> 16);
      break;
    }
    case V_RELEASE:
      v->env = (int32_t)(((int64_t)v->env * ENV_COEF[length_shift(p->rel, 2)]) >> 16);
      if (v->env < (1 << 10)) {
        v->state = V_FREE;
        v->env = 0;
        if (slide_v == (int)(v - voice)) {
          slide_v = -1;
        }
      }
      break;
    default:
      break;
  }
  {
    int32_t s = (int32_t)p->idx_sus << 8;
    v->idx_env = s + (int32_t)(((int64_t)(v->idx_env - s) * ENV_COEF[p->idx_t]) >> 16);
    v->idx = ((p->index * v->idx_env) >> 16) * (4 + P.bright) >> 3; /* Bright opens it a little */
    if (v->idx > 760) {
      v->idx = 760;
    }
    v->idx2_env = (int32_t)(((int64_t)v->idx2_env * ENV_COEF[p->idx2_t]) >> 16);
    v->idx2 = ((p->index2 * v->idx2_env) >> 16) * (4 + P.bright) >> 3;
    if (v->idx2 > 500) {
      v->idx2 = 500;
    }
  }
  c = p->cutoff + ((int)P.bright - 4) * (p->alg == A_SAMPLE ? 3 : 2) + ((int)v->note - 60) / 12; /* (recordings: wider) */
  v->lpa = LP_COEF[CLAMP(c, 0, 31)];
  if (v->breath > 0) {
    v->breath -= v->breath >> 5;
  }
}

static inline int32_t clip3(int32_t s) { /* a sine pushed into a soft square */
  s *= 3;
  return s > 26000 ? 26000 : s < -26000 ? -26000 : s;
}

static inline int32_t voice_osc(voice_t *v, const patch_t *p) {
  int32_t s;
  switch (p->alg) {
    case A_FM: {
      int32_t m = sine(v->ph2);
      s = sine(v->ph + ((uint32_t)(m * v->idx) << 6));
      v->ph2 += v->inc2;
      break;
    }
    case A_FM3: { /* two modulators: a body and a bright, quick one (a tine, a sparkle) */
      int32_t m = sine(v->ph2) * v->idx + sine(v->ph3) * v->idx2;
      s = sine(v->ph + ((uint32_t)m << 6));
      v->ph2 += v->inc2, v->ph3 += v->inc3;
      break;
    }
    case A_ORGAN:
      s = (sine(v->ph) * 9 + sine(v->ph << 1) * 5 + sine(v->ph * 3u) * 3) >> 4;
      break;
    case A_SQUARE:
      s = clip3(sine(v->ph));
      break;
    case A_DUAL: /* two soft squares, a few cents apart: a big lead */
      s = (clip3(sine(v->ph)) + clip3(sine(v->ph2))) >> 1;
      v->ph2 += v->inc + (v->inc >> 8);
      break;
    case A_PAD:
      s = (tri(v->ph) + tri(v->ph2)) >> 1;
      v->ph2 += v->inc + (v->inc >> 9); /* a few cents apart: the slow beating of a pad */
      break;
    case A_FLUTE:
      s = ((sine(v->ph) * 7) >> 3) + (sine(v->ph << 1) >> 3) + (((int32_t)rnd() >> 17) * (v->breath >> 8) >> 10);
      break;
    case A_THEREMIN:
      s = ((sine(v->ph) * 7) >> 3) + (sine(v->ph * 3u) >> 4);
      break;
    case A_FORMANT: { /* a buzz through two resonances: a voice singing a vowel */
      int32_t x = ((int32_t)(v->ph >> 16) - 32768) >> 2, f, h;
      const uint8_t *fm = VOWEL[p->x % 3u];
      f = SVF_F[fm[0]];
      v->f1l += (int32_t)(((int64_t)f * v->f1b) >> 15);
      h = x - v->f1l - (v->f1b >> 3);
      v->f1b += (int32_t)(((int64_t)f * h) >> 15);
      f = SVF_F[fm[1]];
      v->f2l += (int32_t)(((int64_t)f * v->f2b) >> 15);
      h = x - v->f2l - (v->f2b >> 3);
      v->f2b += (int32_t)(((int64_t)f * h) >> 15);
      v->f1b = CLAMP(v->f1b, -200000, 200000), v->f2b = CLAMP(v->f2b, -200000, 200000);
      v->f1l = CLAMP(v->f1l, -200000, 200000), v->f2l = CLAMP(v->f2l, -200000, 200000);
      s = v->f1b + (v->f2b >> 1);
      s = s > 30000 ? 30000 : s < -30000 ? -30000 : s;
      break;
    }
    case A_PLUCK: {
      int16_t *b = ks_buf[v - voice];
      uint32_t i = v->ks_pos, j = i + 1u < v->ks_len ? i + 1u : 0u;
      int32_t damp = 32520 + (int32_t)p->x + (int32_t)P.length * 22; /* Long: the string rings longer */
      if (damp > 32740) {
        damp = 32740; /* (below 32768: the string must lose a little every time round) */
      }
      s = b[i];
      b[i] = (int16_t)((((int32_t)b[i] + b[j]) * damp) >> 16);
      v->ks_pos = (uint16_t)j;
      return s;
    }
    case A_SAMPLE:
      return sp_next(&v->sp);
    default:
      s = 0;
  }
  v->ph += v->inc;
  return s;
}

static void render_voices(int32_t *mix, uint32_t n) {
  int k;
  for (k = 0; k < NV; k++) {
    voice_t *v = &voice[k];
    const patch_t *p = &PATCH[v->patch];
    uint32_t i;
    if (v->state == V_FREE) {
      continue;
    }
    for (i = 0; i < n; i++) {
      int32_t s, amp;
      if ((v->sub & 15u) == 0) {
        voice_ctrl(v);
        if (v->state == V_FREE) {
          break;
        }
      }
      amp = v->env_prev + ((v->env - v->env_prev) >> 4) * (int32_t)(v->sub & 15u);
      v->sub++;
      s = voice_osc(v, p);
      if (v->sp.done && p->alg == A_SAMPLE) { /* a recording that has played out */
        v->state = V_FREE;
        break;
      }
      s = (s * (amp >> 9)) >> 15;
      v->lp += ((s - v->lp) * v->lpa) >> 15;
      mix[i] += (v->lp * p->gain) >> 9;
    }
  }
}

static int voice_alloc(void) {
  int k, best = -1;
  uint32_t oldest = 0xFFFFFFFFu;
  for (k = 0; k < NV; k++) {
    if (voice[k].state == V_FREE) {
      return k;
    }
  }
  for (k = 0; k < NV; k++) { /* the oldest let-go note, then the oldest of all (never the drone if avoidable) */
    if (voice[k].state == V_RELEASE && voice[k].age < oldest) {
      oldest = voice[k].age, best = k;
    }
  }
  if (best >= 0) {
    return best;
  }
  for (k = 0; k < NV; k++) {
    if (voice[k].tag != TAG_DRONE && voice[k].age < oldest) {
      oldest = voice[k].age, best = k;
    }
  }
  return best >= 0 ? best : 0;
}

static void ks_pluck(voice_t *v, const patch_t *p) {
  int16_t *b = ks_buf[v - voice];
  uint32_t len = v->inc ? 0xFFFFFFFFu / v->inc : KS_MAX;
  int32_t lp = 0, a = 2500 + (int32_t)P.bright * 1800 + ((int32_t)p->cutoff - 22) * 1500, i;
  if (len > KS_MAX - 1) {
    len = KS_MAX - 1;
  }
  if (len < 4) {
    len = 4;
  }
  a = CLAMP(a, 1500, 30000);
  for (i = 0; i < (int32_t)len; i++) { /* a burst of noise, as bright as Bright (and the string) says */
    lp += ((((int32_t)rnd() >> 17) - lp) * a) >> 15;
    b[i] = (int16_t)sat16(lp * 4);
  }
  v->ks_len = (uint16_t)len;
  v->ks_pos = 0;
}

static int sustains(const patch_t *p) { /* a note that holds while the key is held (Slide glides only those) */
  if (p->alg == A_PLUCK || !p->sus) {
    return 0;
  }
  return p->alg != A_SAMPLE || sp_zone(p->x, 60)->loop_start != 0xFFFFFFFFu;
}

static void voice_on(uint8_t tag, uint8_t note, uint8_t patch, uint8_t flags, uint16_t gate_ticks, uint32_t gate_smp) {
  voice_t *v;
  const patch_t *p;
  int k;
  if (patch >= PATCH_COUNT || PATCH[patch].alg == A_NONE) {
    return;
  }
  p = &PATCH[patch];
  if ((flags & F_PRIMARY) && (flags & F_LIVE) && P.slide && slide_v >= 0 && voice[slide_v].state != V_FREE &&
      voice[slide_v].patch == patch && sustains(p)) { /* Slide: the last note glides to this one */
    v = &voice[slide_v];
    v->target = note * 64;
    v->glide_step = 1 + (v->target > v->pitch ? v->target - v->pitch : v->pitch - v->target) / 300; /* ~110 ms */
    v->tag = tag, v->note = note, v->gate_ticks = gate_ticks, v->gate_smp = gate_smp;
    if (v->state == V_RELEASE) {
      v->state = V_ATTACK;
    }
    return;
  }
  k = voice_alloc();
  v = &voice[k];
  memset(v, 0, sizeof *v);
  v->state = V_ATTACK;
  v->tag = tag, v->patch = patch, v->flags = flags, v->note = note;
  v->gate_ticks = gate_ticks, v->gate_smp = gate_smp;
  v->age = ++voice_age;
  v->pitch = v->target = note * 64;
  v->glide_step = 64;
  if (flags & (F_CHIRP_UP | F_CHIRP_DN)) {
    v->pitch = (note + ((flags & F_CHIRP_UP) ? -7 : 7)) * 64;
    v->glide_step = 18;
  } else if (p->glide && slide_v >= 0 && voice[slide_v].patch == patch && voice[slide_v].state != V_FREE) {
    v->pitch = voice[slide_v].pitch; /* the ghost always swoops from its last note */
    v->glide_step = 1 + (v->target > v->pitch ? v->target - v->pitch : v->pitch - v->target) / 160;
  } else if ((flags & F_PRIMARY) && (flags & F_LIVE) && P.slide && slide_from >= 0) {
    v->pitch = slide_from; /* Slide on a struck or plucked sound: a quick scoop from the last note into this one */
    v->glide_step = 1 + (v->target > v->pitch ? v->target - v->pitch : v->pitch - v->target) / 110;
  }
  if ((flags & F_PRIMARY) && (flags & F_LIVE)) {
    slide_from = note * 64;
  }
  v->idx_env = 65536;
  v->idx2_env = 65536;
  v->breath = p->alg == A_FLUTE ? 1 << 16 : 0;
  v->lfo = rnd();
  v->ph2 = (p->alg == A_PAD || p->alg == A_DUAL) ? rnd() : 0;
  v->inc = pitch_inc(v->pitch);
  if (p->alg == A_PLUCK) {
    ks_pluck(v, p);
  } else if (p->alg == A_SAMPLE) {
    const sample_t *s = sp_zone(p->x, note);
    sp_start(&v->sp, s, sp_step(s, v->pitch));
  }
  if ((flags & F_LIVE) && (flags & F_PRIMARY)) {
    slide_v = k;
  }
}

static void voice_off(uint8_t tag) {
  int k;
  for (k = 0; k < NV; k++) {
    if (voice[k].state != V_FREE && voice[k].state != V_RELEASE && voice[k].tag == tag) {
      voice[k].state = V_RELEASE;
    }
  }
}

static int voices_tick(void) { /* gates counted in clock ticks (the loop, the arpeggio, the rocking drone) */
  int k, left = 0;
  for (k = 0; k < NV; k++) {
    voice_t *v = &voice[k];
    if (v->state != V_FREE && v->state != V_RELEASE && v->gate_ticks) {
      if (--v->gate_ticks == 0) {
        v->state = V_RELEASE;
      } else {
        left++;
      }
    }
  }
  return left;
}

static int gates_waiting(void) {
  int k;
  for (k = 0; k < NV; k++) {
    if (voice[k].state != V_FREE && voice[k].state != V_RELEASE && voice[k].gate_ticks) {
      return 1;
    }
  }
  return 0;
}

static void voices_block(uint32_t frames) { /* gates counted in samples */
  int k;
  for (k = 0; k < NV; k++) {
    voice_t *v = &voice[k];
    if (v->state != V_FREE && v->state != V_RELEASE && v->gate_smp) {
      v->gate_smp = v->gate_smp > frames ? v->gate_smp - frames : 0;
      if (!v->gate_smp) {
        v->state = V_RELEASE;
      }
    }
  }
}

/* ---- drums */
#define ND 8
typedef struct {
  uint8_t on, type;
  uint8_t param, n;
  uint32_t ph, ph2, inc, inc2, inc_end, pcoef;
  uint32_t ph6[6]; /* the 808's six squares */
  int32_t amp, amp2; /* Q30 */
  uint32_t acoef, acoef2;
  uint32_t t, age, lfsr;
  int32_t lp, lp2, lp3, vel;
  int32_t base, bend, mod, lpd, choke; /* the knobs on drums: pitch (OCT), Slide's pew, all of it (Q16); Bright; Long */
  uint32_t lfo, base_step;             /* Wobble's; a recording's own step */
  splay_t sp;
} drum_t;
static int32_t drum_lpa; /* Bright, for drums: a low-pass, this block */

static int32_t semis_mul(int semis) { /* 2^(semis/12) - 1, Q16 */
  int oct = semis >= 0 ? semis / 12 : -((-semis + 11) / 12), r = semis - oct * 12;
  uint32_t m = SEMI_Q16[r];
  m = oct >= 0 ? m << CLAMP(oct, 0, 3) : m >> CLAMP(-oct, 0, 3);
  return (int32_t)m - 65536;
}
static drum_t drum[ND];
static uint32_t drum_age;
static const uint16_t HAT808_HZ[6] = {205, 304, 370, 523, 540, 800};

static void drum_play(const dsnd_t *ds, int vel, int semis, int slide) {
  drum_t *d = 0;
  uint32_t oldest = 0xFFFFFFFFu;
  int k, pitch = ds->param, type = ds->type;
  for (k = 0; k < ND; k++) {
    if (!drum[k].on) {
      d = &drum[k];
      break;
    }
    if (drum[k].age < oldest) {
      oldest = drum[k].age, d = &drum[k];
    }
  }
  memset(d, 0, sizeof *d);
  d->on = 1, d->type = (uint8_t)type, d->age = ++drum_age, d->vel = vel, d->param = (uint8_t)pitch;
  d->amp = d->amp2 = 1 << 30;
  d->acoef = d->acoef2 = SMP_COEF[16];
  d->choke = 1 << 30;
  d->bend = slide ? 32640 : 0; /* Slide: each hit starts a fifth up and drops (pew) */
  d->lfo = rnd();
  semis = CLAMP(semis, -24, 24);
  if (type & DRUM_SAMPLE) { /* a recording, up or down some semitones */
    const sample_t *s = sp_zone(type & 0x7F, 60);
    d->base_step = sp_step(s, (s->root + ds->semis + semis) * 64);
    sp_start(&d->sp, s, d->base_step);
    d->acoef = d->acoef2 = 1u << 30;
    return;
  }
  d->base = semis_mul(semis);
  d->mod = d->base + d->bend;
  switch (type) {
    case DRUM_KICK:
      d->inc = HZ(150 + pitch * 12), d->inc_end = HZ(46 + pitch * 2), d->pcoef = SMP_COEF[8];
      d->acoef = SMP_COEF[19 - pitch / 4], d->acoef2 = SMP_COEF[2];
      break;
    case DRUM_TOM:
      d->inc = HZ(95 + pitch * 14), d->inc_end = d->inc - d->inc / 4, d->pcoef = SMP_COEF[12];
      d->acoef = SMP_COEF[19], d->acoef2 = SMP_COEF[3];
      break;
    case DRUM_CONGA:
      d->inc = HZ(210 + pitch * 20), d->inc_end = d->inc - d->inc / 8, d->pcoef = SMP_COEF[9];
      d->acoef = SMP_COEF[17], d->acoef2 = SMP_COEF[2];
      break;
    case DRUM_SNARE:
      d->inc = HZ(185 + pitch * 10), d->inc_end = d->inc - d->inc / 6, d->pcoef = SMP_COEF[10];
      d->acoef = SMP_COEF[13], d->acoef2 = SMP_COEF[17 - pitch / 4];
      break;
    case DRUM_RIM:
      d->inc = HZ(1700), d->acoef = SMP_COEF[6], d->acoef2 = SMP_COEF[5];
      break;
    case DRUM_CLAP:
      d->acoef = SMP_COEF[17], d->acoef2 = SMP_COEF[7 + pitch / 4];
      d->amp = 0;
      break;
    case DRUM_HAT:
      d->acoef = SMP_COEF[10 - pitch / 4];
      break;
    case DRUM_HATO:
      d->acoef = SMP_COEF[19];
      break;
    case DRUM_SHAKER:
      d->acoef = SMP_COEF[14 + pitch / 6], d->amp2 = 0;
      break;
    case DRUM_TAMB:
      d->acoef = SMP_COEF[18], d->inc = HZ(23);
      break;
    case DRUM_COWBELL:
      d->inc = HZ(560 + pitch * 30), d->inc2 = HZ(845 + pitch * 45), d->acoef = SMP_COEF[17], d->acoef2 = SMP_COEF[11];
      break;
    case DRUM_WOOD:
      d->inc = HZ(600 + pitch * 110), d->inc_end = d->inc - d->inc / 10, d->pcoef = SMP_COEF[8], d->acoef = SMP_COEF[10];
      break;
    case DRUM_BELL:
      d->inc = HZ(2300 + pitch * 220), d->inc2 = (uint32_t)(((uint64_t)d->inc * 181u) >> 6), d->acoef = SMP_COEF[24];
      d->acoef2 = SMP_COEF[16];
      break;
    case DRUM_CRASH:
      d->acoef = SMP_COEF[27], d->acoef2 = SMP_COEF[16];
      break;
    case DRUM_808KICK: /* a long, round boom */
      d->inc = HZ(80 + pitch * 4), d->inc_end = HZ(44 + pitch * 2), d->pcoef = SMP_COEF[14];
      d->acoef = SMP_COEF[24 - pitch / 3], d->acoef2 = SMP_COEF[2];
      break;
    case DRUM_808SNARE:
      d->inc = HZ(180 + pitch * 8), d->inc2 = HZ(330 + pitch * 14), d->acoef = SMP_COEF[13], d->acoef2 = SMP_COEF[16];
      break;
    case DRUM_METALHAT:
      for (k = 0; k < 6; k++) {
        d->ph6[k] = rnd();
      }
      d->acoef = SMP_COEF[9 + pitch * 10 / 12];
      break;
    case DRUM_CHIPNOISE:
      d->lfsr = 0x4001u, d->n = (uint8_t)(1 + (15 - CLAMP(pitch, 0, 15)) / 2), d->acoef = SMP_COEF[12 + (pitch < 8 ? 2 : 0)];
      break;
    case DRUM_CHIPTONE:
      d->inc = HZ(150 + pitch * 45), d->inc_end = d->inc / 4, d->pcoef = SMP_COEF[pitch > 15 ? 14 : 9],
      d->acoef = SMP_COEF[pitch > 15 ? 16 : 14];
      break;
    case DRUM_POT: /* FM metal: a big pot low, a cup high */
      d->inc = HZ(110 + pitch * 48), d->inc2 = (uint32_t)(((uint64_t)d->inc * 181u) >> 7), d->acoef = SMP_COEF[22 - pitch / 3],
      d->acoef2 = SMP_COEF[15];
      break;
    case DRUM_GLASS: {
      uint32_t f = (uint32_t)(((uint64_t)HZ(1300) * SEMI_Q16[pitch % 12]) >> 16) << (pitch / 12);
      d->inc = f, d->inc2 = f + HZ(3), d->acoef = SMP_COEF[22];
      break;
    }
    case DRUM_ZAP: /* a laser: down, fast */
      d->inc = HZ(2400 - pitch * 120), d->inc_end = HZ(70), d->pcoef = SMP_COEF[12], d->acoef = SMP_COEF[15];
      break;
    case DRUM_BOING: /* a spring: a wobble that settles */
      d->inc_end = HZ(170 + pitch * 25), d->inc2 = HZ(9), d->acoef = SMP_COEF[19], d->acoef2 = SMP_COEF[18];
      break;
    case DRUM_POP: /* a bubble popping: up, fast */
      d->inc = HZ(300), d->inc_end = HZ(1400 + pitch * 100), d->pcoef = SMP_COEF[8], d->acoef = SMP_COEF[9];
      break;
    case DRUM_WHOOSH:
      d->acoef = SMP_COEF[17 + pitch / 6], d->amp2 = 0;
      break;
    case DRUM_BUBBLES:
      d->inc = HZ(350 + pitch * 40), d->inc_end = HZ(950 + pitch * 60), d->pcoef = SMP_COEF[10], d->acoef = SMP_COEF[19];
      break;
    default:
      d->on = 0;
  }
}

static void render_drums(int32_t *mix, uint32_t n) {
  int k;
  for (k = 0; k < ND; k++) {
    drum_t *d = &drum[k];
    uint32_t i;
    if (!d->on) {
      continue;
    }
    for (i = 0; i < n; i++, d->t++) {
      int32_t s = 0, nz = (int32_t)rnd() >> 17, a = d->amp >> 15, a2 = d->amp2 >> 15, hp, m;
      if ((d->t & 15u) == 0) { /* the knobs, every 16 samples: Wobble, Slide's pew, Long */
        int32_t wob = (sine(d->lfo) * ((int32_t)P.wobble * 1100)) >> 15;
        d->lfo += LFO_STEP + (LFO_STEP >> 2);
        d->bend = (int32_t)(((int64_t)d->bend * ENV_COEF[15]) >> 16);
        d->mod = d->base + d->bend + wob;
        if (d->type & DRUM_SAMPLE) {
          d->sp.step = d->base_step + (uint32_t)(int32_t)(((int64_t)d->base_step * (d->bend + wob)) >> 16);
        }
        if (P.length < 4) { /* Long, turned down: the drums choked short */
          d->choke = (int32_t)(((int64_t)d->choke * ENV_COEF[13 + 2 * P.length]) >> 16);
        }
      }
      m = d->mod;
#define STEP(x) ((x) + (uint32_t)(int32_t)(((int64_t)(int32_t)(x) * m) >> 16))
      if (d->type & DRUM_SAMPLE) {
        s = sp_next(&d->sp);
        if (d->sp.done) {
          d->on = 0;
          break;
        }
        goto out;
      }
      d->lp += (nz - d->lp) >> 2; /* noise above ~5 kHz: hp */
      hp = nz - d->lp;
      switch (d->type) {
        case DRUM_KICK:
        case DRUM_TOM:
        case DRUM_CONGA:
        case DRUM_WOOD:
        case DRUM_808KICK:
        case DRUM_ZAP:
        case DRUM_POP:
          d->inc = d->inc_end + (uint32_t)(((int64_t)((int32_t)(d->inc - d->inc_end)) * d->pcoef) >> 30);
          s = (sine(d->ph) * a) >> 15;
          if (d->type != DRUM_ZAP && d->type != DRUM_POP) {
            s += (nz * a2) >> 18; /* the beater's click, soft */
          }
          d->ph += STEP(d->inc);
          break;
        case DRUM_SNARE:
          d->inc = d->inc_end + (uint32_t)(((uint64_t)(d->inc - d->inc_end) * d->pcoef) >> 30);
          d->lp2 += ((nz - d->lp) - d->lp2) >> 1; /* the snares: noise from ~5 to ~9 kHz, and some lower */
          s = ((sine(d->ph) * a) >> 15) + ((d->lp2 * a2) >> 15) + ((d->lp * a2) >> 17);
          d->ph += STEP(d->inc);
          break;
        case DRUM_808SNARE:
          d->lp2 += ((nz - d->lp) - d->lp2) >> 1;
          s = ((sine(d->ph) * a) >> 16) + ((sine(d->ph2) * a) >> 17) + ((d->lp2 * a2) >> 15);
          d->ph += STEP(d->inc), d->ph2 += STEP(d->inc2);
          break;
        case DRUM_RIM:
          s = ((sine(d->ph) * a) >> 15) + ((hp * a2) >> 15);
          d->ph += STEP(d->inc);
          break;
        case DRUM_CLAP:
          if (d->t == 441u || d->t == 882u) { /* three hands, then the room */
            d->amp2 = 1 << 30;
          }
          if (d->t == 1323u) {
            d->amp = 1 << 29;
          }
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * ((a + a2) >> 1)) >> 13;
          break;
        case DRUM_HAT:
        case DRUM_HATO: /* the noise above ~5 kHz, rounded off above ~9: shimmer, not fizz */
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * a) >> 14;
          break;
        case DRUM_METALHAT: { /* six squares, high-passed: metal */
          int32_t m = 0, j;
          for (j = 0; j < 6; j++) {
            m += (d->ph6[j] >> 31) ? 2600 : -2600;
            d->ph6[j] += STEP(HZ(HAT808_HZ[j]) * 2u);
          }
          d->lp2 += (m - d->lp2) >> 2;
          d->lp3 += ((m - d->lp2) - d->lp3) >> 1;
          s = (d->lp3 * a) >> 14;
          break;
        }
        case DRUM_SHAKER:
          if (d->t < 700u) {
            a = (int32_t)(d->t * 46u); /* it swells: a shake, not a hit */
            d->amp = 1 << 30;
          }
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * a) >> 15;
          break;
        case DRUM_TAMB:
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * a) >> 15;
          s = (s * (24000 + (sine(d->ph) >> 2))) >> 15;
          d->ph += STEP(d->inc);
          break;
        case DRUM_COWBELL: {
          int32_t q = sine(d->ph) * 2, r = sine(d->ph2) * 2;
          q = CLAMP(q, -20000, 20000), r = CLAMP(r, -20000, 20000);
          d->lp2 += (((q + r) >> 1) - d->lp2) >> 1;
          s = (d->lp2 * ((a + a2) >> 1)) >> 15;
          d->ph += STEP(d->inc), d->ph2 += STEP(d->inc2);
          break;
        }
        case DRUM_BELL:
          s = (sine(d->ph + ((uint32_t)(sine(d->ph2) * (a2 >> 6)) << 4)) * a) >> 16;
          d->ph += STEP(d->inc), d->ph2 += STEP(d->inc2);
          break;
        case DRUM_POT: /* clang */
          s = (sine(d->ph + ((uint32_t)(sine(d->ph2) * (a2 >> 5)) << 4)) * a) >> 16;
          d->ph += STEP(d->inc), d->ph2 += STEP(d->inc2);
          break;
        case DRUM_GLASS:
          s = ((sine(d->ph) + sine(d->ph2)) * (a >> 1)) >> 16;
          d->ph += STEP(d->inc), d->ph2 += STEP(d->inc2);
          break;
        case DRUM_CRASH:
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * ((a >> 1) + (a2 >> 1))) >> 15;
          break;
        case DRUM_CHIPNOISE: /* a 15-bit shift register, slowed down, 4-bit loud: a game console's noise */
          if (d->t % d->n == 0) {
            uint32_t bit = (d->lfsr ^ (d->lfsr >> 1)) & 1u;
            d->lfsr = (d->lfsr >> 1) | (bit << 14);
          }
          s = ((d->lfsr & 1u) ? 1 : -1) * ((a >> 11) << 11);
          break;
        case DRUM_CHIPTONE:
          d->inc = d->inc_end + (uint32_t)(((uint64_t)(d->inc - d->inc_end) * d->pcoef) >> 30);
          s = ((d->ph >> 31) ? 1 : -1) * ((a >> 11) << 11);
          d->ph += STEP(d->inc);
          break;
        case DRUM_BOING: { /* boooiiing */
          int32_t wob = (sine(d->ph2) * (a2 >> 1)) >> 15; /* +-16383, settling as a2 fades */
          uint32_t inc = d->inc_end + (uint32_t)(int32_t)(((int64_t)(int32_t)d->inc_end * wob) >> 16);
          s = (sine(d->ph) * a) >> 15;
          d->ph += STEP(inc), d->ph2 += d->inc2;
          break;
        }
        case DRUM_WHOOSH: { /* noise through a filter sweeping up, swelling and fading */
          int32_t f = SVF_F[CLAMP(4 + (int)(d->t / 900u), 0, 31)], h;
          if (d->t < 6000u) {
            a = (int32_t)(d->t * 5u);
            d->amp = 1 << 30;
          }
          d->lp2 += (int32_t)(((int64_t)f * d->lp3) >> 15);
          h = nz - d->lp2 - (d->lp3 >> 1);
          d->lp3 += (int32_t)(((int64_t)f * h) >> 15);
          d->lp3 = CLAMP(d->lp3, -60000, 60000), d->lp2 = CLAMP(d->lp2, -60000, 60000);
          s = (d->lp3 * a) >> 15;
          break;
        }
        case DRUM_BUBBLES: /* blub, blub, blub */
          if (d->t % 3300u == 0) {
            d->inc = d->inc_end / 3u;
          }
          d->inc = d->inc_end + (uint32_t)(((int64_t)((int32_t)(d->inc - d->inc_end)) * d->pcoef) >> 30);
          s = (sine(d->ph) * a) >> 16;
          d->ph += STEP(d->inc);
          if (d->t > 13200u) {
            d->amp = (d->amp >> 1) + (d->amp >> 2);
          }
          break;
      }
      if (P.length <= 4 || d->t % (uint32_t)(P.length - 3) == 0) { /* Long, turned up: they ring on */
        d->amp = (int32_t)(((int64_t)d->amp * d->acoef) >> 30);
        d->amp2 = (int32_t)(((int64_t)d->amp2 * d->acoef2) >> 30);
      }
    out:
      s = CLAMP(s, -60000, 60000);
      if (P.length < 4) {
        s = (int32_t)(((int64_t)s * (d->choke >> 15)) >> 15);
      }
      d->lpd += (int32_t)(((int64_t)(s - d->lpd) * drum_lpa) >> 15); /* Bright: darker or brighter drums */
      mix[i] += (d->lpd * d->vel) >> 8;
      if (d->type & DRUM_SAMPLE) {
        continue;
      }
      if (d->t > 2000u && d->amp < (1 << 18) && d->amp2 < (1 << 18) && (d->type != DRUM_CLAP || d->t > 1400u) &&
          (d->type != DRUM_WHOOSH || d->t > 6000u)) {
        d->on = 0;
        break;
      }
      if (d->t > 200000u) {
        d->on = 0;
        break;
      }
    }
  }
}
#undef STEP

/* ---- effects */
#define DL 32768u
static int16_t dl_l[DL] POOL, dl_r[DL] POOL;
static uint32_t dl_w;
static int32_t dl_damp_l, dl_damp_r, dl_len, dl_len_target;

#define NCOMB 4
#define NAP 2
static const uint16_t COMB_LEN[NCOMB] = {1557, 1617, 1491, 1422};
static const uint16_t AP_LEN[NAP] = {556, 441};
static int16_t comb_buf[1557 + 1617 + 1491 + 1422] POOL;
static int16_t ap_buf[556 + 441] POOL;
static uint16_t comb_i[NCOMB], ap_i[NAP];
static int32_t comb_f[NCOMB];
static int32_t space_mix; /* fades in and out, Q15 */

static int32_t crush_hold;
static uint32_t crush_n;
static int32_t svf_low, svf_band;
static uint32_t wah_lfo;
static int32_t tone_l, tone_r;
static int32_t lim_env, lim_gain = 32768;

static int32_t reverb(int32_t in) {
  int32_t out = 0, k, off = 0;
  for (k = 0; k < NCOMB; k++) {
    int16_t *b = comb_buf + off;
    int32_t y = b[comb_i[k]];
    comb_f[k] = (y * 19660 + comb_f[k] * 13107) >> 15; /* damping */
    b[comb_i[k]] = (int16_t)sat16(in + ((comb_f[k] * 27525) >> 15));
    if (++comb_i[k] >= COMB_LEN[k]) {
      comb_i[k] = 0;
    }
    out += y;
    off += COMB_LEN[k];
  }
  out >>= 2;
  off = 0;
  for (k = 0; k < NAP; k++) {
    int16_t *b = ap_buf + off;
    int32_t y = b[ap_i[k]];
    b[ap_i[k]] = (int16_t)sat16(out + (y >> 1));
    out = y - out;
    if (++ap_i[k] >= AP_LEN[k]) {
      ap_i[k] = 0;
    }
    off += AP_LEN[k];
  }
  return sat16(out);
}

static void effects(const int32_t *mix, int32_t *out, uint32_t frames) {
  uint32_t i, c;
  int32_t fb = P.echo * 3100, wet = P.echo * 3300; /* Echo: up to ~0.66 feedback, ~0.7 mix */
  int32_t thr = (int32_t)((32767u * P.vol_cap) >> 12), peak = 0;
  uint8_t magic = P.magic;
  dl_len_target = (int32_t)(((44100u * 45u) / (P.tempo ? P.tempo : 100u))); /* a dotted eighth: 3/4 of a beat */
  if (dl_len_target > (int32_t)DL - 2) {
    dl_len_target = DL - 2;
  }
  if (!dl_len) {
    dl_len = dl_len_target;
  }
  for (c = 0; c < frames; c += 16u) { /* in chunks of 16: the limiter sees each chunk before it goes out */
    int32_t l[16], r[16], pk = 0, g;
    uint32_t n = frames - c < 16u ? frames - c : 16u;
    if (dl_len != dl_len_target) { /* a new tempo: the echo slides there, no click */
      dl_len += dl_len_target > dl_len ? 1 : -1;
    }
    for (i = 0; i < n; i++) {
      int32_t x = mix[c + i], rl, rr;
      if (magic == MAGIC_ROBOT) { /* fewer, coarser samples: a robot voice */
        if ((crush_n++ & 3u) == 0) {
          crush_hold = x & ~0x7FF;
        }
        x = crush_hold;
      } else if (magic == MAGIC_BUBBLES) { /* a resonant filter sweeping up and down: underwater */
        int32_t f = SVF_F[4 + ((sine(wah_lfo) + 32768) * 17 >> 16)], hi; /* sweeping ~190 Hz .. 2 kHz */
        wah_lfo += 140000u;
        x = CLAMP(x, -60000, 60000);
        svf_low += (int32_t)(((int64_t)f * svf_band) >> 15);
        hi = x - svf_low - (int32_t)(((int64_t)svf_band * 11000) >> 15);
        svf_band += (int32_t)(((int64_t)f * hi) >> 15);
        svf_band = CLAMP(svf_band, -90000, 90000);
        svf_low = CLAMP(svf_low, -90000, 90000);
        x = svf_low + svf_band;
      }
      rl = dl_l[(dl_w - (uint32_t)dl_len) & (DL - 1u)];
      rr = dl_r[(dl_w - (uint32_t)dl_len) & (DL - 1u)];
      dl_damp_l += (rl - dl_damp_l) >> 1; /* each echo a little darker */
      dl_damp_r += (rr - dl_damp_r) >> 1;
      dl_l[dl_w & (DL - 1u)] = (int16_t)sat16((x >> 1) + ((dl_damp_r * fb) >> 15)); /* ping */
      dl_r[dl_w & (DL - 1u)] = (int16_t)sat16((dl_damp_l * fb) >> 15);              /* pong */
      dl_w++;
      l[i] = x + ((rl * wet) >> 14);
      r[i] = x + ((rr * wet) >> 14);
      if (magic == MAGIC_SPACE || space_mix) { /* space: a big room */
        int32_t rv;
        space_mix += magic == MAGIC_SPACE ? (space_mix < 32767 ? 4 : 0) : -4;
        if (space_mix < 0) {
          space_mix = 0;
        }
        rv = (reverb(x >> 1) * space_mix) >> 14;
        l[i] += rv;
        r[i] += rv;
      }
      tone_l += (int32_t)(((int64_t)(l[i] - tone_l) * LP_COEF[27]) >> 15); /* gentle on small ears: ~8 kHz roll-off */
      tone_r += (int32_t)(((int64_t)(r[i] - tone_r) * LP_COEF[27]) >> 15);
      l[i] = tone_l, r[i] = tone_r;
      if ((l[i] < 0 ? -l[i] : l[i]) > pk) {
        pk = l[i] < 0 ? -l[i] : l[i];
      }
      if ((r[i] < 0 ? -r[i] : r[i]) > pk) {
        pk = r[i] < 0 ? -r[i] : r[i];
      }
    }
    /* the limiter: never above the ceiling, however many notes */
    lim_env = pk > lim_env ? pk : lim_env - (lim_env >> 7);
    g = lim_env > thr ? (thr << 15) / lim_env : 32768; /* (thr < 2^15: no 64-bit division) */
    if (g < lim_gain) {
      lim_gain = g; /* down at once */
    } else {
      lim_gain += (g - lim_gain) >> 4; /* up gently */
    }
    for (i = 0; i < n; i++) {
      int32_t vl = (int32_t)(((int64_t)l[i] * lim_gain) >> 15), vr = (int32_t)(((int64_t)r[i] * lim_gain) >> 15);
      vl = CLAMP(vl, -thr, thr);
      vr = CLAMP(vr, -thr, thr);
      out[2u * (c + i)] += vl;
      out[2u * (c + i) + 1u] += vr;
      if (vl > peak) {
        peak = vl;
      }
    }
  }
  S.level = (uint16_t)(peak > S.level ? peak : S.level - (S.level >> 3));
}

/* ---- time */
static uint32_t clk_acc, abs_tick, now_smp;
static uint8_t band, rec, nlayers, next_layer, layer_id[LOOP_LAYERS];
static uint32_t rec_begin;
static uint8_t starts; /* notes started this tick: at most a voice-full (a pile of loop notes on one sixteenth) */

/* the arpeggio: what's held, low to high */
#define ARP_MAX 16
static struct {
  uint8_t note, patch, tag, kit; /* a drum: patch PATCH_DRUM, note the key */
  int8_t semis;
} arp_held[ARP_MAX];
static uint8_t arp_n, arp_i;

/* the drone */
static uint8_t drone_cur, drone_root, drone_beat;

/* the Echo buddy */
#define ECHO_MAX 12
static struct {
  uint32_t t, len;
  uint8_t note, patch, kit;
  int8_t semis;
} echo_ph[ECHO_MAX];
static uint8_t echo_n, echo_state, echo_count, echo_i;
static uint64_t echo_held; /* the keys (tags 0..63) still down from the phrase */
static uint32_t echo_t0, echo_last_off, echo_play_t0;

static uint32_t now_tick(void) { return abs_tick ? abs_tick - 1u + (clk_acc >> 31) : 0u; }

/* drums a little later: Friends on a drum friend (a flam) */
#define DQ 8
static struct {
  uint32_t due;
  uint8_t on, kit, key;
  int8_t semis;
} dq[DQ];
static uint8_t preview; /* a bar of the groove with the band stopped */

static void drum_later(uint8_t kit, uint8_t key, int8_t semis, uint16_t ms) {
  int k;
  for (k = 0; k < DQ; k++) {
    if (!dq[k].on) {
      dq[k].on = 1, dq[k].kit = kit, dq[k].key = key, dq[k].semis = semis;
      dq[k].due = now_smp + (uint32_t)ms * 441u / 10u;
      return;
    }
  }
}

static const dsnd_t *kit_key(int kit, int key) { return &KIT[(unsigned)kit % KIT_COUNT].key[(unsigned)key % NKEYS]; }

static void loop_reset_born(void) {
  int i;
  for (i = 0; i < L.n; i++) {
    L.ev[i].born = (uint32_t)(0u - (uint32_t)L.len);
  }
}

static void loop_drop_layer(uint8_t layer) {
  int i, j = 0;
  for (i = 0; i < L.n; i++) {
    if (L.ev[i].layer != layer) {
      L.ev[j++] = L.ev[i];
    }
  }
  L.n = (uint16_t)j;
}

static void rec_close(uint8_t tag_plus1, uint32_t t) {
  int i;
  for (i = 0; i < L.n; i++) {
    if (L.ev[i].open && (!tag_plus1 || L.ev[i].open == tag_plus1)) {
      uint32_t len = t - L.ev[i].born;
      if (L.ev[i].patch != PATCH_DRUM) {
        L.ev[i].len = (uint8_t)CLAMP(len, 2u, 240u);
      }
      L.ev[i].open = 0;
    }
  }
}

static int rec_add_at(uint32_t t, uint8_t note, uint8_t patch, uint8_t len_or_kit, uint8_t tag) {
  uint32_t q;
  int32_t tq;
  loop_ev_t *e;
  if (!rec || L.n >= LOOP_MAX || !L.len) {
    return 0;
  }
  q = (t + 3u) / 6u * 6u; /* the nearest sixteenth */
  tq = (int32_t)t + (P.quantize == 2 ? (int32_t)(q - t) : P.quantize == 1 ? ((int32_t)(q - t)) / 2 : 0);
  e = &L.ev[L.n];
  e->tick = (uint16_t)((uint32_t)tq % L.len);
  e->note = note, e->patch = patch, e->len = patch == PATCH_DRUM ? len_or_kit : (len_or_kit ? len_or_kit : 2);
  e->layer = layer_id[nlayers % LOOP_LAYERS];
  e->open = patch == PATCH_DRUM ? 0 : (uint8_t)(tag + 1u);
  e->born = t;
  L.n++;
  S.loop_gen++;
  return 1;
}

static int rec_add(uint8_t note, uint8_t patch, uint8_t len_or_kit, uint8_t tag) {
  return rec_add_at(now_tick(), note, patch, len_or_kit, tag);
}

static void rec_finish(void) {
  if (!rec) {
    return;
  }
  rec_close(0, now_tick());
  rec = 0;
  nlayers++;
  S.recording = 0;
  S.layers = nlayers;
  S.loop_gen++;
  vis_post(V_REC_DONE, 0, 0, 0);
}

static void band_start(void);
static void on_tick(void);

static void rec_start(void) {
  uint8_t meter = GROOVE[P.drummer % DR_COUNT].meter;
  if (rec) {
    return;
  }
  if (!L.len || !L.n) {
    L.len = (uint16_t)(P.loop_bars * meter * 24u);
    L.n = 0;
    nlayers = 0;
  }
  if (nlayers >= LOOP_LAYERS) { /* the oldest layer falls off */
    int i;
    loop_drop_layer(layer_id[0]);
    for (i = 0; i + 1 < LOOP_LAYERS; i++) { /* (overlapping: not memcpy) */
      layer_id[i] = layer_id[i + 1];
    }
    nlayers--;
  }
  layer_id[nlayers] = next_layer++;
  rec = 1;
  S.recording = 1;
  if (!band) {
    rec_begin = 0; /* (before the downbeat below: it checks how long we've been recording) */
    band_start();  /* recording starts the band: something to keep time with */
  } else {
    rec_begin = now_tick();
  }
  S.rec_start = (uint16_t)(rec_begin % L.len);
  S.loop_gen++;
}

static void band_start(void) {
  if (band) {
    return;
  }
  band = 1;
  S.band = 1;
  preview = 0;
  S.preview = 0;
  abs_tick = 0;
  clk_acc = 0;
  loop_reset_born();
  on_tick(); /* the downbeat, now */
}

static void band_stop(void) {
  rec_finish();
  band = 0;
  S.band = 0;
  voice_off(TAG_LOOP);
}

static void fire_note(uint8_t tag, uint8_t note, uint8_t patch, uint16_t gate_ticks, uint8_t src) {
  if (starts >= NV) {
    return;
  }
  starts++;
  voice_on(tag, note, patch, 0, gate_ticks, 0);
  vis_post(V_NOTE, note, patch, src);
}

static void fire_drum(const dsnd_t *ds, int vel, uint8_t src, uint8_t kit, int semis) {
  if (starts >= NV) {
    return;
  }
  starts++;
  drum_play(ds, vel, semis, 0);
  if (src != V_SRC_OTHER) {
    vis_post(V_DRUM, ds->cls, kit, src);
  }
}

static void arp_add(uint8_t note, uint8_t patch, uint8_t tag, uint8_t kit, int8_t semis) {
  int i, j;
  if (arp_n >= ARP_MAX) {
    return;
  }
  for (i = 0; i < arp_n; i++) {
    if (arp_held[i].note == note) {
      return;
    }
  }
  for (i = 0; i < arp_n && arp_held[i].note < note; i++) {
  }
  for (j = arp_n; j > i; j--) {
    arp_held[j] = arp_held[j - 1];
  }
  arp_held[i].note = note, arp_held[i].patch = patch, arp_held[i].tag = tag, arp_held[i].kit = kit;
  arp_held[i].semis = semis;
  arp_n++;
}

static void arp_remove(uint8_t tag) {
  int i, j = 0;
  for (i = 0; i < arp_n; i++) {
    if (arp_held[i].tag != tag) {
      arp_held[j++] = arp_held[i];
    }
  }
  arp_n = (uint8_t)j;
}

static void on_tick(void) {
  uint32_t t = abs_tick;
  starts = 0;
  voices_tick();
  if (preview && !band) { /* the preview bar: just the groove, once */
    const groove_t *g = &GROOVE[P.drummer % DR_COUNT];
    const kit_t *kit = &KIT[(P.band_kit < KIT_COUNT ? P.band_kit : g->kit) % KIT_COUNT];
    uint32_t ph = t % 6u, st = t / 6u;
    int l, odd = (int)(st & 1u);
    if ((ph == 0 && (!odd || !g->swing)) || (g->swing && ph == g->swing && odd)) {
      st %= g->len;
      for (l = 0; l < g->lanes; l++) {
        if (g->bits[l] >> st & 1u) {
          fire_drum(&kit->role[g->role[l] % ROLE_COUNT], g->vel[l], V_SRC_OTHER, 0xFF, 0);
        }
      }
    }
    if (t % 24u == 0) {
      S.beat = (uint8_t)(t / 24u % g->meter);
      S.beats = g->meter;
    }
    if (t + 1u >= (uint32_t)g->len * 6u) {
      preview = 0;
      S.preview = 0;
    }
  }
  if (band) {
    const groove_t *g = &GROOVE[P.drummer % DR_COUNT];
    const kit_t *kit = &KIT[(P.band_kit < KIT_COUNT ? P.band_kit : g->kit) % KIT_COUNT]; /* a drum friend's, or the groove's */
    uint32_t bar = (uint32_t)g->meter * 24u;
    int l;
    { /* Boom's groove: a sixteenth every 6 ticks; with swing the odd ones lean late */
      uint32_t ph = t % 6u, s = t / 6u;
      int odd = (int)(s & 1u);
      if ((ph == 0 && (!odd || !g->swing)) || (g->swing && ph == g->swing && odd)) {
        s %= g->len;
        for (l = 0; l < g->lanes; l++) {
          if (g->bits[l] >> s & 1u) {
            fire_drum(&kit->role[g->role[l] % ROLE_COUNT], g->vel[l], V_SRC_OTHER, 0xFF, 0);
          }
        }
      }
    }
    if (t % 24u == 0) {
      vis_post(V_BEAT, (uint8_t)((t % bar) / 24u), g->meter, 0);
      S.beat = (uint8_t)((t % bar) / 24u);
      S.beats = g->meter;
    }
    if (L.len && L.n) { /* the loop */
      uint32_t pos = t % L.len;
      int i;
      for (i = 0; i < L.n; i++) {
        loop_ev_t *e = &L.ev[i];
        if (e->tick == pos && !e->open && t - e->born >= L.len / 2u) {
          if (e->patch == PATCH_DRUM) {
            fire_drum(kit_key(e->len, e->note), 100, V_SRC_LOOP, e->len, (int8_t)e->pad);
          } else {
            fire_note(TAG_LOOP, e->note, e->patch, e->len ? e->len : 2, V_SRC_LOOP);
          }
        }
      }
      S.loop_pos = (uint16_t)pos;
    }
    if (rec && t - rec_begin >= L.len) {
      rec_finish();
    }
  }
  if (P.arp && arp_n && t % 6u == 0) { /* the arpeggio: a sixteenth each, up; one note bounces octaves */
    int i = arp_i % arp_n;
    uint8_t note = arp_held[i].note;
    if (arp_held[i].patch == PATCH_DRUM) { /* a held drum: a roll */
      fire_drum(kit_key(arp_held[i].kit, note), (arp_i & 3u) ? 80 : 110, V_SRC_ARP, arp_held[i].kit, arp_held[i].semis);
      if (rec_add_at(t, note, PATCH_DRUM, arp_held[i].kit, 0)) {
        L.ev[L.n - 1].pad = (uint8_t)arp_held[i].semis;
      }
    } else {
      if (arp_n == 1 && (arp_i & 1u)) {
        note = (uint8_t)(note + 12);
      }
      fire_note(TAG_ARP, note, arp_held[i].patch, 4, V_SRC_ARP);
      if (rec_add_at(t, note, arp_held[i].patch, 4, TAG_ARP)) { /* (at this tick: the clock has just moved on) */
        L.ev[L.n - 1].open = 0;
      }
    }
    arp_i++;
  }
  if (P.drone == DRONE_ROCK && t % 24u == 0) { /* the rocking drone: root, fifth, root, fifth */
    uint8_t n = (uint8_t)(drone_root + ((drone_beat++ & 1u) ? 7 : 0));
    fire_note(TAG_DRONE, n, FR_BEAR, 18, V_SRC_DRONE);
  }
  abs_tick++;
  S.ticks = abs_tick;
}

static void drone_update(void) {
  uint8_t root = (uint8_t)(48 + P.root % 12); /* C3: an octave under the middle of the keys */
  if (P.drone == drone_cur && root == drone_root) {
    return;
  }
  voice_off(TAG_DRONE);
  drone_cur = P.drone;
  drone_root = root;
  if (drone_cur == DRONE_HUM) { /* the bordun: root and fifth, no third */
    voice_on(TAG_DRONE, root, PATCH_HUM, 0, 0, 0);
    voice_on(TAG_DRONE, (uint8_t)(root + 7), PATCH_HUM, 0, 0, 0);
    vis_post(V_NOTE, root, PATCH_HUM, V_SRC_DRONE);
  }
}

/* ---- the Echo buddy */
static void echo_reset(void) {
  voice_off(TAG_ECHO);
  echo_n = echo_state = echo_i = 0;
  S.echo = 0;
}

static void echo_capture_on(uint8_t tag, uint8_t note, uint8_t patch, uint8_t kit, int8_t semis) {
  if (!P.echo_buddy || P.arp) {
    return;
  }
  if (echo_state) { /* the child plays while the buddy sings: the buddy stops and listens */
    echo_reset();
    vis_post(V_ECHO_END, 0, 0, 0);
  }
  if (!echo_n) {
    echo_t0 = now_smp;
  }
  if (echo_n < ECHO_MAX) {
    echo_ph[echo_n].t = now_smp - echo_t0;
    echo_ph[echo_n].len = 0;
    echo_ph[echo_n].note = note;
    echo_ph[echo_n].patch = patch;
    echo_ph[echo_n].kit = kit;
    echo_ph[echo_n].semis = semis;
    echo_n++;
  }
  if (tag < 64u) {
    echo_held |= (uint64_t)1u << tag;
  }
  echo_last_off = now_smp;
}

static void echo_capture_off(uint8_t tag, uint8_t note) {
  int i;
  if (tag < 64u) {
    echo_held &= ~((uint64_t)1u << tag);
  }
  for (i = echo_n - 1; i >= 0; i--) {
    if (echo_ph[i].note == note && !echo_ph[i].len) {
      echo_ph[i].len = now_smp - echo_t0 - echo_ph[i].t;
      break;
    }
  }
  echo_last_off = now_smp;
}

static void echo_block(void) {
  if (!P.echo_buddy) {
    if (echo_n || echo_state || echo_held) {
      echo_reset();
      echo_held = 0;
    }
    return;
  }
  if (!echo_state && echo_n && !echo_held && now_smp - echo_last_off > 35280u) { /* 0.8 s of quiet: my turn */
    int i;
    uint32_t wait = 2205;
    if (band) { /* in time with the band: start on the next beat */
      uint32_t ticks = 24u - abs_tick % 24u;
      wait = ticks * (110250u / (P.tempo ? P.tempo : 100u)); /* samples a tick: 44100 * 60 / (24 * BPM) */
    }
    if ((echo_count & 1u) && echo_n > 1) { /* every other time an answer: a step up, then home */
      for (i = 0; i < echo_n; i++) {
        if (echo_ph[i].patch != PATCH_DRUM) {
          echo_ph[i].note = (uint8_t)(i == echo_n - 1 ? nearest_root(echo_ph[i].note) : scale_step(echo_ph[i].note, 1));
        }
      }
    }
    echo_state = 1;
    echo_i = 0;
    echo_play_t0 = now_smp + wait;
    S.echo = 1;
    vis_post(V_ECHO_START, 0, 0, 0);
  }
  if (echo_state) {
    while (echo_i < echo_n && now_smp >= echo_play_t0 + echo_ph[echo_i].t) {
      uint32_t len = echo_ph[echo_i].len ? echo_ph[echo_i].len : 8820u;
      if (echo_ph[echo_i].patch == PATCH_DRUM) {
        const dsnd_t *ds = kit_key(echo_ph[echo_i].kit, echo_ph[echo_i].note);
        drum_play(ds, 100, echo_ph[echo_i].semis, 0);
        vis_post(V_DRUM, ds->cls, echo_ph[echo_i].kit, V_SRC_ECHO);
      } else {
        voice_on(TAG_ECHO, echo_ph[echo_i].note, echo_ph[echo_i].patch, 0, 0, CLAMP(len, 2205u, 88200u));
        vis_post(V_NOTE, echo_ph[echo_i].note, echo_ph[echo_i].patch, V_SRC_ECHO);
      }
      echo_i++;
    }
    if (echo_i >= echo_n && now_smp > echo_play_t0 + echo_ph[echo_n - 1].t + 22050u) {
      echo_n = echo_state = echo_i = 0;
      echo_count++;
      S.echo = 0;
      vis_post(V_ECHO_END, 0, 0, 0);
    }
  }
}

/* ---- commands */
static void command(const cmd_t *c) {
  switch (c->cmd) {
    case C_NOTE_ON: {
      uint32_t gate = c->gate_ms ? (uint32_t)c->gate_ms * 441u / 10u : 0u;
      if ((c->flags & F_LIVE) && P.arp) {
        arp_add(c->note, c->patch, c->tag, 0, 0);
        if (arp_n == 1 && !band && !S.clock) {
          abs_tick = 0, clk_acc = 0, arp_i = 0;
          on_tick(); /* the first note now */
        }
        break;
      }
      voice_on(c->tag, c->note, c->patch, c->flags, 0, gate);
      if (c->flags & F_LIVE) {
        rec_add(c->note, c->patch, 0, c->tag);
        if (c->flags & F_PRIMARY) {
          echo_capture_on(c->tag, c->note, c->patch, 0, 0);
        }
      }
      break;
    }
    case C_NOTE_OFF:
      voice_off(c->tag);
      arp_remove(c->tag);
      if (c->tag < NKEYS || (c->tag >= TAG_MIDI && c->tag < TAG_MIDI + 32u)) {
        rec_close((uint8_t)(c->tag + 1u), now_tick());
        if (c->flags & F_PRIMARY) {
          echo_capture_off(c->tag, c->note);
        }
      }
      break;
    case C_DRUM: { /* tag: the kit, note: the key, patch: semitones (signed), gate_ms: later (a flam) */
      const dsnd_t *ds = kit_key(c->tag, c->note);
      int8_t semis = (int8_t)c->patch;
      if (c->gate_ms) {
        drum_later(c->tag, c->note, semis, c->gate_ms);
        break;
      }
      if ((c->flags & F_LIVE) && P.arp) { /* held, it rolls */
        arp_add(c->note, PATCH_DRUM, c->note, c->tag, semis);
        if (arp_n == 1 && !band && !S.clock) {
          abs_tick = 0, clk_acc = 0, arp_i = 0;
          on_tick();
        }
        break;
      }
      drum_play(ds, c->vel, semis, (c->flags & F_LIVE) && P.slide);
      if (c->flags & F_LIVE) {
        if (rec_add(c->note, PATCH_DRUM, c->tag, 0)) {
          L.ev[L.n - 1].pad = (uint8_t)semis;
        }
        if (P.echo_buddy) {
          echo_capture_on(0xFF, c->note, PATCH_DRUM, c->tag, semis);
          echo_capture_off(0xFF, c->note);
        }
      }
      break;
    }
    case C_PREVIEW: /* a bar of the groove, so the speed and the drummer can be heard with the band stopped */
      if (!band) {
        preview = 1;
        S.preview = 1;
        abs_tick = 0, clk_acc = 0;
        on_tick();
      }
      break;
    case C_ALL_OFF: {
      int k;
      band_stop();
      for (k = 0; k < NV; k++) {
        if (voice[k].state != V_FREE) {
          voice[k].state = V_RELEASE;
        }
      }
      arp_n = 0;
      echo_reset();
      echo_held = 0;
      break;
    }
    case C_BAND:
      if (c->note) {
        band_start();
      } else {
        band_stop();
      }
      break;
    case C_REC:
      rec_start();
      break;
    case C_CLEAR:
      rec = 0;
      S.recording = 0;
      L.n = 0;
      L.len = 0;
      nlayers = 0;
      S.layers = 0;
      voice_off(TAG_LOOP);
      S.loop_gen++;
      break;
    case C_LOOP_SET: {
      int i, k;
      nlayers = 0;
      for (i = 0; i < L.n; i++) { /* the layers in it, oldest first */
        for (k = 0; k < nlayers && layer_id[k] != L.ev[i].layer; k++) {
        }
        if (k == nlayers && nlayers < LOOP_LAYERS) {
          layer_id[nlayers++] = L.ev[i].layer;
        }
        if (L.ev[i].layer >= next_layer) {
          next_layer = (uint8_t)(L.ev[i].layer + 1u);
        }
      }
      loop_reset_born();
      S.layers = nlayers;
      S.loop_gen++;
      break;
    }
  }
}

#ifdef BB_HOST
void synth_test_reset(uint32_t seed) { /* the host tests: the same sound from the same start, every time */
  int i;
  rnd_state = seed;
  memset(voice, 0, sizeof voice);
  memset(drum, 0, sizeof drum);
  memset(dq, 0, sizeof dq);
  memset(dl_l, 0, sizeof dl_l), memset(dl_r, 0, sizeof dl_r), memset(comb_buf, 0, sizeof comb_buf), memset(ap_buf, 0, sizeof ap_buf);
  memset(comb_f, 0, sizeof comb_f);
  for (i = 0; i < NCOMB; i++) {
    comb_i[i] = 0;
  }
  ap_i[0] = ap_i[1] = 0;
  dl_w = 0, dl_damp_l = dl_damp_r = 0, dl_len = 0;
  space_mix = 0, crush_hold = 0, crush_n = 0, svf_low = svf_band = 0, wah_lfo = 0, tone_l = tone_r = 0;
  lim_env = 0, lim_gain = 32768;
  arp_n = arp_i = 0, slide_v = -1, slide_from = -1, starts = 0;
  echo_n = echo_state = echo_i = 0, echo_held = 0;
  clk_acc = 0, abs_tick = 0;
  drone_cur = DRONE_OFF, drone_root = 0; /* (the drone starts again if it's on) */
}
#endif

void synth_init(void) {
  memset(voice, 0, sizeof voice);
  memset(drum, 0, sizeof drum);
  S.level = 0;
  P.band_kit = 0xFF;
}

void synth_render(int32_t *out, uint32_t frames) {
  static int32_t mix[512];
  cmd_t c;
  uint32_t pos = 0;
  if (frames > 512u) {
    frames = 512u;
  }
  while (cmd_r != cmd_w) {
    c = cmd_ring[cmd_r % CMD_RING];
    BARRIER();
    cmd_r++;
    command(&c);
  }
  if (!P.arp && arp_n) {
    arp_n = 0; /* ARP off: what was held waits for the next press */
  }
  drone_update();
  echo_block();
  voices_block(frames);
  drum_lpa = LP_COEF[17 + 2 * (P.bright % KNOB_STEPS)];
  {
    int k;
    for (k = 0; k < DQ; k++) {
      if (dq[k].on && (int32_t)(now_smp - dq[k].due) >= 0) {
        dq[k].on = 0;
        drum_play(kit_key(dq[k].kit, dq[k].key), 85, dq[k].semis, P.slide);
      }
    }
  }
  /* time runs while anything needs it, including notes waiting to be let go */
  S.clock = (uint8_t)(band || preview || (P.arp && arp_n) || P.drone == DRONE_ROCK || gates_waiting());
  memset(mix, 0, frames * sizeof mix[0]);
  while (pos < frames) {
    uint32_t n = frames - pos, inc = (uint32_t)(P.tempo ? P.tempo : 100u) * 38956u, need = 0;
    int tick = 0;
    if (S.clock) {
      uint32_t rem = 0u - clk_acc;
      need = rem ? (rem - 1u) / inc + 1u : 0xFFFFFFFFu / inc + 1u;
      if (need <= n) {
        n = need;
        tick = 1;
      }
    }
    render_voices(mix + pos, n);
    render_drums(mix + pos, n);
    if (S.clock) {
      clk_acc += n * inc;
    }
    pos += n;
    if (tick) {
      on_tick();
    }
  }
  now_smp += frames;
  effects(mix, out, frames);
}
