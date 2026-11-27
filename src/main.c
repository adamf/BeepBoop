/* SPDX-License-Identifier: MIT */
/* BeepBoop: a real instrument for a four-year-old.
 *
 *   KEYS        play the friend, at the real pitch of the key. Keys outside the scale are dark and borrow the nearest
 *               lit note (Orff's "bars off"): there are no wrong notes, and the keys stay where a piano has them
 *   OCT- OCT+   bigger friend (lower) / smaller friend (higher)
 *   MASTER      volume, between a whisper and the grown-up's ceiling
 *   SELECT      speed: snail .. rabbit (70..160 BPM)
 *   PRESETS     who's singing (round and round): kitty (music box), penguin (piano), frog (marimba), bird (flute),
 *               bee (violin), lion (trumpet), bear (tuba), elephant (organ), bunny (plucked string), robot (chip),
 *               ghost (theremin), whale (pad), dino (growly bass), monkey (drums). The new friend says hello; keys
 *               still held change costume
 *   ALGORITHM   Boom the drum's groove: steady, rock, march, waltz, disco, bossa, hip-hop, tick-tock
 *   KNOB1..4    wobble (vibrato), bright (tone), echo, long (how long notes ring)
 *   PLAY        the band: Boom's groove and the loop
 *   REC         record a layer of the loop (it starts the band); up to four, the oldest falls off
 *   HOME        shh: everything stops and goes back to calm; again: sweep the loop away
 *   SAVE        keep the song (and the settings) for next time
 *   ARP         bouncy: held notes go up and down in time
 *   SEQ         Echo buddy: play something, the parrot sings it back (every other time, an answer)
 *   FX          magic: robot, bubbles, space
 *   SCL         mood: the scale (and the world): happy, rainy, spooky; with the grown-up's say-so sunny, night,
 *               dreamy, blues, and all the notes
 *   ENV         hum: a drone under everything (Orff's bordun); again: rocking; again: off
 *   LFO         slide: notes glide into each other
 *   EDIT        Find-the-note: a bell rings a note, find it on the keys
 *   GLO         friends: every note becomes a chord
 *   HOME + GLO  held 3 s: the grown-up page (volume ceiling, scales, key, rhythm, loop, sleep, MIDI) */
#include "bb.h"
#include "gfx.h"

app_t G;

void audio(int32_t *out, uint32_t frames) { synth_render(out, frames); }

#define DEFAULT_TEMPO 110
#define VOL_FLOOR_Q12 160 /* MASTER at zero still whispers */
static const uint8_t SLEEP_MIN[] = {3, 5, 10, 20, 0};
static const uint8_t KNOB_DEFAULT[4] = {0, 4, 2, 4}; /* wobble, bright, echo, long */
static const uint8_t MOODS_OPEN[3] = {3, 7, 8};      /* how many moods SCL goes through, by the grown-up's choice */
static const uint8_t MOOD_ORDER[MOOD_COUNT] = {MOOD_HAPPY, MOOD_RAINY, MOOD_SPOOKY, MOOD_SUNNY, MOOD_NIGHT, MOOD_DREAMY, MOOD_BLUES, MOOD_ALL};
/* the moods' drums: rainy and spooky lower, sunny and dreamy higher (semitones) */
static const int8_t MOOD_DRUMS[MOOD_COUNT] = {[MOOD_RAINY] = -3, [MOOD_SUNNY] = 2, [MOOD_NIGHT] = -2, [MOOD_SPOOKY] = -5,
                                              [MOOD_DREAMY] = 4, [MOOD_BLUES] = -1};
static const uint8_t GM_DRUM[DC_COUNT] = {36, 45, 38, 42, 70, 76, 56, 39}; /* General MIDI, by family */

/* ---- saved in flash */
typedef struct {
  uint32_t magic;
  uint8_t friend_, mood, drummer, tempo, wobble, bright, echo, length;
  int8_t octave;
  uint8_t root, quantize, loop_bars, gu_moods, gu_sleep, gu_midi, pad;
  uint16_t vol_cap, loop_len, loop_n, pad2;
  loop_ev_t ev[LOOP_MAX];
} save_t;
static save_t save POOL; /* (4 KiB: in the pool, not the 96 KiB of RAM) */

static int has_loop(void) { return L.len && L.n; }

static uint8_t home_glo;  /* GLO went down while HOME was held */
static uint8_t rec_again; /* REC during a take: another layer after it */
static uint32_t saved_sum; /* what's in flash, roughly: SAVE again writes only if it changed */
static uint32_t hello_at; /* a friend's hello: sol, then mi (Kodaly's first interval) */
static uint8_t hello_step = 2;

