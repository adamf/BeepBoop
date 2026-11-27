# BeepBoop design

BeepBoop turns the M-VAVE FM-1 into a **real instrument a four-year-old can explore**. Every key, knob and button does
something you can hear and see at once. Nothing is canned: every note comes from the child's hands. The research behind
each decision is in [research/](research/).

## Principles

| Principle | Where it comes from | What BeepBoop does |
| --- | --- | --- |
| **A real instrument** | The Montessori bells, Orff bars and Suzuki violins are real instruments made small | Every key plays its real pitch, tuned to A440, so the FM-1 plays along with a piano or a parent singing. The synthesis is real: FM, organ drawbars, a plucked string. Notes go out over USB-MIDI. No canned songs, no demo, no attract mode |
| **No wrong notes, no moved keys** | Orff takes the bars off; research on playing at the piano | The keys stay where a piano has them. A key outside the scale is **dark** and borrows the nearest lit note, so no key is ever silent and none plays a wrong note. The key lights show the scale on the instrument |
| **One control, one quality** | Montessori's *isolation of a single quality* | Each knob changes one thing, and its card shows a picture for each end of its range: snail and rabbit, moon and sun |
| **Pitch is height, octave is size** | Children link high pitch with up and big things with low sounds; they mix up the words "high" and "low" with "loud" and "soft" | Notes float out at the height of their pitch, drawing the tune's shape. OCT− makes the friend bigger (lower), OCT+ smaller (higher). Big friends sing low (bear, whale) and small ones high (bird) |
| **Scaffolds to play over** | Orff: bordun, ostinato, steady beat | Hum (ENV) is a drone on root and fifth. The band (PLAY) is a steady groove. The loop (REC) turns the child's own playing into an ostinato |
| **Follow the child, never correct them** | Gordon's music babble; the Continuator studies | Loops keep the child's timing, nudged only halfway to the beat ("gentle"; a grown-up can choose "as played" or "tidy"). The Echo buddy answers with the child's own notes |
| **No text, no score, no buzzer** | NN/G; Toca Boca's "toys, not games"; Montessori control of error | Kid screens are all pictures. In Find-the-note a miss is just another note; after a few tries the right key glows |
| **Every control answers at once** | Latency research: under 100 ms feels caused, about 10 ms feels like an instrument | Keys are read before anything is drawn. Drawing sends at most 24 rows per pass, so a big redraw never holds up a key |
| **Grown-ups own the limits** | Parent volume limits on kids' keyboards; parental gates | A volume ceiling with a limiter, which scales are open, the key, loop timing, sleep and MIDI out, all behind HOME + GLO held for 3 s |
| **Nothing can get stuck** | Children can't troubleshoot | MASTER never fully mutes. HOME always brings back a calm default. Every knob position sounds good. The friend sleeps when nobody plays and wakes on any key |

## What every control does

```
 MASTER  SELECT       ┌──────────┐   KNOB1   KNOB2   KNOB3   KNOB4
  vol     speed       │  screen  │   wobble  bright  echo    long
 PRESETS ALGORITHM    │          │   FX    SCL   ENV   LFO   EDIT  GLO
 friend  drummer      └──────────┘   magic mood  hum   slide game  friends
 OCT- OCT+                           HOME  SAVE  ARP   SEQ   PLAY  REC
 bigger smaller                      shh   keep  bouncy echo band  loop
 [ 27 keys: F3..G5, lit = in the scale ]
```

