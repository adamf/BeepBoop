# BeepBoop

**A real instrument for a four-year-old**: firmware for the [M-VAVE FM-1](https://www.m-vave.com/product?id=fm-1)
pocket synthesizer.

Every key, knob and button does something you can hear *and* see at once. The keys stay where a piano has them and play
their real pitch, but keys outside the scale go dark and borrow the nearest lit note, so there are no wrong notes.

Thirty-nine friends each sing in their own sound, and switching between them is half the fun:

- **Real recorded instruments:** piano, harp, marimba, xylophone, glockenspiel, vibraphone, kalimba, chimes, harpsichord,
  violins, pizzicato, flute, clarinet, ocarina, harmonica, saxophone, trumpet, a singing wine glass.
- **Synth voices:** music box, electric piano, guitar, banjo, tuba, organ, a choir, theremin, chiptune and more.
- **Seven drum kits:** a real kit, world percussion, the orchestra's percussion drawer, a drum machine, video-game drums,
  the kitchen (pots, pans, a grater, glasses) and space noises. A drum called Boom keeps the beat. Your own playing becomes a loop. A parrot
sings your tune back to you. Nothing is canned: every note comes from the child's hands.

![A tour of BeepBoop's screens](docs/img/tour.png)

## What does what

Every knob and button changes the sound of every friend, and the tests check it.

| | For the child | Under the hood | With a drum friend |
| --- | --- | --- | --- |
| **Keys** | play the friend | real pitch; dark keys borrow the nearest lit note (Orff "bars off") | every key a drum, big ones on the left |
| **OCT− / OCT+** | bigger friend / smaller friend | octave down / up | bigger, lower drums / smaller, higher ones |
| **MASTER** | louder / softer | volume, from a whisper to the grown-up's ceiling | |
| **SELECT** | snail … rabbit | tempo 70–160 BPM; with the band stopped, a bar of the groove plays so you hear it | |
| **PRESETS** | who's singing | 39 friends, round and round (below). The new friend slides in and says hello; keys you're holding change costume to the new voice; friends in the loop stand on stage as a band | |
| **ALGORITHM** | Boom's hat | 8 grooves, including a waltz in 3/4, each on its own kit; with the band stopped, a bar plays | Boom plays this friend's kit |
| **KNOB1** | wobble | vibrato (the guitar's string too) | wobbly drums |
| **KNOB2** | bright | tone | darker or brighter drums |
| **KNOB3** | echo | ping-pong echo in time with the tempo | |
| **KNOB4** | long | decay and release | choked short or ringing on |
| **PLAY** | the band | drums + loop | |
| **REC** | make a loop | record a layer (up to 4; with a 5th, the oldest falls off). Pressed during a take: another layer straight after | |
| **HOME** | shh! | everything back to calm; again: sweep the loop away | |
| **SAVE** | keep my song | loop + settings to flash (only rewritten if something changed) | |
| **ARP** | bouncy | arpeggiator | hold a drum: a roll |
| **SEQ** | Echo buddy | call and response: the parrot sings your phrase back, or answers it | the parrot drums it back |
| **FX** | magic | robot · bubbles · space | |
| **SCL** | mood | scale and world: happy, rainy, spooky (+ more if a grown-up opens them) | tunes the drums: rainy lower, sunny higher |
| **ENV** | hum | drone (bordun), then rocking, then off | |
| **LFO** | slide | sustained sounds glide from note to note; struck and plucked ones scoop up into each note | pew: each hit drops in pitch |
| **EDIT** | find the note | the bell rings a note, you find it on the keys. No score, no buzzer | (the bell needs notes: a melodic friend steps in) |
| **GLO** | friends sing too | every note becomes a chord | a second drummer joins in (a flam) |
| **HOME + GLO for 3 s** | (grown-ups only) | volume ceiling, scales, key, loop timing, loop length, sleep, MIDI out, erase song | |

A knob at the end of its range bumps on the screen and makes a little "bonk".

Lit keys show the scale. Each toggle button lights while it's on. The strip across the top of the screen shows the four
knobs in the same order as on the panel, with how far each is turned.

### The friends

![All 39 friends](docs/img/friends.png)

| | Friends and their sounds |
| --- | --- |
| Keys and mallets | kitty (music box, FM) · penguin (piano\*) · fox (electric piano, FM) · owl (harpsichord\*) · frog (marimba\*) · turtle (xylophone\*) · mouse (glockenspiel\*) · seal (vibraphone\*) · hedgehog (kalimba\*) · deer (hand chimes\*) · jellyfish (singing wine glass\*) · unicorn (sparkly bells, FM) |
| Strings | bunny (guitar, plucked string) · giraffe (harp\*) · bee (violins\*) · spider (pizzicato\*) · horse (banjo, plucked string) |
| Winds and brass | bird (flute\*) · duck (clarinet\*) · chick (ocarina\*) · pig (harmonica\*) · cool cat (saxophone\*) · lion (trumpet\*) · bear (tuba, FM) · elephant (organ) |
| Voices | sheep (choir "aah") · cow (low "ooh") |
| Synths | robot (chiptune) · ghost (theremin) · whale (soft pad) · dino (growly bass) · dragon (big lead) |
| Drum kits | octopus (world percussion\*: congas, bongos, cajon, darbuka, claves, agogo, guiro, ...) · hippo (orchestra\*: timpani, gong, bells, ratchet, slapstick, siren, train whistle, ...) · dog (drum machine: 808-style, synthesised) · hamster (video-game drums) · raccoon (the kitchen: pots, pans, a grater, glasses, something boiling) · alien (zaps, boings, pops, whooshes, bubbles) · monkey (a real drum kit\*) |

\* real recordings from Versilian Studios' public-domain (CC0) libraries, VCSL and VSCO-2-CE: 79 recordings, stored as
4-bit ADPCM in 364 KiB of flash. Each recording has its pitch measured, and sustained sounds loop where they're steady.
The sources are listed in [docs/SAMPLES.md](docs/SAMPLES.md), and `tools/samples.py` rebuilds them.

The ideas, and the research behind them, are in [docs/DESIGN.md](docs/DESIGN.md). The research briefs are in
[docs/research/](docs/research/): Montessori, Orff, Kodály and Gordon in `pedagogy.md`; interaction design for 3–5-year-olds
and toy safety limits in `kid-ux.md`; the FM-1, its SDKs and the other kids' firmwares in `platform.md`.

## Try it

![BeepBoop in the browser emulator](docs/img/emulator.png)

The browser emulator runs the same C code compiled to WebAssembly. Use your computer keys as the FM-1's keys
(Z X C V … for the white keys, S D F … for the black ones) and drag or scroll the knobs.

```sh
python3 tools/build.py --web                      # the emulator, with any clang that has the wasm32 target
python3 -m http.server -d build/web 8000          # then open http://localhost:8000 and press "Switch on"
```

With Docker, `./fm1 dev` does both and rebuilds when you save.

## Build the firmware

The FM-1 build needs JieLi's pi32v2 toolchain (Linux x86-64). The [foma](https://github.com/konsumer/foma) Docker image
has it:

```sh
./fm1 build        # build/beepboop-0.1.fwsc
```

GitHub Actions runs the same build on every push. On `main` it also publishes the emulator and installer to GitHub
Pages, and a `v*` tag makes a release with the `.fwsc`.

## Install

1. Get `beepboop-0.1.fwsc` (a build, a release, or the `beepboop-fwsc` download on a GitHub Actions run), then any of:
   - M-VAVE's own **M-UPGRADE** updater: choose the file.
   - The built page (Pages, or `./fm1 dev`) in Chrome or Edge: the **Install** tab.
   - `./fm1 flash beepboop-0.1.fwsc` (macOS, Linux).
2. Your FM-1 should be on M-VAVE's V15 firmware first, as for every community firmware.
3. **Back to stock:** the **Rescue** tab installs M-VAVE's V15, or use M-VAVE's own updater.
4. **If it won't start:** hold **OCT−** while switching it on (the USB rescue), then install again.

> **Installing custom firmware is at your own risk.** FM-1s sold since autumn 2026 have a different flash chip; foma's
> platform accepts it, but read the [awesome-fm-1 recovery notes](https://github.com/cicloid/awesome-fm-1) before you
> flash anything. Please check that the package identity in `firmware.json` (`FM-1_44`) isn't taken on the
> [FM-1 Firmware Hub](https://thefirmwarehub.com/) before you share builds.

**For grown-ups:** set **LOUDEST** on the grown-up page (HOME + GLO, 3 s) before handing it over, especially with
headphones. The default is 60 %. Toy standards allow 80–85 dB(A) for table-top toys; aim lower for headphones (WHO:
75 dB(A) for children).

## Develop

```
src/           BeepBoop (MIT)
  main.c       the panel: keys, knobs, buttons, games, lights, the grown-up page, saving
  synth.c      the sound and the timing: voices, drums, effects, limiter, band, loop, arpeggio, echo, drone
  music.c      scales and snapping, colours, the grooves
  friends.c    who's who: the 39 friends (register, kit, looks) and the 7 drum kits
  samples.c    the recordings (generated by tools/samples.py; CC0)
  scene.c      the screen: worlds, friends, Boom, bubbles, cards, the legend, the keys
  gfx.c        shapes (integers only)
  tables.h     lookup tables (tools/gen_tables.py)
platform/      foma (GPL-3.0): Felucca's FM-1 platform, the emulator side, the API (platform/fm1.h)
tests/         the firmware on a pretend FM-1: scenarios, sanitizers, pictures and sounds
web/           the emulator, installer and rescue page (foma's)
```

```sh
tests/run_tests.sh           # 1300+ checks under ASan/UBSan, then the emulator build
tests/run_tests.sh --shots   # also every screen (PNG) and every friend and groove (WAV) into build/shots
```

The tests drive the real `setup()` / `loop()` / `audio()` the way a child would. They check:

- every key in every mood lands in the scale
- every friend is heard, and every key of every drum kit
- every knob and button audibly changes every friend's sound (13 controls x 39 friends, from the same start)
- mashing all 27 keys with everything on stays under the volume ceiling
- the knobs clamp
- loops record, layer and fall off
- the Echo buddy answers
- Find-the-note works and hints
- HOME tidies, and the grown-up gate holds
- songs survive a power cycle
- the friend sleeps and wakes

**The chip's rules:** integers only (no FPU), no 64-bit division, `audio()` short and never touching flash or the screen.
See [foma's README](https://github.com/konsumer/foma#the-rules-of-the-chip).

## License

BeepBoop's own code (`src/`, `tests/`, `tools/gen_tables.py`, `tools/samples.py`, `tools/ppm2png.py`, `docs/`) is
MIT. The recordings in `src/samples.c` are CC0 (public domain). The platform it builds
on is GPL-3.0-only, so **the firmware you build is GPL-3.0-only**. See [LICENSING.md](LICENSING.md).

"M-VAVE" and "FM-1" are trademarks of their owners. This project is not made or endorsed by them.