static void save_all(void) {
  memset(&save, 0, sizeof save);
  save.magic = SAVE_MAGIC;
  save.friend_ = G.friend_, save.mood = P.mood, save.drummer = P.drummer, save.tempo = P.tempo;
  save.wobble = P.wobble, save.bright = P.bright, save.echo = P.echo, save.length = P.length;
  save.octave = G.octave, save.root = P.root, save.quantize = P.quantize, save.loop_bars = P.loop_bars;
  save.gu_moods = G.gu_moods, save.gu_sleep = G.gu_sleep, save.gu_midi = G.gu_midi, save.vol_cap = P.vol_cap;
  save.loop_len = L.len;
  save.loop_n = L.n > LOOP_MAX ? LOOP_MAX : L.n;
  memcpy(save.ev, L.ev, save.loop_n * sizeof(loop_ev_t));
  {
    int i;
    uint32_t sum = 2166136261u;
    const uint8_t *b = (const uint8_t *)&save;
    for (i = 0; i < save.loop_n; i++) { /* a note still held while recording: give it a length */
      if (save.ev[i].patch != PATCH_DRUM && (save.ev[i].open || !save.ev[i].len)) {
        save.ev[i].len = 4;
      }
      save.ev[i].open = 0;
    }
    for (i = 0; i < (int)sizeof save; i++) {
      sum = (sum ^ b[i]) * 16777619u;
    }
    if (sum == saved_sum) {
      G.unsaved = 0;
      return; /* nothing new: don't wear the flash (or stall the sound) for it */
    }
    saved_sum = sum;
  }
  settings_save(&save, sizeof save); /* always the whole record: settings_load wants the exact length */
  G.unsaved = 0;
}

static void defaults(void) {
  G.friend_ = FR_KITTY;
  G.octave = 0;
  P.mood = MOOD_HAPPY, P.root = 0, P.drummer = DR_STEADY, P.magic = MAGIC_OFF, P.drone = DRONE_OFF;
  P.wobble = KNOB_DEFAULT[0], P.bright = KNOB_DEFAULT[1], P.echo = KNOB_DEFAULT[2], P.length = KNOB_DEFAULT[3];
  P.tempo = DEFAULT_TEMPO, P.arp = 0, P.slide = 0, P.echo_buddy = 0;
  P.quantize = 1, P.loop_bars = 2, P.vol_cap = 2458; /* 60 % */
  G.gu_moods = 0, G.gu_sleep = 2, G.gu_midi = 1;
}

static void load_all(void) {
  memset(&save, 0, sizeof save);
  if (settings_load(&save, sizeof save) != 0 || save.magic != SAVE_MAGIC) {
    return; /* nothing yet, or another firmware's */
  }
  G.friend_ = save.friend_ % FR_COUNT;
  P.mood = save.mood % MOOD_COUNT, P.drummer = save.drummer % DR_COUNT;
  P.tempo = (uint8_t)CLAMP(save.tempo, 70, 160);
  P.wobble = save.wobble % KNOB_STEPS, P.bright = save.bright % KNOB_STEPS, P.echo = save.echo % KNOB_STEPS;
  P.length = save.length % KNOB_STEPS;
  G.octave = (int8_t)CLAMP(save.octave, -2, 2);
  P.root = save.root % 12, P.quantize = save.quantize % 3, P.loop_bars = save.loop_bars == 4 ? 4 : 2;
  G.gu_moods = save.gu_moods % 3, G.gu_sleep = save.gu_sleep % COUNT(SLEEP_MIN), G.gu_midi = save.gu_midi & 1;
  P.vol_cap = (uint16_t)CLAMP(save.vol_cap, 600, 4096);
  if (save.loop_len >= 24 && save.loop_len <= 4 * 4 * 24 && save.loop_n && save.loop_n <= LOOP_MAX) {
    int i;
    L.len = save.loop_len;
    L.n = save.loop_n;
    L.n = 0;
    for (i = 0; i < save.loop_n; i++) { /* only what makes sense (flash can hold anything) */
      loop_ev_t e = save.ev[i];
      int drum = e.patch == PATCH_DRUM;
      if (drum ? (e.note >= NKEYS || e.len >= KIT_COUNT) : (e.patch >= FR_COUNT || IS_DRUMS(e.patch) || e.note > 120)) {
        continue;
      }
      e.open = 0;
      e.tick = (uint16_t)(e.tick % L.len);
      if (!drum && !e.len) {
        e.len = 2;
      }
      L.ev[L.n++] = e;
    }
    cmd_send(C_LOOP_SET, 0, 0, 0, 0, 0);
  }
}

/* ---- the lights */
int key_lit(int k) {
  if (IS_DRUMS(G.friend_)) {
    return 1;
  }
  return in_scale(KEY_NOTE(k));
}

