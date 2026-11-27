# Research: the FM-1, its SDKs and why BeepBoop builds on foma

## The hardware

The panel below is as M-VAVE's `fm1_open` SDK headers (`sdk/include/fm1.h`, `app/board/fm1_input.h`) and Felucca's code
describe it.

| Part | Details |
| --- | --- |
| Chip | JieLi AC791N (WL82), two pi32v2 cores, no FPU |
| Memory | 1 MiB SPI NOR, code runs in place. RAM is 96 KiB for the app plus about 336 KiB of "pool" |
| Keys | 27 on/off silicone keys, F3–G5: 16 white below, 11 black above. No velocity. One LED each |
| Buttons | 14, each with an LED. Above the keys, beside the screen: FX SCL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY REC. Under the left knobs: OCT− OCT+ |
| Encoders | 7 endless, detented, no push: SELECT, ALGORITHM, PRESETS (left 2×2 cluster with MASTER) and KNOB 1–4 (a row to the right of the screen) |
| MASTER | an analogue pot, the volume |
| Screen | 240×240 RGB565 TFT on SPI. A full repaint takes about 60–80 ms |
| Audio | I2S codec, 24-bit, about 44.1 kHz. Speaker and headphone jack |
| I/O | USB-C (MIDI, audio), TRS MIDI in, Bluetooth |

## The software options

| Option | What it is | For BeepBoop |
| --- | --- | --- |
| **M-VAVE FM1 Open** ([m-vave/fm1_open](https://github.com/m-vave/fm1_open)) | Official open APP sources (GPLv3 + SDK linking exception) on a **binary** engine library. Builds only on Windows with the JieLi 2.5.3 toolchain | A closed binary blob and Windows-only builds |
| **Felucca** ([hugelton/Felucca](https://github.com/hugelton/Felucca)) | The open platform most community firmwares descend from: 13 engines, sequencer, web installer and emulator | A whole groovebox, more than we need |
| **Dinghy** ([zvenson/dinghy](https://github.com/zvenson/dinghy)) | Felucca's plumbing with a 4-voice sine on top | A good base |
| **fm1-base** ([charlesvestal/fm1-base](https://github.com/charlesvestal/fm1-base)) | On felucca-bsp (MPL-2.0), with a host simulator and browser emulator | A good base |
| **foma** ([konsumer/foma](https://github.com/konsumer/foma)) | Dinghy made smaller: `setup()` / `loop()` / `audio()` like an Arduino sketch, a WebAssembly emulator built with plain clang, a Docker toolchain, and CI that publishes the installer and emulator to GitHub Pages | **Chosen** |

**Why foma:**

- All of it is source; it vendors Felucca's platform, the most proven on real units.
- The OCT− USB rescue is built in.
- The emulator builds with the stock clang/wasm-ld that is already in a Linux container.
- The API is small enough to read in one sitting (`platform/fm1.h`).
- It has guards that refuse builds that could brick a unit: no floats, nothing calling into the ROM, nothing too big.

BeepBoop vendors foma at commit `885100f027356014b42a1d9c7d9902eb3ac41801` (9 November 2026) and removes
`platform/mvave` (M-VAVE's binary SDK), which it doesn't use.

**BeepBoop's changes to the platform (marked `BeepBoop` in the code):**

- `master_floor()`: the MASTER knob never fully mutes, so a child can't get stuck in silence.
- `screen_pending()`, and the screen sends at most 24 rows per pass of `loop()`. A full-screen redraw takes about 80 ms;
  this way it never holds up key scanning for more than about 8 ms.
- `tools/build.py --web`: builds only the emulator with the system clang, for development without the JieLi toolchain.

## Prior art: firmwares for children

| Firmware | Good | Missing for a 4-year-old |
| --- | --- | --- |
| [Rainbow mode](https://github.com/joshbartlettband-web/felucca-rainbow) | Real piano layout, note colours, a volume cap, a hidden grown-up mode | 8 key *modes* on a free-spinning encoder, so keys change behaviour or go silent in games. Lots of text. Black keys clash with the beat. Effects are gags. No legend for the knobs |
| [PurpleMonkey](https://github.com/Quixotic7/PurpleMonkeyFM1) | No menus, pentatonic, a lovely animated pet | Keys are remapped, so nothing carries over to a piano. A–Z on the keys. No volume cap. Half the buttons do nothing |
| [FoMni](https://github.com/charlesvestal/fm1-fomni) | An Omnichord: any strum fits | An adult interface |

**BeepBoop combines the best of these:**

- Rainbow's real layout and colours, with PurpleMonkey's "every key fits", by snapping out-of-scale keys to the scale.
- Lit keys that show the scale.
- **Every** button and knob does something.
- A permanent on-screen legend of what each knob does.
- A volume cap *and* floor.
- No canned songs.

## Building

| What | How |
| --- | --- |
| Emulator | `python3 tools/build.py --web` with any clang that has the wasm32 target |
| Device package (`.fwsc`) | JieLi's Linux pi32v2 toolchain. `./fm1 build` runs it in the `konsumer/foma-toolchain` Docker image, and the GitHub Actions workflow does the same on every push |
| Install | from Chrome or Edge on the published page (Install tab), or `./fm1 flash` |
| Back to stock | the page's Rescue tab, or M-VAVE's updater |
| Unit won't start | hold OCT− while switching on: the USB rescue |

Sources: github.com/m-vave/fm1_open · github.com/hugelton/Felucca (BUILDING.md, docs/controls.jpg) ·
github.com/cicloid/awesome-fm-1 · github.com/konsumer/foma · synthtopia.com (FM1 Open announcement, October 2026)
