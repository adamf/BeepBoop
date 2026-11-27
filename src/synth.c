/* SPDX-License-Identifier: MIT */
/* BeepBoop: the sound, and everything that keeps time. Runs in audio(): integers only, no waiting, no flash.
 *
 *   voices   12 notes at once: FM (bell, marimba, tuba), organ, squarish chip, pad, flute, theremin, plucked string
 *   drums    8 at once, synthesised: kick, tom, conga, snare, rim, clap, hats, shaker, tambourine, cowbell, wood, bell,
 *            crash
 *   time     a clock at 24 ticks a beat: the band (Boom's groove and the loop), the arpeggio, the rocking drone
 *   loop     layers recorded from the keys; the oldest falls off when a fifth comes
 *   echo     the Echo buddy: listens to a phrase, sings it back (every other time, as an answer that goes home)
 *   effects  echo (ping-pong), robot, bubbles (auto-wah), space (reverb); a gentle treble roll-off and a limiter
 *            at the grown-up's volume ceiling, so no pile of notes is ever louder than that */
#include "bb.h"
#include "tables.h"

params_t P;
status_t S;
loop_t L;

/* ---- the rings */
#define CMD_RING 64u
static cmd_t cmd_ring[CMD_RING];
static volatile uint32_t cmd_w, cmd_r;