static void leds(uint32_t now) {
  int k, blink = (now / 500) & 1; /* nothing blinks faster than once a second */
  for (k = 0; k < NKEYS; k++) {
    int on = key_lit(k);
    if (G.asleep) {
      on = 0;
    }
    if ((G.game && G.game_hint) || G.idle_invite) { /* the key to find, or come and play */
      if (G.invite_key >= 0) {
        on = k == G.invite_key ? blink : (G.game ? 0 : on);
      }
    }
    led_key(k, on);
  }
  /* PLAY: on the beat while the band plays; a slow blink when there's a song to play */
  led_button(BTN_PLAY, S.band ? (S.beat == 0 || (S.ticks % 24u) < 6u) : (has_loop() && blink));
  led_button(BTN_REC, S.recording && !(rec_again && blink)); /* blinking: another layer is coming */
  led_button(BTN_HOME, G.asleep);
  led_button(BTN_SAVE, G.unsaved && has_loop());
  led_button(BTN_ARP, P.arp);
  led_button(BTN_SEQ, P.echo_buddy && !(S.echo && blink));
  led_button(BTN_FX, P.magic != MAGIC_OFF);
  led_button(BTN_SEL, P.mood != MOOD_HAPPY);
  led_button(BTN_ENV, P.drone != DRONE_OFF);
  led_button(BTN_LFO, P.slide);
  led_button(BTN_EDIT, G.game);
  led_button(BTN_GLO, G.harmony);
  led_button(BTN_OCT_DOWN, G.octave < 0);
  led_button(BTN_OCT_UP, G.octave > 0);
}

/* ---- little sounds for the buttons: up for on, down for off, in the key */
static void chirp(int up) {
  cmd_send(C_NOTE_ON, TAG_CHIRP, (uint8_t)(79 + P.root % 12), PATCH_CHIRP, up ? F_CHIRP_UP : F_CHIRP_DN, 140);
}

static uint32_t preview_at;
static void preview(void) { /* a knob turned: hear what it does */
  uint32_t now = millis();
  int any = 0, k;
  for (k = 0; k < NKEYS; k++) {
    any |= G.held[k] != 0;
  }
  if (any || now - preview_at < 140) {
    return;
  }
  preview_at = now;
  if (IS_DRUMS(G.friend_)) {
    cmd_send(C_DRUM, FRIEND[G.friend_].kit, 9, (uint8_t)(int8_t)(12 * G.octave), 0, 0);
    return;
  }
  cmd_send(C_NOTE_ON, TAG_CHIRP, (uint8_t)CLAMP(60 + (int)P.root % 12 + 12 * (G.octave + FRIEND[G.friend_].oct), 24, 108), G.friend_, 0, 260);
}

/* ---- notes */
static void midi_out(uint8_t st, uint8_t d1, uint8_t d2) {
  if (G.gu_midi) {
    midi_send(st, d1, d2);
  }
}

static void game_heard(int note);

static void key_down(int k) {
  int f = G.friend_, note;
  if (IS_DRUMS(f)) { /* a drum friend: every key a drum of their kit; OCT makes them bigger or smaller */
    int cls = KIT[FRIEND[f].kit].key[k].cls;
    int tune = 12 * G.octave + MOOD_DRUMS[P.mood % MOOD_COUNT]; /* the mood tunes the drums too */
    cmd_send(C_DRUM, FRIEND[f].kit, (uint8_t)k, (uint8_t)(int8_t)tune, F_LIVE, 0);
    if (G.harmony) { /* Friends: a second drummer joins in, a little later and higher (a flam) */
      cmd_send(C_DRUM, FRIEND[f].kit, (uint8_t)k, (uint8_t)(int8_t)(tune + 7), 0, 45);
    }
    scene_drum(cls);
    G.held[k] = 1;
    midi_out(0x99, GM_DRUM[cls % DC_COUNT], 100);
    return;
  }
  note = snap(KEY_NOTE(k)) + 12 * (G.octave + FRIEND[f].oct);
  note = CLAMP(note, 24, 108);
  G.held[k] = (uint8_t)note;
  cmd_send(C_NOTE_ON, (uint8_t)k, (uint8_t)note, (uint8_t)f, F_LIVE | F_PRIMARY, 0);
  scene_note(note, f, V_SRC_KEY);
  midi_out(0x90, (uint8_t)note, 100);
  if (G.harmony) { /* friends: a chord in the scale (in all-the-notes, a major chord) */
    int n3 = P.mood == MOOD_ALL ? note + 4 : scale_step(note, 2), n5 = P.mood == MOOD_ALL ? note + 7 : scale_step(note, 4);
    cmd_send(C_NOTE_ON, (uint8_t)k, (uint8_t)CLAMP(n3, 24, 108), (uint8_t)f, F_LIVE, 0);
    cmd_send(C_NOTE_ON, (uint8_t)k, (uint8_t)CLAMP(n5, 24, 108), (uint8_t)f, F_LIVE, 0);
    scene_note(n3, f, V_SRC_OTHER);
    scene_note(n5, f, V_SRC_OTHER);
  }
  game_heard(note);
}

