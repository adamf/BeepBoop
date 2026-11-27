/* SPDX-License-Identifier: MIT */
/* BeepBoop: a real instrument for a four-year-old, on the M-VAVE FM-1.
 *
 * What everything shares. Two threads:
 *   loop()   the panel, the screen, the LEDs, the games: writes commands (cmd_*) and the shared params (P)
 *   audio()  the sound and everything that must keep time (band, loop, arpeggio, echo): writes the status (S) and
 *            events for the screen (vis_*)
 * One writer each; the rings are single-producer single-consumer. */
#ifndef BB_H
#define BB_H
#include <stdint.h>

#include "fm1.h"

#ifdef BB_HOST
#include <string.h> /* the host tests */
#else
void *memset(void *d, int c, unsigned n); /* (platform/src/libc.c) */
void *memcpy(void *d, const void *s, unsigned n);
#endif

#define BARRIER() __asm__ volatile("" ::: "memory")
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) \
                                                          : (v))
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ---- the keys: 27, F3..G5, 16 white below, 11 black above */
#define NKEYS 27
#define KEY_NOTE(k) (KEY_FIRST_NOTE + (k)) /* the note printed on the key */

/* ---- friends: who's singing (PRESETS). Each is a character and a real synth voice */
enum {
  FR_KITTY,    /* music box: FM bell */
  FR_PENGUIN,  /* piano: FM, hammer bright then mellow */
  FR_FROG,     /* marimba: FM, wooden */
  FR_BIRD,     /* flute: sine, breath, vibrato (sings an octave up) */
  FR_BEE,      /* violin: bowed (FM saw), vibrato */
  FR_LION,     /* trumpet: FM brass, bright */
  FR_BEAR,     /* tuba: FM brass (an octave down) */
  FR_ELEPHANT, /* organ: three drawbars */
  FR_BUNNY,    /* plucked string: Karplus-Strong */
  FR_ROBOT,    /* chiptune: squarish */
  FR_GHOST,    /* theremin: glides, wobbles */
  FR_WHALE,    /* soft pad: two detuned voices (an octave down) */
  FR_DINO,     /* growly bass: FM with the modulator an octave under (an octave down) */
  FR_MONKEY,   /* drums: every key a drum, big drums on the left */
  FR_COUNT
};
enum { PATCH_HUM = FR_COUNT, /* the drone */
       PATCH_BELL,           /* Find-the-note's bell */
       PATCH_CHIRP,          /* the buttons' little "on" / "off" */
       PATCH_COUNT };
#define PATCH_DRUM 0xFFu /* a loop event that is a drum */

/* ---- moods (SCL): a scale and a world */
enum { MOOD_HAPPY,  /* major pentatonic: sunny meadow */
       MOOD_RAINY,  /* minor pentatonic: rain */
       MOOD_SUNNY,  /* major: rainbow */
       MOOD_NIGHT,  /* natural minor: moon and stars */
       MOOD_SPOOKY, /* hirajoshi-ish pentatonic: purple, ghosts */
       MOOD_DREAMY, /* whole tone: pink clouds */
       MOOD_BLUES,  /* blues: deep blue */
       MOOD_ALL,    /* all twelve notes: the real piano */
       MOOD_COUNT };

/* ---- the drummer (ALGORITHM): Boom the drum, in a different hat for every groove */
enum { DR_STEADY, DR_ROCK, DR_MARCH, DR_WALTZ, DR_DISCO, DR_BOSSA, DR_HIPHOP, DR_TICKTOCK, DR_COUNT };

/* ---- the drums */
enum { DRUM_KICK,
       DRUM_TOM,
       DRUM_CONGA,
       DRUM_SNARE,
       DRUM_RIM,
       DRUM_CLAP,
       DRUM_HAT,
       DRUM_HATO,
       DRUM_SHAKER,
       DRUM_TAMB,
       DRUM_COWBELL,
       DRUM_WOOD,
       DRUM_BELL,
       DRUM_CRASH,
       DRUM_TYPES };