| Control | For the child | What it really is | On screen |
| --- | --- | --- | --- |
| **Keys** | Play the friend | The real pitch of the key; dark keys borrow the nearest lit note | A note bubble in the note's colour, at the height of its pitch; the key lights up on the strip |
| **OCT− / OCT+** | Bigger, lower friend / smaller, higher friend | ±2 octaves; both together resets | The friend grows or shrinks; a card with five sizes |
| **MASTER** | Louder, softer | Volume between a whisper (never silent) and the grown-up's ceiling | A speaker with sound waves |
| **SELECT** | Snail ... rabbit | Tempo, 70–160 BPM in 10 steps | Snail or rabbit, and a dot hopping at the tempo |
| **PRESETS** | Who's singing | 39 friends (README); this knob goes round like a carousel. Held keys change costume: the same notes in the new voice. MIDI program change picks a friend too | The new friend slides in from the side you turned towards and sings hello (sol-mi) in its own voice. The card shows who was before and who's next. Every friend in the loop stands on stage as a band and sings its own notes |
| **ALGORITHM** | Boom the drum's hat | 8 grooves: steady, rock, march, waltz (3/4), disco, bossa, hip-hop, tick-tock | Boom in a new hat, and the groove as dots (big = kick) |
| **KNOB1** wobble | Still ... wobbly | Vibrato depth | The friend jiggles; a wavy line |
| **KNOB2** bright | Moon ... sun | FM brightness and the low-pass filter | Moon to sun, and a sky that brightens |
| **KNOB3** echo | One ... many | Ping-pong echo, a dotted eighth in time with the tempo | A dot and its echoes, as ripples |
| **KNOB4** long | Short ... long | Decay and release (the plucked string's ring too) | A note with a tail |
| **PLAY** | The band | Boom's groove plus the loop | Boom wakes up and bounces; PLAY blinks on the beat |
| **REC** | Make a loop | Records one time round (2 bars; a grown-up can choose 4) and starts the band if needed. Up to four layers; with a fifth, the oldest falls off | The loop strip across the top; red while recording, a white line for "now" |
| **HOME** | Shh! | Everything stops and goes back to calm (knobs too). Pressed again when already calm: sweeps the loop away | A poof; a broom |
| **SAVE** | Keep my song | The loop and the settings go into flash and are there after power-off | A heart; SAVE lights up when there's something new to keep |
| **ARP** | Bouncy | Arpeggiator: held notes play up, one each sixteenth; a single note jumps octaves | A ball bouncing on the friend's head |
| **SEQ** | Echo buddy | Call and response: after 0.8 s of quiet the parrot sings the phrase back. Every other time it answers: a step up, ending home | A parrot that sings |
| **FX** | Magic | Robot (fewer, coarser samples), bubbles (a sweeping resonant filter), space (reverb) | The whole world changes: antenna, under water, stars |
| **SCL** | Mood | The scale: happy (major pentatonic), rainy (minor pentatonic), spooky (hirajoshi). A grown-up can add sunny (major), night (minor), dreamy (whole tone), blues, and all the notes | The world changes: sun, rain, bats, rainbow, moon, pink clouds, spotlight, every colour; the key lights change |
| **ENV** | Hum | A drone on root and fifth (the bordun). Again: rocking (root and fifth on the beat). Again: off | A wave along the ground |
| **LFO** | Slide | Portamento: each note glides from the last | Roller skates |
| **EDIT** | Find the note | The bell rings a note; find it. Starts with sol and mi, adds notes after successes. No score | A grey bell that takes the note's colour when found |
| **GLO** | Friends sing too | Every note becomes a chord (a triad in the scale) | Two small friends join in |
| **With a drum friend** | Everything still does something | OCT makes the drums bigger or smaller; Wobble wobbles them; Bright darkens or brightens them; Long chokes them or lets them ring; ARP rolls a held drum; Slide makes each hit drop ("pew"); Friends adds a second drummer (a flam); SCL tunes them to the mood | The keys show the kit's drum families in colour |
| **The ends of a knob** | A bump | Clamped (except PRESETS) | The card shakes and a little "bonk" sounds |
| **HOME + GLO, 3 s** | (grown-ups) | Loudest volume, scales, key, loop timing, loop length, sleep time, MIDI out, erase song | A text page |

**What the lights mean**

- **Keys:** a lit key is in the scale. A blinking key is the one to find, or an invitation after 20 s of quiet.
- **Buttons:** each button that toggles lights while it's on. PLAY blinks on the beat, or slowly when there's a song to
  play. SAVE lights when there's something new to keep.

## The screen

```
 0  ┌─ legend: speed, friend, drummer ········ wobble, bright, echo, long (same order as the knobs) ─┐
34  │  stage: the mood's world · loop strip · Boom (bottom left) · the friend · note bubbles        │
    │         (height = pitch, colour = note) · parrot · bell · a card when a control is touched    │
200 │  the 27 keys as on the FM-1, lit keys in their note's colour, dark keys with a dot of the     │
    │  colour they borrow                                                                            │
240 └────────────────────────────────────────────────────────────────────────────────────────────────┘
```

- **Note colours** are Boomwhacker / Chroma-Notes: C red, D orange, E yellow, F green, G blue, A purple, B pink. A
  sharp blends its neighbours.
- **No flashing:** nothing blinks faster than once a second, and there are no full-screen colour flashes.
- The **stage** redraws at most every 40 ms, and only once the previous frame has reached the panel. The legend and
  keys redraw only when they change.

## The sound

- **12 voices** for 32 melodic friends:
  - **Real recordings** (CC0, [SAMPLES.md](SAMPLES.md)): 4-bit IMA ADPCM at 16 or 22.05 kHz, decoded as they play.
    Pitch comes from stepping through the recording with interpolation, and the nearest of two or three zones is used.
    Sustained sounds loop: the loop is a whole number of periods, crossfaded, placed where the note is steady, and the
    decoder's state is stored at the loop start.
  - **FM:** music box; electric piano and sparkle with two modulators; tuba; a growl with the modulator an octave
    under.
  - **Others:** organ (three drawbars), formant voices ("aah", "ooh": a buzz through two resonances), squarish chip,
    detuned lead, pad, theremin with glide, and Karplus-Strong guitar and banjo.
  - Each voice has an envelope and a low-pass filter.
- **8 drum voices** play the kits:
  - **Recordings:** the acoustic kit, world percussion, the orchestra.
  - **Synthesised:** the 808-style kit (long boom, two-tone snare, six-square metal hats), video-game drums (a
    slowed-down 15-bit noise register, 4-bit loud), the kitchen (FM metal for pots and pans, beating sines for
    glasses) and space noises (zaps, boings, pops, whooshes, bubbles).
  - A kit gives each of the 27 keys a sound (big, low drums on the left) and each groove role one. So every groove
    plays on every kit, and Boom borrows a drum friend's kit while that friend is singing.
- **Switching friends is a feature, not a setting.** Parents say it's one of the joys of playing, so it's a carousel
  with a hello. Held notes change costume, and each layer of the loop keeps the friend who played it, so a loop becomes
  a band you can see.
- **Effects:** a ping-pong echo in time with the tempo, robot, bubbles, space (Schroeder reverb).
- **Master:** a gentle roll-off above about 8 kHz (small ears resonate higher), then a look-ahead limiter at the
  grown-up's ceiling. A single note peaks well under the ceiling. Mashing all 27 keys with friends, echo, space and the
  drone on still never goes over it; `tests/` checks this.
- **Time:** a 24-ticks-a-beat clock in the audio interrupt, sample-accurate. It drives the groove, the loop, the
  arpeggio and the rocking drone.
- **Integers only** (the chip has no FPU). The lookup tables come from `tools/gen_tables.py`.

## Ideas for later

- **Tap tempo:** let the beat follow the child's own speed.
- **Velocity** from the rubber keys, as Charles Vestal's Velo firmware experiments with.
- **More of Montessori's bells:** an "order the bells from low to high" game.
- **A gallery of saved songs,** as Reggio-style documentation.
- **Hand-sign pictures** at the height of their pitch (Kodály).
- **Battery** shown as a sleepy, hungry friend. foma doesn't expose the battery ADC yet.