static void key_up(int k) {
  if (!G.held[k]) {
    return;
  }
  if (IS_DRUMS(G.friend_)) {
    cmd_send(C_NOTE_OFF, (uint8_t)k, (uint8_t)k, 0, 0, 0); /* (a roll stops) */
    G.held[k] = 0;
    return;
  }
  cmd_send(C_NOTE_OFF, (uint8_t)k, G.held[k], 0, F_PRIMARY, 0);
  midi_out(0x80, G.held[k], 0);
  G.held[k] = 0;
}

static void all_keys_up(void) {
  int k;
  for (k = 0; k < NKEYS; k++) {
    key_up(k);
    G.held[k] = 0;
  }
}

/* ---- Find-the-note: the bell rings a note; find it. No score, no wrong buzzer: a miss is just another note */
static int game_candidate(int i) { /* the scale's notes from sol-mi outwards, around the middle of the keys */
  static const int8_t FROM_SOLMI[8] = {0, -1, 1, -2, 2, -3, 3, -4};
  int sol = snap(P.root % 12 + 67);
  return i == 0 ? sol : scale_step(sol, i == 1 ? -1 : FROM_SOLMI[i]);
}

static void game_ring(void) {
  cmd_send(C_NOTE_ON, TAG_GAME, G.game_target, PATCH_BELL, 0, 900);
  scene_bell();
  G.game_at = millis();
}

static void game_next(void) {
  int pick, guard = 0;
  do {
    pick = game_candidate((int)(random32() % G.game_pool));
  } while (pick == G.game_target && guard++ < 8);
  G.game_target = (uint8_t)pick;
  G.game_misses = 0;
  G.game_hint = 0;
  G.game_won = 0;
  game_ring();
}

static void game_start(void) {
  G.game = 1;
  G.game_pool = 2;
  G.game_wins = 0;
  G.game_target = 0;
  if (IS_DRUMS(G.friend_)) { /* bells need notes, not drums */
    G.friend_ = FR_KITTY;
  }
  game_next();
}

static int key_for_note(int note) { /* the lit key that sounds this pitch class, nearest the middle */
  int k, best = -1, bd = 99;
  for (k = 0; k < NKEYS; k++) {
    if (key_lit(k) && (KEY_NOTE(k) - note) % 12 == 0) {
      int d = KEY_NOTE(k) - 67;
      d = d < 0 ? -d : d;
      if (d < bd) {
        bd = d, best = k;
      }
    }
  }
  return best;
}

static void game_heard(int note) {
  if (!G.game || G.game_won || !G.game_target) {
    return;
  }
  if ((note - G.game_target) % 12 == 0) { /* found: both ring together, the bell takes its colour */
    cmd_send(C_NOTE_ON, TAG_GAME, G.game_target, PATCH_BELL, 0, 900);
    G.game_won = 1;
    G.game_at = millis();
    G.game_hint = 0;
    scene_sparkle();
    if (++G.game_wins % 3 == 0 && G.game_pool < 7) {
      G.game_pool++; /* one more note to look for */
    }
  } else if (++G.game_misses >= 3) {
    G.game_hint = 1; /* the key to find starts to glow: control of error */
    G.invite_key = (int8_t)key_for_note(G.game_target);
  }
}

static void game_update(uint32_t now) {
  if (!G.game) {
    return;
  }
  if (G.game_won && now - G.game_at > 1700) {
    game_next();
  } else if (!G.game_won && now - G.game_at > 7000) { /* again, and a hint */
    G.game_hint = 1;
    G.invite_key = (int8_t)key_for_note(G.game_target);
    game_ring();
  }
}

/* ---- HOME: calm */
static int is_calm(void) {
  return !S.band && !P.arp && !P.slide && !G.harmony && !P.echo_buddy && !G.game && P.magic == MAGIC_OFF &&
         P.drone == DRONE_OFF && P.wobble == KNOB_DEFAULT[0] && P.bright == KNOB_DEFAULT[1] &&
         P.echo == KNOB_DEFAULT[2] && P.length == KNOB_DEFAULT[3] && G.octave == 0;
}

static void tidy(void) {
  all_keys_up();
  P.drone = DRONE_OFF;
  P.arp = 0, P.slide = 0, P.echo_buddy = 0, P.magic = MAGIC_OFF;
  P.wobble = KNOB_DEFAULT[0], P.bright = KNOB_DEFAULT[1], P.echo = KNOB_DEFAULT[2], P.length = KNOB_DEFAULT[3];
  G.harmony = 0, G.game = 0, G.octave = 0;
  cmd_send(C_ALL_OFF, 0, 0, 0, 0, 0);
}