/* ---- toggles that cycle */
enum { MAGIC_OFF, MAGIC_ROBOT, MAGIC_BUBBLES, MAGIC_SPACE, MAGIC_COUNT };
enum { DRONE_OFF, DRONE_HUM, DRONE_ROCK, DRONE_COUNT };
#define KNOB_STEPS 8 /* KNOB1..4: 0..7, clamped */

/* ---- voice tags: who started a note, so its note-off finds it */
#define TAG_MIDI 32u /* 32..63: notes from MIDI in */
#define TAG_ARP 0xF0u
#define TAG_ECHO 0xF1u
#define TAG_GAME 0xF2u
#define TAG_DRONE 0xF3u
#define TAG_CHIRP 0xF4u
#define TAG_LOOP 0xF5u

/* ---- loop() -> audio() */
enum { C_NOTE_ON,  /* tag, note, patch, flags, gate_ms (0: until C_NOTE_OFF) */
       C_NOTE_OFF, /* tag */
       C_DRUM,     /* note = drum, vel; record: flags & F_LIVE */
       C_ALL_OFF,  /* every note, the band, the drone, the echo stop (HOME) */
       C_BAND,     /* note: 1 start, 0 stop */
       C_REC,      /* record a layer */
       C_CLEAR,    /* clear the loop */
       C_LOOP_SET  /* the loop was loaded from flash (L is filled): play it */
};
#define F_PRIMARY 1u   /* the key's own note (not a harmony note) */
#define F_LIVE 2u      /* played by the child: may be recorded, arpeggiated, echoed */
#define F_CHIRP_UP 4u  /* slides up into the note */
#define F_CHIRP_DN 8u  /* slides down into the note */
typedef struct {
  uint8_t cmd, tag, note, patch, flags, vel;
  uint16_t gate_ms;
} cmd_t;
void cmd_send(uint8_t cmd, uint8_t tag, uint8_t note, uint8_t patch, uint8_t flags, uint16_t gate_ms);

/* ---- audio() -> loop(): what to draw */
enum { V_NOTE, /* a: note, b: patch, c: source (V_SRC_*) */
       V_DRUM, /* a: drum */
       V_BEAT, /* a: beat in the bar, b: beats in a bar */
       V_REC_DONE,
       V_ECHO_START,
       V_ECHO_END };
enum { V_SRC_KEY, V_SRC_LOOP, V_SRC_ECHO, V_SRC_ARP, V_SRC_DRONE, V_SRC_OTHER };
typedef struct {
  uint8_t ev, a, b, c;
} vis_t;
int vis_read(vis_t *v);

/* ---- the shared params: loop() writes, audio() reads */
typedef struct {
  volatile uint8_t mood, root, drummer, magic, drone;
  volatile uint8_t wobble, bright, echo, length; /* KNOB1..4, 0..7 */
  volatile uint8_t tempo;                        /* BPM */
  volatile uint8_t arp, slide, echo_buddy;
  volatile uint8_t quantize;  /* 0 as played, 1 gentle, 2 tidy */
  volatile uint8_t loop_bars; /* 2 or 4 */
  volatile uint16_t vol_cap;  /* Q12: the loudest the child can go */
} params_t;
extern params_t P;

/* ---- the status: audio() writes, loop() reads */
typedef struct {
  volatile uint8_t band;      /* drums + loop playing */
  volatile uint8_t clock;     /* time running (band, arpeggio or rocking drone) */
  volatile uint8_t recording; /* a layer is being recorded */
  volatile uint8_t layers;    /* 0..LOOP_LAYERS */
  volatile uint8_t echo;      /* 0 listening, 1 singing back */
  volatile uint8_t beat, beats;
  volatile uint16_t loop_len, loop_pos; /* ticks (24 a beat) */
  volatile uint16_t rec_start;          /* loop position where the layer being recorded began */
  volatile uint16_t level;              /* output level, 0..32767, for mouths */
  volatile uint32_t ticks;              /* ticks since the band started */
  volatile uint32_t loop_gen;           /* moves when the loop changes */
} status_t;
extern status_t S;