void cmd_send(uint8_t cmd, uint8_t tag, uint8_t note, uint8_t patch, uint8_t flags, uint16_t gate_ms) {
  cmd_t *c;
  if (cmd_w - cmd_r >= CMD_RING) {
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

/* ---- patches */
enum { A_FM, A_ORGAN, A_SQUARE, A_PAD, A_FLUTE, A_PLUCK, A_THEREMIN };
typedef struct {
  uint8_t alg, ratio2;   /* FM: modulator / carrier x2 */
  uint16_t index;        /* FM: peak modulation (326 is about 1 radian); kept low: no shrill treble */
  uint8_t idx_sus, idx_t; /* FM: what's left of it (of 255), how fast it goes (time index) */
  uint8_t att, dec, rel;  /* time indices (tables.h T_MS) */
  uint8_t sus;            /* of 255 */
  uint8_t cutoff;         /* low-pass, 0..31 */
  uint8_t vib;            /* its own vibrato, 1/64 semitone */
  uint8_t gain;           /* of 255 */
  uint8_t glide;          /* its own glide between notes (time index), 0: none */
} patch_t;

static const patch_t PATCH[PATCH_COUNT] = {
    [FR_KITTY] = {A_FM, 8, 300, 0, 22, 0, 25, 21, 0, 27, 0, 215, 0},       /* music box: ratio 4, glassy */
    [FR_PENGUIN] = {A_FM, 2, 270, 18, 18, 0, 25, 15, 0, 24, 0, 230, 0},    /* piano: the hammer's brightness fades */
    [FR_FROG] = {A_FM, 7, 520, 0, 12, 0, 21, 16, 0, 26, 0, 235, 0},        /* marimba: a knock, then wood */
    [FR_BEE] = {A_FM, 2, 300, 225, 16, 13, 22, 16, 230, 22, 12, 200, 0},   /* violin: a bow (slow-ish), vibrato */
    [FR_LION] = {A_FM, 2, 520, 200, 14, 8, 20, 13, 220, 25, 4, 200, 0},    /* trumpet: bright brass */
    [FR_DINO] = {A_FM, 1, 400, 150, 18, 3, 21, 13, 180, 17, 0, 240, 0},    /* growl: modulator an octave under */
    [FR_BIRD] = {A_FLUTE, 2, 0, 0, 0, 9, 20, 15, 215, 24, 10, 190, 0},      /* flute */
    [FR_BEAR] = {A_FM, 2, 360, 110, 19, 8, 20, 14, 200, 18, 0, 235, 0},    /* tuba */
    [FR_ROBOT] = {A_SQUARE, 2, 0, 0, 0, 1, 22, 10, 160, 20, 0, 175, 0},     /* chip */
    [FR_GHOST] = {A_THEREMIN, 2, 0, 0, 0, 13, 20, 19, 230, 22, 18, 200, 17}, /* theremin: always glides */
    [FR_WHALE] = {A_PAD, 2, 0, 0, 0, 14, 24, 22, 210, 16, 0, 230, 0},       /* soft pad (quick enough for a tap) */
    [FR_BUNNY] = {A_PLUCK, 2, 0, 0, 0, 0, 27, 15, 0, 22, 0, 255, 0},        /* plucked string */
    [FR_ELEPHANT] = {A_ORGAN, 2, 0, 0, 0, 3, 10, 11, 255, 25, 0, 150, 0},   /* organ */
    [FR_MONKEY] = {A_FM, 2, 0, 0, 0, 0, 10, 10, 0, 20, 0, 0, 0},            /* (drums: not a voice) */
    [PATCH_HUM] = {A_PAD, 2, 0, 0, 0, 22, 24, 22, 230, 13, 0, 150, 0},      /* the drone */
    [PATCH_BELL] = {A_FM, 2, 140, 20, 21, 0, 25, 20, 0, 26, 0, 225, 0},     /* Find-the-note's bell */
    [PATCH_CHIRP] = {A_FM, 4, 120, 0, 15, 1, 17, 12, 0, 24, 0, 110, 0},     /* a button's "on" / "off" */
};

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

/* ---- voices */
#define NV 12
#define KS_MAX 1024
enum { V_FREE, V_ATTACK, V_DECAY, V_RELEASE };
typedef struct {
  uint8_t state, tag, patch, flags;
  uint16_t gate_ticks; /* > 0: let go after this many ticks */
  uint32_t gate_smp;   /* > 0: let go after this many samples */
  uint32_t age;
  int32_t pitch, target, glide_step; /* 1/64 semitone */
  uint32_t ph, ph2, ph3, inc, inc2, lfo;
  int32_t env, env_prev, idx_env, idx, lp, breath;
  uint16_t lpa;
  uint8_t sub, note;
  uint16_t ks_len, ks_pos;
} voice_t;
static voice_t voice[NV];
static int16_t ks_buf[NV][KS_MAX] POOL;
static uint32_t voice_age;
static int slide_v = -1; /* the voice Slide is gliding */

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
  v->inc = pitch_inc(pm);
  v->inc2 = (uint32_t)(((uint64_t)v->inc * p->ratio2) >> 1);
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
  }
  c = p->cutoff + ((int)P.bright - 4) * 2 + ((int)v->note - 60) / 12;
  v->lpa = LP_COEF[CLAMP(c, 0, 31)];
  if (v->breath > 0) {
    v->breath -= v->breath >> 5;
  }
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
    case A_ORGAN:
      s = (sine(v->ph) * 9 + sine(v->ph << 1) * 5 + sine(v->ph * 3u) * 3) >> 4;
      break;
    case A_SQUARE:
      s = sine(v->ph) * 3;
      s = s > 26000 ? 26000 : s < -26000 ? -26000 : s;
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
    case A_PLUCK: {
      int16_t *b = ks_buf[v - voice];
      uint32_t i = v->ks_pos, j = i + 1u < v->ks_len ? i + 1u : 0u;
      int32_t damp = 32600 + (int32_t)P.length * 22; /* Long: the string rings longer */
      s = b[i];
      b[i] = (int16_t)((((int32_t)b[i] + b[j]) * damp) >> 16);
      v->ks_pos = (uint16_t)j;
      return s;
    }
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

static void ks_pluck(voice_t *v) {
  int16_t *b = ks_buf[v - voice];
  uint32_t len = v->inc ? 0xFFFFFFFFu / v->inc : KS_MAX;
  int32_t lp = 0, a = 2500 + (int32_t)P.bright * 1800, i;
  if (len > KS_MAX - 1) {
    len = KS_MAX - 1;
  }
  if (len < 4) {
    len = 4;
  }
  for (i = 0; i < (int32_t)len; i++) { /* a burst of noise, as bright as Bright says */
    lp += ((((int32_t)rnd() >> 17) - lp) * a) >> 15;
    b[i] = (int16_t)sat16(lp * 4);
  }
  v->ks_len = (uint16_t)len;
  v->ks_pos = 0;
}

static void voice_on(uint8_t tag, uint8_t note, uint8_t patch, uint8_t flags, uint16_t gate_ticks, uint32_t gate_smp) {
  voice_t *v;
  const patch_t *p;
  int k;
  if (patch >= PATCH_COUNT || patch == FR_MONKEY) {
    return;
  }
  p = &PATCH[patch];
  if ((flags & F_PRIMARY) && (flags & F_LIVE) && P.slide && slide_v >= 0 && voice[slide_v].state != V_FREE &&
      voice[slide_v].patch == patch) { /* Slide: the last note glides to this one */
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
  }
  v->idx_env = 65536;
  v->breath = p->alg == A_FLUTE ? 1 << 16 : 0;
  v->lfo = rnd();
  v->ph2 = p->alg == A_PAD ? rnd() : 0;
  v->inc = pitch_inc(v->pitch);
  if (p->alg == A_PLUCK) {
    ks_pluck(v);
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

static void voices_tick(void) { /* gates counted in clock ticks (the loop, the arpeggio, the rocking drone) */
  int k;
  for (k = 0; k < NV; k++) {
    voice_t *v = &voice[k];
    if (v->state != V_FREE && v->state != V_RELEASE && v->gate_ticks && --v->gate_ticks == 0) {
      v->state = V_RELEASE;
    }
  }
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
  uint32_t ph, ph2, inc, inc2, inc_end, pcoef;
  int32_t amp, amp2; /* Q30 */
  uint32_t acoef, acoef2;
  uint32_t t, age;
  int32_t lp, lp2, vel;
} drum_t;
static drum_t drum[ND];
static uint32_t drum_age;

static void drum_start(int type, int pitch, int vel) {
  drum_t *d = 0;
  uint32_t oldest = 0xFFFFFFFFu;
  int k;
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
  d->on = 1, d->type = (uint8_t)type, d->age = ++drum_age, d->vel = vel;
  d->amp = d->amp2 = 1 << 30;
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
      int32_t s = 0, nz = (int32_t)rnd() >> 17, a = d->amp >> 15, a2 = d->amp2 >> 15, hp;
      d->lp += (nz - d->lp) >> 2; /* noise above ~5 kHz: hp */
      hp = nz - d->lp;
      switch (d->type) {
        case DRUM_KICK:
        case DRUM_TOM:
        case DRUM_CONGA:
        case DRUM_WOOD:
          d->inc = d->inc_end + (uint32_t)(((uint64_t)(d->inc - d->inc_end) * d->pcoef) >> 30);
          s = (sine(d->ph) * a) >> 15;
          s += (nz * a2) >> 18; /* the beater's click, soft */
          d->ph += d->inc;
          break;
        case DRUM_SNARE:
          d->inc = d->inc_end + (uint32_t)(((uint64_t)(d->inc - d->inc_end) * d->pcoef) >> 30);
          d->lp2 += ((nz - d->lp) - d->lp2) >> 1; /* the snares: noise from ~5 to ~9 kHz, and some lower */
          s = ((sine(d->ph) * a) >> 15) + ((d->lp2 * a2) >> 15) + ((d->lp * a2) >> 17);
          d->ph += d->inc;
          break;
        case DRUM_RIM:
          s = ((sine(d->ph) * a) >> 15) + ((hp * a2) >> 15);
          d->ph += d->inc;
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
          d->ph += d->inc;
          break;
        case DRUM_COWBELL: {
          int32_t q = sine(d->ph) * 2, r = sine(d->ph2) * 2;
          q = CLAMP(q, -20000, 20000), r = CLAMP(r, -20000, 20000);
          d->lp2 += (((q + r) >> 1) - d->lp2) >> 1;
          s = (d->lp2 * ((a + a2) >> 1)) >> 15;
          d->ph += d->inc, d->ph2 += d->inc2;
          break;
        }
        case DRUM_BELL:
          s = (sine(d->ph + ((uint32_t)(sine(d->ph2) * (a2 >> 6)) << 4)) * a) >> 16;
          d->ph += d->inc, d->ph2 += d->inc2;
          break;
        case DRUM_CRASH:
          d->lp2 += (hp - d->lp2) >> 1;
          s = (d->lp2 * ((a >> 1) + (a2 >> 1))) >> 15;
          break;
      }
      mix[i] += (s * d->vel) >> 8;
      d->amp = (int32_t)(((int64_t)d->amp * d->acoef) >> 30);
      d->amp2 = (int32_t)(((int64_t)d->amp2 * d->acoef2) >> 30);
      if (d->t > 2000u && d->amp < (1 << 18) && d->amp2 < (1 << 18) && d->type != DRUM_CLAP) {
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
        int32_t f = SVF_F[8 + ((sine(wah_lfo) + 32768) * 15 >> 16)], hi;
        wah_lfo += 140000u;
        x = CLAMP(x, -60000, 60000);
        svf_low += (int32_t)(((int64_t)f * svf_band) >> 15);
        hi = x - svf_low - (int32_t)(((int64_t)svf_band * 11000) >> 15);
        svf_band += (int32_t)(((int64_t)f * hi) >> 15);
        svf_band = CLAMP(svf_band, -90000, 90000);
        svf_low = CLAMP(svf_low, -90000, 90000);
        x = svf_low + (svf_band >> 2);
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

/* the arpeggio: what's held, low to high */
#define ARP_MAX 16
static struct {
  uint8_t note, patch, tag;
} arp_held[ARP_MAX];
static uint8_t arp_n, arp_i;

/* the drone */
static uint8_t drone_cur, drone_root, drone_beat;

/* the Echo buddy */
#define ECHO_MAX 12
static struct {
  uint32_t t, len;
  uint8_t note, patch;
} echo_ph[ECHO_MAX];
static uint8_t echo_n, echo_state, echo_held, echo_count, echo_i;
static uint32_t echo_t0, echo_last_off, echo_play_t0;

static uint32_t now_tick(void) { return abs_tick ? abs_tick - 1u + (clk_acc >> 31) : 0u; }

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

static int rec_add(uint8_t note, uint8_t patch, uint8_t len_or_pitch, uint8_t tag) {
  uint32_t t = now_tick(), q;
  int32_t tq;
  loop_ev_t *e;
  if (!rec || L.n >= LOOP_MAX || !L.len) {
    return 0;
  }
  q = (t + 3u) / 6u * 6u; /* the nearest sixteenth */
  tq = (int32_t)t + (P.quantize == 2 ? (int32_t)(q - t) : P.quantize == 1 ? ((int32_t)(q - t)) / 2 : 0);
  e = &L.ev[L.n];
  e->tick = (uint16_t)((uint32_t)tq % L.len);
  e->note = note, e->patch = patch, e->len = len_or_pitch, e->layer = layer_id[nlayers % LOOP_LAYERS];
  e->open = patch == PATCH_DRUM ? 0 : (uint8_t)(tag + 1u);
  e->born = t;
  L.n++;
  S.loop_gen++;
  return 1;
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
  voice_on(tag, note, patch, 0, gate_ticks, 0);
  vis_post(V_NOTE, note, patch, src);
}

static void arp_add(uint8_t note, uint8_t patch, uint8_t tag) {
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
  arp_held[i].note = note, arp_held[i].patch = patch, arp_held[i].tag = tag;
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
  voices_tick();
  if (band) {
    const groove_t *g = &GROOVE[P.drummer % DR_COUNT];
    uint32_t bar = (uint32_t)g->meter * 24u;
    int l;
    { /* Boom's groove: a sixteenth every 6 ticks; with swing the odd ones lean late */
      uint32_t ph = t % 6u, s = t / 6u;
      int odd = (int)(s & 1u);
      if ((ph == 0 && (!odd || !g->swing)) || (g->swing && ph == g->swing && odd)) {
        s %= g->len;
        for (l = 0; l < g->lanes; l++) {
          if (g->bits[l] >> s & 1u) {
            drum_start(g->drum[l], g->pitch[l], g->vel[l]);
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
            drum_start(e->note, e->len, 100);
            vis_post(V_DRUM, e->note, 0, V_SRC_LOOP);
          } else {
            fire_note(TAG_LOOP, e->note, e->patch, e->len, V_SRC_LOOP);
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
    if (arp_n == 1 && (arp_i & 1u)) {
      note = (uint8_t)(note + 12);
    }
    fire_note(TAG_ARP, note, arp_held[i].patch, 4, V_SRC_ARP);
    if (rec_add(note, arp_held[i].patch, 0, TAG_ARP)) {
      L.ev[L.n - 1].open = 0, L.ev[L.n - 1].len = 4;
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
}

static void echo_capture_on(uint8_t note, uint8_t patch) {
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
    echo_n++;
  }
  echo_held++;
}

static void echo_capture_off(uint8_t note) {
  int i;
  if (echo_held) {
    echo_held--;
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
    if (echo_n || echo_state) {
      echo_reset();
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
        drum_start(echo_ph[echo_i].note, 0, 100);
        vis_post(V_DRUM, echo_ph[echo_i].note, 0, V_SRC_ECHO);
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
        arp_add(c->note, c->patch, c->tag);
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
          echo_capture_on(c->note, c->patch);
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
          echo_capture_off(c->note);
        }
      }
      break;
    case C_DRUM:
      drum_start(c->note, c->patch, c->vel);
      if (c->flags & F_LIVE) {
        rec_add(c->note, PATCH_DRUM, c->patch, 0);
        if (P.echo_buddy) {
          echo_capture_on(c->note, PATCH_DRUM);
          echo_capture_off(c->note);
        }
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
      S.echo = 0;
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

void synth_init(void) {
  memset(voice, 0, sizeof voice);
  memset(drum, 0, sizeof drum);
  S.level = 0;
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
  S.clock = (uint8_t)(band || (P.arp && arp_n) || P.drone == DRONE_ROCK);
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