/* ---- the grown-up page */
static uint32_t gate_since, gu_seen;
enum { GU_VOLUME, GU_MOODS, GU_KEY, GU_RHYTHM, GU_LOOP, GU_SLEEP, GU_MIDI, GU_ERASE, GU_ROWS };

static void gu_draw(void) {
  static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static const char *const MOODS[3] = {"PENTATONIC", "+ MAJOR/MINOR", "ALL + PIANO"};
  static const char *const RHYTHM[3] = {"AS PLAYED", "GENTLE", "TIDY"};
  char b[16];
  int i;
  clear(RGB(20, 22, 32));
  text(10, 6, "GROWN-UPS", RGB(255, 200, 80), FONT_BIG);
  for (i = 0; i < GU_ROWS; i++) {
    int y = 44 + i * 20;
    uint16_t c = i == G.gu_row ? RGB(255, 255, 255) : RGB(150, 150, 170);
    const char *label = "", *val = "";
    if (i == G.gu_row) {
      rect(4, y - 2, 232, 20, RGB(50, 55, 85));
    }
    switch (i) {
      case GU_VOLUME:
        label = "LOUDEST";
        format_int(b, (int32_t)((P.vol_cap * 100u + 2048u) >> 12));
        b[3] = 0;
        {
          int n = 0;
          while (b[n]) {
            n++;
          }
          b[n] = '%', b[n + 1] = 0;
        }
        val = b;
        break;
      case GU_MOODS:
        label = "SCALES", val = MOODS[G.gu_moods];
        break;
      case GU_KEY:
        label = "KEY", val = NOTE[P.root % 12];
        break;
      case GU_RHYTHM:
        label = "LOOP TIMING", val = RHYTHM[P.quantize % 3];
        break;
      case GU_LOOP:
        label = "LOOP", val = P.loop_bars == 4 ? "4 BARS" : "2 BARS";
        break;
      case GU_SLEEP:
        label = "SLEEP";
        if (SLEEP_MIN[G.gu_sleep]) {
          format_int(b, SLEEP_MIN[G.gu_sleep]);
          {
            int n = 0;
            while (b[n]) {
              n++;
            }
            b[n] = ' ', b[n + 1] = 'M', b[n + 2] = 'I', b[n + 3] = 'N', b[n + 4] = 0;
          }
          val = b;
        } else {
          val = "NEVER";
        }
        break;
      case GU_MIDI:
        label = "MIDI OUT", val = G.gu_midi ? "ON" : "OFF";
        break;
      case GU_ERASE:
        label = "ERASE SONG", val = has_loop() ? "PRESS SAVE" : "(EMPTY)";
        break;
    }
    text(10, y, label, c, FONT_SMALL);
    text(234 - text_width(val, FONT_SMALL), y, val, c, FONT_SMALL);
  }
  text(10, 206, "SELECT ROW   KNOB1 CHANGE", RGB(120, 120, 140), FONT_SMALL);
  text(10, 222, "HOME DONE", RGB(120, 120, 140), FONT_SMALL);
}

static void gu_change(int d) {
  switch (G.gu_row) {
    case GU_VOLUME:
      P.vol_cap = (uint16_t)CLAMP((int)P.vol_cap + d * 410, 820, 4096); /* 20 % .. 100 % */
      cmd_send(C_NOTE_ON, TAG_CHIRP, 72, FR_KITTY, 0, 400);
      break;
    case GU_MOODS:
      G.gu_moods = (uint8_t)CLAMP(G.gu_moods + d, 0, 2);
      break;
    case GU_KEY:
      P.root = (uint8_t)((P.root + 12 + d) % 12);
      break;
    case GU_RHYTHM:
      P.quantize = (uint8_t)CLAMP(P.quantize + d, 0, 2);
      break;
    case GU_LOOP:
      P.loop_bars = d > 0 ? 4 : 2;
      break;
    case GU_SLEEP:
      G.gu_sleep = (uint8_t)CLAMP(G.gu_sleep + d, 0, COUNT(SLEEP_MIN) - 1);
      break;
    case GU_MIDI:
      G.gu_midi = d > 0;
      break;
  }
}

static void gu_enter(void) {
  G.grownup = 1;
  G.gu_row = 0;
  tidy();
  gu_seen = millis();
  gu_draw();
}

static void gu_exit(void) {
  int k;
  G.grownup = 0;
  for (k = 0; k < MOOD_COUNT; k++) { /* the mood must be one that's open */
    if (MOOD_ORDER[k] == P.mood && k >= MOODS_OPEN[G.gu_moods]) {
      P.mood = MOOD_HAPPY;
    }
  }
  save_all();
  clear(BLACK);
  scene_init();
}

