# Research: interaction design for 3–5-year-olds, and music toys that work

This brief sums up research done for BeepBoop in November 2026. Direct page fetches were blocked, so the sources were read
through search extracts. Check the figures for the safety standards against the standards themselves before relying on
them.

## Five rules

1. **A toy, not a game; an instrument, not a jukebox.** Toca Boca's rule is "No rules, scores, timers or levels." Every
   sound comes from the child's hands.
2. **Every input gives sound and picture at once.** Sound within about 10 ms; the picture within a frame or two, and never
   more than 100 ms later.
3. **No wrong notes, no wrong turns, no wrong states.** Keys are scale-locked, knobs are clamped, and nothing can go
   silent or get stuck.
4. **Only concrete metaphors:** animals, size, colour, wobble, splash and speed. Never waveforms, numbers or text.
5. **Grown-ups own the limits:** the loudest volume, the scales, the sleep time, behind a gate a child won't open by
   accident.

## What 3–5-year-olds can and can't do

- **They can't read,** and navigate almost entirely by icons (NN/G, UXmatters).
- **They think concretely,** and **miss subtle feedback.** Under-6s "failed to notice" subtle cues, so expressions should
  be exaggerated (NN/G).
- **They can't troubleshoot.** If they get stuck they leave (NN/G), and they don't understand undo or redo.
- **They get lost in navigation.** In one study three of four children couldn't find Exit, and they didn't recognise a
  Home icon.
- **Repetition and predictability help them learn.**
- **Pure open-endedness can leave them asking "what do I do?"** Sago Mini added gentle invitations after playtests.
- **Modes cause errors** (Raskin). If a mode must persist, the whole screen should look different while it is on.

**What BeepBoop takes from this:** no text on kid screens, no menus and no navigation. Each control has one fixed job.
Effects that persist change the scene (robot lights, bubbles, stars). Nothing can be lost by one press except the loop
(HOME twice), which SAVE protects. After 20 seconds idle, a key starts to glow as an invitation.

## Products that get it right

| Product | What BeepBoop takes from it |
| --- | --- |
| Toca Band / Bandimal | A character stands for each timbre; any combination sounds good; the child solos over a band that keeps going |
| Toca Boca | Extreme input gets a *funny* reaction, never an error |
| Sago Mini | Freedom first, then a gentle invitation when the child stalls |
| Loopimal | Time is visible as a looping strip with a moving cursor; there must be a clear stop and start |
| Chrome Music Lab (Kandinsky, Song Maker) | Marks the child makes become characters that perform them; time runs from left to right |
| Blob Opera | The child controls one dimension and the system adds harmony (GLO "Friends") |
| OP-1 | Each encoder owns a colour that matches the on-screen element; the animation *is* the parameter |
| Pocket Operators | A small animated character makes the device feel alive |
| Patatap | Every key has its own sound and its own picture; one button swaps the whole world (SCL moods) |
| Incredibox | Celebrate discovery, not correctness |
| Bloom (Eno) | Mood worlds, a one-gesture clear, "evolve when idle" |
| Casio lighted keys / Lumi | Consistent note colours on screen and keys help; guided lessons get boring, so they are left out |
| Yamaha Remie, VTech | Parent volume limit; sleep that any key wakes |

## Discoverability with physical controls

- **Turning a knob explains it.** On the first detent, a large card shows the knob's metaphor and a meter, for about 1.5 s.
- **Clamp, don't wrap.** The one exception is "who's singing" (PRESETS), which goes round like a carousel. The ends of a
  range give a squash-and-bounce "bump".
- **The whole range takes about one turn, with no acceleration.**
- **Every knob position must sound good,** because 4-year-olds spend their time at the extremes.
- **The key strip on screen mirrors the 27 keys.**
- **Pitch is height; octave is size** (big is low). Preschoolers reliably link low pitch with big things (Mondloch &
  Maurer 2004).

## Safety and comfort

| Standard | Limit |
| --- | --- |
| ASTM F963-23 (US) | hand-held or table-top toys: 85 dB LAeq, 115 dB LCpeak; close-to-ear toys: 65 dB LAeq |
| EN 71-1 (EU) | hand-held or table-top: 80 dB LpA; close-to-ear: 60 dB |
| WHO-ITU H.870 | children's reference for personal audio: 75 dB(A) for 40 h a week |

**What BeepBoop does:**

- A **kid volume ceiling** (60 % by default; set by a grown-up) with a limiter, so many notes at once can't stack above it.
  Calibrate with an SPL meter if you can: aim for about 75–80 dB(A) at 50 cm on the speaker, and less on headphones.
- A **volume floor:** MASTER at zero gives a whisper, not silence, so a child can't get stuck.
- **Gentle treble:** FM modulation is capped and a gentle low-pass sits on the master output, because small ear canals
  resonate higher.
- **No flashing:** blinking lights stay at 3 per second or slower, and there are no full-screen colour flashes.
- **Sleep as a story:** the friend yawns, then falls asleep after the grown-up's sleep time; any key wakes them.
- **The grown-up gate:** hold two buttons that are far apart (HOME and GLO) for 3 s. Nothing shows for the first 1.5 s, so a
  watching child doesn't learn it.

## Characters, colour and timing

- **Exaggerated, friendly faces that never judge.** The face shows the quality of the sound (sleepy, dizzy, sparkly),
  never right or wrong.
- **High contrast and saturated colours,** always paired with shape or position.
- **Timing:** under 100 ms feels like *I* caused it. Musical control wants about 10 ms (Wessel & Wright). Note-on is
  handled first; drawing comes after.
- **Celebrations are short** (1–2 s), never block input, and never stop the music.

## Sources (read as search extracts)

nngroup.com/articles/children-ux-physical-development/ · nngroup.com/articles/kids-cognition/ ·
nngroup.com/videos/3-response-time-limits-interaction-design/ · uxmatters.com (colour and graphics for toddlers and
preschoolers) · developers.google.com/building-for-kids/designing-engaging-apps · developer.apple.com/app-store/parental-gates/ ·
tocaboca.com/magazine/open-ended-play/ · sagomini.com/article/sago-mini-letter-to-parents/ ·
commonsensemedia.org/app-reviews/loopimal-by-yatatoy · commonsensemedia.org/app-reviews/bandimal ·
medium.com/@activetheory/chrome-music-lab-making-kandinsky-7de5ab04f4fe · blog.google (Blob Opera) ·
teenage.engineering/guides/op-1/original/sequencers · en.wikipedia.org/wiki/Patatap · en.wikipedia.org/wiki/Incredibox ·
geekdad.com/2021/01/geekdad-review-lumi-keys/ · yamaha.com/en/tech-design/design/insights/id_126/ ·
cps.bureauveritas.com (ASTM F963-23 bulletin) · intertek.com.cn (EN 71-1) · who.int/publications/i/item/9789241515276 ·
asha.org/public/hearing/Noisy-Toys · w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html ·
raskincenter.org/ideas/modes-are-harmful/ · arxiv.org/pdf/2503.11562 (citing Wessel & Wright 2002)