/* ---- the loop: written by audio(), read by loop() for the picture and SAVE */
#define LOOP_MAX 320
#define LOOP_LAYERS 4
typedef struct {
  uint16_t tick;  /* position in the loop */
  uint8_t note;   /* or the drum */
  uint8_t patch;  /* or PATCH_DRUM */
  uint8_t len;    /* ticks */
  uint8_t layer;  /* recording number (oldest layers fall off) */
  uint8_t open;   /* still held while recording: the tag + 1 */
  uint8_t pad;
  uint32_t born; /* tick it was recorded (a fresh note waits for the next time round) */
} loop_ev_t;
typedef struct {
  uint16_t len, n; /* ticks; events */
  loop_ev_t ev[LOOP_MAX];
} loop_t;
extern loop_t L;

/* ---- music.c: scales, colours, the keys, grooves */
extern const uint16_t MOOD_SCALE[MOOD_COUNT]; /* bit pc: in the scale (from the root) */
int in_scale(int note);                       /* with P.mood and P.root */
int snap(int note);                           /* the nearest note of the scale (ties: down) */
int scale_step(int note, int steps);          /* steps up (+) or down (-) the scale */
int nearest_root(int note);
uint16_t note_color(int note);  /* Boomwhacker colours by pitch class: C red .. B pink */
uint16_t pc_color(int pc);
int drum_of_key(int k, uint8_t *pitch); /* the drum the Monkey plays on key k */
uint16_t drum_color(int drum);
typedef struct {
  uint8_t len, swing, meter; /* 16 or 12 steps, swing ticks for odd 16ths, beats a bar */
  uint8_t lanes;
  uint8_t drum[5], vel[5], pitch[5];
  uint16_t bits[5]; /* step s: bit s */
} groove_t;
extern groove_t GROOVE[DR_COUNT]; /* filled by music_init() */
void music_init(void);
extern const int8_t FRIEND_OCT[FR_COUNT]; /* the friend's register: big friends sing low */

/* ---- synth.c */
void synth_init(void);
void synth_render(int32_t *out, uint32_t frames);

/* ---- scene.c: the screen */
void scene_init(void);
void scene_frame(void);
void scene_note(int note, int patch, int src);
void scene_drum(int drum);
void scene_drum_loop(int drum);
void scene_friend_switch(int dir); /* -1 / +1: the way PRESETS turned */
void scene_card(int what);
void scene_bump(int what);
void scene_poof(void);
void scene_sparkle(void);
void scene_sweep(void);
void scene_saved(void);
void scene_bell(void);
void scene_wake(void);
void scene_beat(void);
enum { CARD_NONE,
       CARD_VOLUME,
       CARD_SPEED,
       CARD_FRIEND,
       CARD_DRUMMER,
       CARD_WOBBLE,
       CARD_BRIGHT,
       CARD_ECHO,
       CARD_LENGTH,
       CARD_OCTAVE,
       CARD_MOOD,
       CARD_MAGIC,
       CARD_DRONE,
       CARD_SLIDE,
       CARD_HARMONY,
       CARD_ARP,
       CARD_ECHOBUDDY,
       CARD_GAME,
       CARD_COUNT };

/* ---- the app's own state (loop() only), which the screen draws */
typedef struct {
  uint8_t friend_, harmony, game, asleep, grownup;
  int8_t octave;          /* OCT-/OCT+: -2..2 */
  uint8_t held[NKEYS];    /* the note each held key sounds (0: none) */
  uint8_t idle_invite;    /* a key glows: come and play */
  int8_t invite_key;
  uint32_t last_input_ms; /* for the idle invitation and sleep */
  uint8_t unsaved;        /* the loop changed since SAVE */
  /* Find-the-note */
  uint8_t game_target, game_pool, game_wins, game_misses, game_hint, game_won;
  uint32_t game_at;
  /* grown-up settings */
  uint8_t gu_moods;  /* 0: pentatonic only, 1: + major and minor, 2: all */
  uint8_t gu_sleep;  /* index into SLEEP_MIN */
  uint8_t gu_midi;   /* MIDI out */
  uint8_t gu_row;
  uint8_t level_mouth; /* 0..255 */
} app_t;
extern app_t G;
int key_lit(int k); /* the key's light, as the screen shows it too */

/* ---- settings in flash (SAVE) */
#define SAVE_MAGIC 0x42423031u /* "BB01" */

#endif