static void gu_loop(uint32_t now) {
  int d = encoder(ENC_KNOB1) + encoder(ENC_KNOB2) + encoder(ENC_KNOB3) + encoder(ENC_KNOB4) + encoder(ENC_ALGORITHM),
      r = encoder(ENC_SELECT) + encoder(ENC_PRESETS);
  if (d || r || buttons()) {
    gu_seen = now;
  }
  if (r) {
    G.gu_row = (uint8_t)CLAMP(G.gu_row + (r > 0 ? 1 : -1), 0, GU_ROWS - 1);
  }
  if (d) {
    gu_change(d > 0 ? 1 : -1);
  }
  if (button_pressed(BTN_SAVE) && G.gu_row == GU_ERASE && has_loop()) {
    cmd_send(C_CLEAR, 0, 0, 0, 0, 0);
    L.n = 0;
  }
  if (r || d || button_pressed(BTN_SAVE)) {
    gu_draw();
  }
  if ((button_pressed(BTN_HOME) && !button_held(BTN_GLO)) || now - gu_seen > 90000u) {
    gu_exit();
  }
}

/* ---- a new friend: slides in and says hello in its own voice. Keys still held change costume: the same notes,
 * the new voice */
static void switch_friend(int f, int dir) {
  uint8_t was[NKEYS];
  int k, any = 0;
  for (k = 0; k < NKEYS; k++) {
    was[k] = G.held[k] != 0;
    any |= was[k];
    key_up(k);
  }
  G.friend_ = (uint8_t)(f % FR_COUNT);
  scene_friend_switch(dir);
  scene_card(CARD_FRIEND);
  if (any) {
    for (k = 0; k < NKEYS; k++) {
      if (was[k]) {
        key_down(k);
      }
    }
  } else {
    hello_step = 0;
    hello_at = millis();
  }
}

/* ---- the knobs */
static uint32_t bonk_at, preview_bar_at;
static int knob_turn(volatile uint8_t *v, int d, int lo, int hi, int card) {
  int n = (int)*v + d;
  if (n < lo || n > hi) {
    uint32_t now = millis();
    scene_bump(card); /* the end: a bump, not a wrap, and a little "bonk" */
    if (now - bonk_at > 250u) {
      bonk_at = now;
      cmd_send(C_NOTE_ON, TAG_CHIRP, (uint8_t)(55 + P.root % 12), PATCH_CHIRP, n > hi ? F_CHIRP_UP : F_CHIRP_DN, 70);
    }
    n = CLAMP(n, lo, hi);
  } else {
    scene_card(card);
  }
  if (n != *v) {
    *v = (uint8_t)n;
    return 1;
  }
  return 0;
}

static int sgn(int32_t v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

static void knobs(void) {
  int32_t d;
  static uint32_t master_last = 9999;
  uint32_t m = master_knob();
  if ((d = encoder(ENC_SELECT))) {
    uint8_t step = (uint8_t)((P.tempo - 70) / 10);
    if (knob_turn(&step, sgn(d), 0, 9, CARD_SPEED)) {
      P.tempo = (uint8_t)(70 + step * 10);
    }
    preview_bar_at = S.band ? 0 : millis() + 250u;
  }
  if ((d = encoder(ENC_PRESETS))) { /* who's singing: round and round, like a carousel */
    int next = (G.friend_ + FR_COUNT + sgn(d)) % FR_COUNT;
    while (G.game && IS_DRUMS(next)) { /* (Find-the-note needs notes) */
      next = (next + FR_COUNT + sgn(d)) % FR_COUNT;
    }
    switch_friend(next, sgn(d));
  }
  if ((d = encoder(ENC_ALGORITHM))) {
    uint8_t v = P.drummer;
    if (knob_turn(&v, sgn(d), 0, DR_COUNT - 1, CARD_DRUMMER)) {
      P.drummer = v;
    }
    preview_bar_at = S.band ? 0 : millis() + 250u;
  }
  if ((d = encoder(ENC_KNOB1)) && knob_turn(&P.wobble, sgn(d), 0, KNOB_STEPS - 1, CARD_WOBBLE)) {
    preview();
  }
  if ((d = encoder(ENC_KNOB2)) && knob_turn(&P.bright, sgn(d), 0, KNOB_STEPS - 1, CARD_BRIGHT)) {
    preview();
  }
  if ((d = encoder(ENC_KNOB3)) && knob_turn(&P.echo, sgn(d), 0, KNOB_STEPS - 1, CARD_ECHO)) {
    preview();
  }
  if ((d = encoder(ENC_KNOB4)) && knob_turn(&P.length, sgn(d), 0, KNOB_STEPS - 1, CARD_LENGTH)) {
    preview();
  }
  if (master_last == 9999) {
    master_last = m;
  } else if ((m > master_last ? m - master_last : master_last - m) > 24) {
    master_last = m;
    scene_card(CARD_VOLUME);
    G.last_input_ms = millis();
  }
}

/* ---- the buttons */
static void cycle_mood(void) {
  int i, open = MOODS_OPEN[G.gu_moods % 3];
  for (i = 0; i < open && MOOD_ORDER[i] != P.mood; i++) {
  }
  P.mood = MOOD_ORDER[(i + 1) % open];
  if (G.game) {
    game_next(); /* the old note may not be on the keys any more */
  }
  scene_card(CARD_MOOD);
  chirp(1);
}

static void press(int b) {
  switch (b) {
    case BTN_OCT_DOWN:
    case BTN_OCT_UP: {
      int d = b == BTN_OCT_UP ? 1 : -1;
      if (button_held(BTN_OCT_DOWN) && button_held(BTN_OCT_UP)) {
        G.octave = 0;
        scene_card(CARD_OCTAVE);
      } else if (G.octave + d < -2 || G.octave + d > 2) {
        scene_bump(CARD_OCTAVE);
      } else {
        all_keys_up();
        G.octave = (int8_t)(G.octave + d);
        scene_card(CARD_OCTAVE);
        preview_at = 0;
        preview();
      }
      break;
    }
    case BTN_PLAY:
      cmd_send(C_BAND, 0, S.band ? 0 : 1, 0, 0, 0);
      chirp(!S.band);
      break;
    case BTN_REC:
      if (!S.recording) {
        cmd_send(C_REC, 0, 0, 0, 0, 0);
        G.unsaved = 1;
      } else {
        rec_again = !rec_again; /* while recording: another layer straight after this one (again: not) */
        chirp(rec_again);
      }
      break;
    case BTN_HOME: /* (on release: see loop()) */
      break;
    case BTN_COUNT + BTN_HOME:
      if (is_calm() && has_loop()) {
        cmd_send(C_CLEAR, 0, 0, 0, 0, 0);
        scene_sweep();
        G.unsaved = 0;
      } else {
        tidy();
        scene_poof();
      }
      chirp(0);
      break;
    case BTN_SAVE:
      all_keys_up();
      save_all();
      scene_saved();
      chirp(1);
      break;
    case BTN_ARP:
      P.arp = !P.arp;
      scene_card(CARD_ARP);
      chirp(P.arp);
      break;
    case BTN_SEQ:
      P.echo_buddy = !P.echo_buddy;
      scene_card(CARD_ECHOBUDDY);
      chirp(P.echo_buddy);
      break;
    case BTN_FX:
      P.magic = (uint8_t)((P.magic + 1) % MAGIC_COUNT);
      scene_card(CARD_MAGIC);
      chirp(P.magic != MAGIC_OFF);
      break;
    case BTN_SEL:
      cycle_mood();
      break;
    case BTN_ENV:
      P.drone = (uint8_t)((P.drone + 1) % DRONE_COUNT);
      scene_card(CARD_DRONE);
      if (P.drone == DRONE_OFF) {
        chirp(0);
      }
      break;
    case BTN_LFO:
      P.slide = !P.slide;
      scene_card(CARD_SLIDE);
      chirp(P.slide);
      break;
    case BTN_EDIT:
      if (G.game) {
        G.game = 0;
        G.game_hint = 0;
        chirp(0);
      } else {
        game_start();
      }
      scene_card(CARD_GAME);
      break;
    case BTN_GLO:
      G.harmony = !G.harmony;
      scene_card(CARD_HARMONY);
      chirp(G.harmony);
      break;
  }
}

/* ---- idle: an invitation after a while, sleep after longer */
static void idle(uint32_t now) {
  uint32_t quiet = now - G.last_input_ms;
  uint32_t sleep_ms = SLEEP_MIN[G.gu_sleep] * 60000u;
  if (!G.asleep && !G.game && quiet > 20000u && !S.band && !G.idle_invite) {
    int k = 7 + (int)(random32() % 12u);
    while (k < NKEYS && !key_lit(k)) {
      k++;
    }
    G.invite_key = (int8_t)(k < NKEYS ? k : 14);
    G.idle_invite = 1;
  }
  if (sleep_ms && !G.asleep && quiet > sleep_ms) { /* sleep as a story: everything quiet, the friend dozes */
    tidy();
    G.asleep = 1;
    G.idle_invite = 0;
  }
}

static void wake(uint32_t now) {
  G.last_input_ms = now;
  G.idle_invite = 0;
  if (G.asleep) {
    G.asleep = 0;
    scene_wake();
  }
}

static void midi_in(void) {
  uint8_t st, d1, d2;
  while (midi_read(&st, &d1, &d2)) {
    uint8_t type = st & 0xF0u;
    if (type == 0x90 && d2) {
      cmd_send(C_NOTE_ON, (uint8_t)(TAG_MIDI + (d1 & 31u)), d1, IS_DRUMS(G.friend_) ? FR_KITTY : G.friend_, 0, 0);
      scene_note(d1, G.friend_, V_SRC_OTHER);
    } else if (type == 0x80 || type == 0x90) {
      cmd_send(C_NOTE_OFF, (uint8_t)(TAG_MIDI + (d1 & 31u)), d1, 0, 0, 0);
    } else if (type == 0xC0) { /* program change: a friend */
      switch_friend(d1 % FR_COUNT, 1);
    }
  }
}

/* ================================================================== */


void setup(void) {
  music_init();
  synth_init();
  defaults();
  load_all();
  master_floor(VOL_FLOOR_Q12);
  clear(BLACK);
  scene_init();
  G.last_input_ms = millis();
  G.invite_key = -1;
  hello_at = millis() + 500;
  hello_step = 0;
}

void loop(void) {
  uint32_t now = millis();
  vis_t v;
  int k, b;
  /* hello: the friend sings sol-mi (Kodaly's first interval), quietly, once */
  if (hello_step < 2 && (int32_t)(now - hello_at) >= 0) {
    int note = (hello_step == 0 ? 67 + P.root % 12 : snap(64 + P.root % 12)) + 12 * (G.octave + FRIEND[G.friend_].oct);
    if (IS_DRUMS(G.friend_)) { /* boom, tak: the low key, then the middle one */
      int key = hello_step == 0 ? 0 : 9;
      cmd_send(C_DRUM, FRIEND[G.friend_].kit, (uint8_t)key, (uint8_t)(int8_t)(12 * G.octave), 0, 0);
      scene_drum(KIT[FRIEND[G.friend_].kit].key[key].cls);
    } else {
      cmd_send(C_NOTE_ON, TAG_CHIRP, (uint8_t)CLAMP(note, 24, 108), G.friend_, 0, hello_step == 0 ? 220 : 320);
      scene_note(note, G.friend_, V_SRC_OTHER);
    }
    hello_step++;
    hello_at = now + 300u;
  }
  /* the grown-up gate: HOME and GLO, far apart, held 3 s */
  if (button_held(BTN_HOME) && button_held(BTN_GLO) && !G.grownup) {
    if (!gate_since) {
      gate_since = now;
    }
    if (now - gate_since > 3000u) {
      gate_since = 0;
      gu_enter();
      return;
    }
  } else {
    gate_since = 0;
  }
  if (G.grownup) {
    gu_loop(now);
    return;
  }
  /* the keys first: sound before pictures */
  for (k = 0; k < NKEYS; k++) {
    if (key_pressed(k)) {
      wake(now);
      key_down(k);
    }
    if (key_released(k)) {
      key_up(k);
    }
  }
  for (b = 0; b < BTN_COUNT; b++) {
    if (button_pressed(b)) {
      wake(now);
      press(b);
    }
  }
  /* HOME acts when it's let go, unless GLO was pressed while it was down (a grown-up opening their page) */
  if (button_pressed(BTN_HOME)) {
    home_glo = 0;
  }
  if (button_held(BTN_HOME) && button_held(BTN_GLO)) {
    home_glo = 1;
  }
  if (button_released(BTN_HOME) && !home_glo) {
    press(BTN_COUNT + BTN_HOME);
  }
  for (k = 0; k < ENC_COUNT; k++) {
    if (encoder(k)) {
      wake(now);
      break;
    }
  }
  knobs();
  midi_in();
  P.band_kit = IS_DRUMS(G.friend_) ? FRIEND[G.friend_].kit : 0xFFu; /* Boom borrows a drum friend's kit */
  if (preview_bar_at && (int32_t)(now - preview_bar_at) >= 0) {
    preview_bar_at = 0;
    if (!S.band) {
      cmd_send(C_PREVIEW, 0, 0, 0, 0, 0);
    }
  }
  while (vis_read(&v)) {
    switch (v.ev) {
      case V_NOTE:
        scene_note(v.a, v.b, v.c);
        break;
      case V_DRUM:
        if (v.c == V_SRC_LOOP) {
          scene_drum_loop(v.a, v.b);
        } else {
          scene_drum(v.a);
        }
        break;
      case V_REC_DONE:
        G.unsaved = 1;
        if (rec_again) { /* the next layer, straight on */
          rec_again = 0;
          cmd_send(C_REC, 0, 0, 0, 0, 0);
        }
        break;
    }
  }
  game_update(now);
  idle(now);
  leds(now);
  scene_frame();
}
