#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""BeepBoop's recorded instruments and drums: real recordings from Versilian Studios' CC0 libraries, made small
enough for the FM-1's flash.

  python3 tools/samples.py [--cache DIR]      -> src/samples.c, src/samples.h, docs/SAMPLES.md

Every source is public domain (CC0 1.0):
  VCSL       https://github.com/sgossner/VCSL         (Versilian Community Sample Library)
  VSCO-2-CE  https://github.com/sgossner/VSCO-2-CE    (VS Chamber Orchestra 2, Community Edition)

The libraries are cloned without their audio (--filter=blob:none) and only the files below are fetched. Each is
trimmed, given a loop if it sustains (an exact number of periods, crossfaded), resampled to 16 or 22.05 kHz (BeepBoop
rolls off above ~8 kHz anyway: small ears), and stored as 4-bit IMA ADPCM, a quarter the size of 16-bit samples. The
pitch of every melodic sample is measured, not taken from its file name. Needs numpy.
"""

import argparse
import math
import re
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
REPOS = {"VCSL": "https://github.com/sgossner/VCSL.git", "VSCO": "https://github.com/sgossner/VSCO-2-CE.git"}

# name: (repo, directory, [file regex per zone], kind, seconds, rate)
#   kind: "one" (plays out and fades), "loop" (sustains while held), "hit" (a drum)
MELODIC = [
  ("PIANO", "VCSL", "Grand Piano, Kawai/Sustains", [r"_C3_v2_rr1", r"_C4_v2_rr1", r"_C5_v2_rr1"], "one", 1.0, 16000),
  ("HARP", "VCSL", "Concert Harp", [r"_A2_mf1", r"_A4_mf1"], "one", 0.8, 16000),
  ("MARIMBA", "VCSL", "Struck Idiophones/Marimba", [r"_C2_med_01", r"_C4_med_01"], "one", 0.8, 16000),
  ("XYLO", "VCSL", "Xylophone", [r"Hard_C5_pp_01", r"Hard_C6_pp_01"], "one", 0.5, 16000),
  ("GLOCK", "VCSL", "Struck Idiophones/Glockenspiel", [r"medium_C5_01", r"medium_C6_01"], "one", 0.8, 16000),
  ("VIBES", "VCSL", "Struck Idiophones/Vibraphone", [r"Vibes_hard_A2_v2_rr1", r"Vibes_hard_A4_v2_rr1"], "one", 0.8, 16000),
  ("KALIMBA", "VCSL", "Kalimba, Kenya", [r"_B3_k12_vl3", r"_A4_k1_vl3"], "one", 0.7, 16000),
  ("CHIMES", "VCSL", "Hand Chimes", [r"sus_C4_r01", r"sus_C5_r01"], "one", 0.8, 16000),
  ("HARPSI", "VCSL", "Harpsichord, Flemish", [r"HarpsiRH_HighRel_Far_C#4_rr1", r"HarpsiRH_HighRel_Far_C6_rr1"], "one", 0.8, 16000),
  ("STRINGS", "VSCO", "Violin Section/susVib", [r"_A3_v1", r"_B4_v1"], "loop", 0.7, 16000),
  ("PIZZ", "VSCO", "Violin Section/Pizz", [r"_A3_v1_rr1", r"_E4_v1_rr1"], "one", 0.5, 16000),
  ("FLUTE", "VSCO", "Flute/susvib", [r"_C4_v1_1", r"_C5_v1_1"], "loop", 0.6, 16000),
  ("CLARINET", "VSCO", "Clarinet/susLong", [r"_A#2_v2_rr1", r"_A#3_v2_rr1"], "loop", 0.6, 16000),
  ("TRUMPET", "VSCO", "Trumpet/sus", [r"_C3_v3_rr1", r"_A4_v3_rr1"], "loop", 0.6, 16000),
  ("OCARINA", "VCSL", "Ocarina, Typical", [r"StdOcarina_Sus_A3_rel", r"StdOcarina_Sus_A4_rel"], "loop", 0.6, 16000),
  ("HARMONICA", "VCSL", "Harmonica-Hohner-Special20-C", [r"_Normal_rel_C4\.", r"_Normal_rel_C5\."], "loop", 0.6, 16000),
  ("SAX", "VCSL", "Tenor Saxophone/Non-Vibrato", [r"_A#2_vl2_rr1", r"_A#3_vl2_rr1"], "loop", 0.6, 16000),
  ("GLASS", "VCSL", "Wine Glasses", [r"glass3_A#4_Slow_1"], "loop", 0.6, 16000),
]
DRUMS = [
  # the acoustic kit
  ("KICK", "VCSL", "Bass Drum 1", r"BDrumNew_hit_v5_rr1", 0.35, 16000),
  ("SNARE", "VCSL", "Snare Drum, Modern 1", r"Snare2_HitNS_v4_rr1", 0.3, 22050),
  ("HAT", "VCSL", "Hi-Hat Cymbal", r"HiHat_HitC_v2_rr1", 0.12, 22050),
  ("HATO", "VCSL", "Hi-Hat Cymbal", r"HiHat_HitO_rr1", 0.5, 22050),
  ("TOMHI", "VCSL", "Tom 1/", r"TomH_HitM_v3_rr1", 0.4, 16000),
  ("TOMLO", "VCSL", "Tom 2/", r"TomL_HitM_v3_rr1", 0.45, 16000),
  ("CRASH", "VCSL", "Suspended Cymbal 1", r"susCymb1_hit_mp1", 0.6, 22050),
  ("CLAP", "VCSL", "Idiophones/Claps/", r"Clap_rr1", 0.25, 22050),
  # the world kit
  ("CONGA", "VCSL", "Membranophones/Conga", r"Conga_HitN_v2_rr1", 0.3, 16000),
  ("CONGASLAP", "VCSL", "Membranophones/Conga", r"Quinto_HitFM1_v2_rr1", 0.25, 16000),
  ("BONGOHI", "VCSL", "Bongos", r"BongoH_Hit1_v2_rr1", 0.25, 16000),
  ("BONGOLO", "VCSL", "Bongos", r"BongoL_Hit1_v2_rr1", 0.25, 16000),
  ("CAJON", "VCSL", "Cajon", r"Cajon_hit1_f_rr1", 0.3, 16000),
  ("CAJONSLAP", "VCSL", "Cajon", r"Cajon_hit2_f_rr1", 0.25, 16000),
  ("DARBUKA", "VCSL", "Darbuka", r"Darbuka_1_hit_vl2_rr1", 0.3, 16000),
  ("FRAME", "VCSL", "Frame Drum", r"HDrumL_Hit_v2_rr1", 0.4, 16000),
  ("LOGHI", "VCSL", "Slit Drum", r"LogDrumHi_MedM_v2", 0.4, 16000),
  ("LOGLO", "VCSL", "Slit Drum", r"LogDrumLo_MedM_v2", 0.45, 16000),
  ("CLAVES", "VCSL", "Struck Idiophones/Claves", r"Claves1_Hit_v2", 0.15, 16000),
  ("COWBELL", "VCSL", "Cowbells", r"Cowbell1_Hit_v3", 0.3, 22050),
  ("AGOGOHI", "VCSL", "Agogo Bells", r"Agogo_High_v2", 0.3, 22050),
  ("AGOGOLO", "VCSL", "Agogo Bells", r"Agogo_Low_v2", 0.3, 22050),
  ("TAMB", "VCSL", "Tambourine 1", r"Tamb1_Hit_v2", 0.35, 22050),
  ("SHAKER", "VCSL", "Shaker, Small", r"Mid_ShakerDouble_Down_rr1", 0.25, 22050),
  ("GUIRO", "VCSL", "Guiro", r"Guiro_Hit_rr1", 0.4, 16000),
  ("CABASA", "VCSL", "Cabasa", r"Cabasa1_Hit_rr1", 0.3, 22050),
  ("WOODBLOCK", "VCSL", "Woodblock", r"wood_click_mp", 0.15, 16000),
  ("TRIANGLE", "VCSL", "Triangles", r"triangle1_hit_mp\.", 0.45, 22050),
  ("SLEIGH", "VCSL", "Sleigh Bells", r"Sleighbells_Hit_rr1", 0.45, 22050),
  ("VIBRASLAP", "VCSL", "Vibraslap", r"vibraslap_rr1", 0.7, 16000),
  # the orchestra and the funny noises
  ("TIMPANI", "VCSL", "Timpani 1", r"Timpani1_Hit_v3_rr3", 0.8, 16000),
  ("GONG", "VCSL", "Gong 1", r"gong_mf", 0.7, 16000),
  ("ANVIL", "VCSL", "Anvil", r"Anvil_Hit1_v2", 0.4, 22050),
  ("SLAPSTICK", "VCSL", "Slapstick", r"slapstick_rr1", 0.2, 16000),
  ("RATCHET", "VCSL", "Ratchet", r"Ratchet1_Fast_rr1", 0.5, 16000),
  ("FLEXATONE", "VCSL", "Flexatone", r"flexatone_fast", 0.6, 16000),
  ("BELLTREE", "VCSL", "Bell Tree", r"BellTree_Stroke_1_", 0.5, 22050),
  ("WINDCHIME", "VCSL", "Mark Trees", r"windchimes_fastAsc1", 0.6, 22050),
  ("TRAIN", "VCSL", "Train Whistle", r"Main_TrainMed_Short", 0.5, 16000),
  ("SIREN", "VCSL", "Siren", r"Main_SirenWhistle-005", 0.6, 16000),
  ("TUBEBELL", "VCSL", "Tubular Bells 1", r"chimes_C4_p_rr1", 0.7, 16000),
  ("FINGERCYM", "VCSL", "Finger Cymbals", r"Fing_Cymb", 0.5, 22050),
  ("OCEAN", "VCSL", "Ocean Drum", r"OceanDrum_Sus_1", 0.6, 16000),
]
NOTE = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}

# ---- IMA ADPCM (the decoder here is the firmware's, bit for bit)
STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
         130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
         1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
         7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]


def adpcm_encode(pcm, loop_start):
  """-> bytes (low nibble first), the state at loop_start"""
  pred, idx = int(pcm[0]), 0
  out, nib_prev, loop_state = bytearray(), None, (int(pcm[0]), 0)
  for i, x in enumerate(pcm):
    if i == loop_start:
      loop_state = (pred, idx)
    step = STEPS[idx]
    d = int(x) - pred
    nib = 8 if d < 0 else 0
    d = abs(d)
    diff = step >> 3
    if d >= step:
      nib |= 4
      d -= step
      diff += step
    if d >= step >> 1:
      nib |= 2
      d -= step >> 1
      diff += step >> 1
    if d >= step >> 2:
      nib |= 1
      diff += step >> 2
    pred = max(-32768, min(32767, pred - diff if nib & 8 else pred + diff))
    idx = max(0, min(88, idx + IDX[nib & 7]))
    if nib_prev is None:
      nib_prev = nib
    else:
      out.append(nib_prev | nib << 4)
      nib_prev = None
  if nib_prev is not None:
    out.append(nib_prev)
  return bytes(out), loop_state, int(pcm[0])


# ---- audio
def read_wav(p):
  with wave.open(str(p)) as w:
    ch, sw, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
    raw = w.readframes(n)
  if sw == 2:
    a = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768
  elif sw == 3:
    b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
    a = ((b[:, 0] | b[:, 1] << 8 | b[:, 2] << 16) << 8 >> 8).astype(np.float64) / 8388608
  elif sw == 4:
    a = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2147483648
  else:
    raise SystemExit(f"{p}: {sw * 8}-bit WAV")
  return a.reshape(-1, ch).mean(axis=1), sr


def resample(x, sr, to):
  if sr == to:
    return x
  pad = 2048
  y = np.concatenate([np.zeros(pad), x, np.zeros(pad)])
  n = int(round(len(y) * to / sr))
  spec = np.fft.rfft(y)
  keep = n // 2 + 1
  spec = spec[:keep] if keep <= len(spec) else np.concatenate([spec, np.zeros(keep - len(spec))])
  r = np.fft.irfft(spec, n) * (n / len(y))
  p = int(round(pad * to / sr))
  return r[p : p + int(round(len(x) * to / sr))]


def f0(x, sr):
  """the fundamental of a steady stretch (autocorrelation), Hz, or 0"""
  n = min(len(x), int(sr * 0.25))
  seg = x[len(x) // 5 : len(x) // 5 + n] if len(x) > n * 2 else x[:n]
  seg = seg - seg.mean()
  if len(seg) < 512 or not seg.any():
    return 0
  ac = np.fft.irfft(np.abs(np.fft.rfft(seg, 2 * len(seg))) ** 2)[: len(seg)]
  lo, hi = int(sr / 2000), int(sr / 40)
  if hi >= len(ac):
    return 0
  k = lo + int(np.argmax(ac[lo:hi]))
  for div in (2, 3, 4):  # a peak at a multiple of the period: take the period
    kk = int(round(k / div))
    if kk > lo and ac[kk] > 0.9 * ac[k]:
      k = kk
  if 0 < k < len(ac) - 1:  # parabolic refinement
    a, b, c = ac[k - 1], ac[k], ac[k + 1]
    den = a - 2 * b + c
    k = k + (0.5 * (a - c) / den if den else 0)
  return sr / k if k else 0


def name_note(fname):
  m = re.search(r"(?<![A-Za-z])([A-G]#?)(-?\d)(?!\d)", fname)
  return NOTE[m[1]] + 12 * (int(m[2]) + 1) if m else None


SKIP = {"STRINGS": 0.12}
LOOP_RMS = {"STRINGS": 0.42, "HARMONICA": 0.36}  # how loud a sustained sound sits (default 0.3)  # a slow bow: start where it sings, so a quick tap sounds


def trim(x, seconds, sr, kind, skip=0.0):
  thr = 10 ** (-40 / 20) * np.abs(x).max()
  start = int(np.argmax(np.abs(x) > thr))
  start = max(0, start - int(sr * 0.002)) + int(skip * sr)
  x = x[start : start + int(seconds * sr)]
  if kind != "loop":  # fade the tail out
    f = max(16, len(x) // 5)
    x = x.copy()
    x[-f:] *= np.linspace(1, 0, f) ** 2
  x = x.copy()
  x[: int(sr * 0.001)] *= np.linspace(0, 1, int(sr * 0.001))  # no click at the start
  return x


def steady_end(x, sr):
  """where the note stops being steady (some recordings end in their release): the last 20 ms window still at half
  the loudest"""
  w = int(sr * 0.02)
  env = np.array([np.sqrt(np.mean(x[i : i + w] ** 2)) for i in range(0, len(x) - w, w)])
  if not len(env):
    return len(x)
  last = int(np.nonzero(env >= 0.5 * env.max())[0][-1])
  return min(len(x), (last + 1) * w)


def make_loop(x, sr, hz):
  """a loop where the note is steady: a whole number of periods, the end crossfaded into what comes before the start"""
  period = sr / hz if hz else sr / 220
  periods = max(1, int(round(0.12 * sr / period)))
  length = int(round(periods * period))
  length += length & 1
  x = x[: max(steady_end(x, sr), 2 * length + 2)]
  end = len(x) - (len(x) & 1)
  start = end - length
  start -= start & 1
  end = start + length
  xf = min(length, start)
  y = x[:end].copy()
  w = np.linspace(0, 1, xf)
  y[end - xf : end] = x[end - xf : end] * (1 - w) + x[start - xf : start] * w
  return y, start, end


def fetch(cache, repo, directory, regex):
  files = (cache / f"{repo}.files").read_text().splitlines()
  cands = [f for f in files if directory in f and f.lower().endswith(".wav") and re.search(regex, f.split("/")[-1])]
  if not cands:
    raise SystemExit(f"no file for {repo} {directory} {regex}")
  path = sorted(cands, key=len)[0]
  local = cache / repo / path
  if not local.exists():
    subprocess.run(["git", "-C", str(cache / repo), "checkout", "HEAD", "--", path], check=True, capture_output=True)
  return path, local


def clone(cache):
  cache.mkdir(parents=True, exist_ok=True)
  for repo, url in REPOS.items():
    if not (cache / repo).exists():
      subprocess.run(["git", "clone", "-q", "--filter=blob:none", "--no-checkout", "--depth", "1", url, str(cache / repo)], check=True)
    lst = cache / f"{repo}.files"
    if not lst.exists():
      lst.write_text(subprocess.run(["git", "-C", str(cache / repo), "ls-tree", "-r", "--name-only", "HEAD"], check=True,
                                    capture_output=True, text=True).stdout)


def main():
  ap = argparse.ArgumentParser()
  ap.add_argument("--cache", default=str(ROOT / "build" / "cc0"), help="where the libraries are cloned")
  a = ap.parse_args()
  cache = Path(a.cache)
  clone(cache)
  data = bytearray()
  samples, sets, credits = [], [], []

  def add(name, x, sr, root, kind, src):
    if kind == "loop":
      x, ls, le = make_loop(x, sr, 440 * 2 ** ((root - 69) / 12))
    else:
      ls, le = 0xFFFFFFFF, len(x)
    if kind == "loop":  # as loud as it sustains (a section's odd peak shouldn't make the whole note quiet)
      rms = np.sqrt(np.mean(x[ls:le] ** 2))
      x = x * (LOOP_RMS.get(name, 0.3) / max(1e-9, rms))
      a = np.abs(x)  # a loud attack is rounded off (a soft knee from 0.7), not the whole note turned down
      x = np.where(a > 0.7, np.sign(x) * (0.7 + 0.28 * np.tanh((a - 0.7) / 0.28)), x)
    else:
      x = x / max(1e-9, np.abs(x).max()) * 0.92
    pcm = np.clip(np.round(x * 32767), -32768, 32767).astype(np.int32)
    enc, (lp, li), first = adpcm_encode(pcm, ls if ls != 0xFFFFFFFF else -1)
    while len(data) % 4:
      data.append(0)
    samples.append(dict(name=name, offset=len(data), len=len(pcm), ls=ls, le=le, rate=sr, root=root, lp=lp, li=li, first=first))
    data.extend(enc)
    credits.append((name, src))

  for name, repo, d, zones, kind, secs, rate in MELODIC:
    first = len(samples)
    got = []
    for z in zones:
      path, local = fetch(cache, repo, d, z)
      x, sr = read_wav(local)
      x = trim(x, secs + (0.3 if kind == "loop" else 0), sr, kind, SKIP.get(name, 0.0))
      hz = f0(x, sr)
      named = name_note(path.split("/")[-1])
      measured = 69 + 12 * math.log2(hz / 440) if hz and hz > 0 else None
      got.append((path, x, sr, named, measured))
    # The libraries number octaves their own way (even instrument to instrument), and mallets' overtones fool the
    # measurement: the octave offset comes from the zones that measure cleanly, the note from the name
    votes = [o for _, _, _, n, m in got if m is not None for o in (-12, 0, 12, 24) if abs(n + o - m) <= 0.6]
    offset = max(set(votes), key=votes.count) if votes else 12
    for path, x, sr, named, measured in got:
      root = named + offset
      flag = "" if measured is not None and abs(root - measured) <= 0.6 else "  (by the name)"
      print(f"  {name:9s} {path.split('/')[-1]:44s} root {root:3d} measured {'%.2f' % measured if measured else '-'}{flag}")
      add(name, resample(x, sr, rate), rate, root, kind, f"{repo}: {path}")
    sets.append((name, first, len(samples) - first, kind))
  for name, repo, d, regex, secs, rate in DRUMS:
    first = len(samples)
    path, local = fetch(cache, repo, d, regex)
    x, sr = read_wav(local)
    add(name, resample(trim(x, secs, sr, "hit"), sr, rate), rate, 60, "hit", f"{repo}: {path}")
    sets.append((name, first, 1, "hit"))

  words = np.frombuffer(bytes(data) + b"\0" * (-len(data) % 4), dtype="<u4")
  c = [
    "/* SPDX-License-Identifier: CC0-1.0 */",
    "/* Generated by tools/samples.py from Versilian Studios' CC0 libraries (VCSL, VSCO-2-CE): do not edit.",
    " * 4-bit IMA ADPCM, low nibble first, as little-endian words (in decimal). Sources: docs/SAMPLES.md */",
    '#include "samples.h"',
    "",
    "const sample_t SAMPLE[SAMPLE_COUNT] = {",
  ]
  for s in samples:
    rq = round(s["rate"] / 44100 * 65536)
    c.append(f"  {{{s['offset']}u, {s['len']}u, {s['ls']}u, {s['le']}u, {rq}u, {s['root']}, {s['li']}, {s['lp']}, {s['first']}}}, /* {s['name']} */")
  c.append("};")
  c.append("const sample_set_t SAMPLE_SET[SS_COUNT] = {")
  for name, first, n, kind in sets:
    c.append(f"  {{{first}, {n}}}, /* {name} ({kind}) */")
  c.append("};")
  c.append(f"const uint32_t SAMPLE_WORDS[{len(words)}] FLASHDATA = {{")
  for i in range(0, len(words), 8):
    c.append("  " + ", ".join(f"{w}u" for w in words[i : i + 8]) + ",")  # (decimal: no hex that looks like a register)
  c.append("};")
  (ROOT / "src" / "samples.c").write_text("\n".join(c) + "\n")

  h = [
    "/* SPDX-License-Identifier: MIT */",
    "/* Generated by tools/samples.py: do not edit. The recorded instruments and drums (CC0, docs/SAMPLES.md) */",
    "#ifndef BB_SAMPLES_H",
    "#define BB_SAMPLES_H",
    "#include <stdint.h>",
    "",
    "/* on the FM-1 the recordings live in their own flash section (platform/app.ld), not among the code */",
    "#if defined(__wasm__) || defined(BB_HOST)",
    "#define FLASHDATA",
    "#else",
    '#define FLASHDATA __attribute__((section(".flashdata")))',
    "#endif",
    "",
    "typedef struct {",
    "  uint32_t offset;           /* bytes into SAMPLE_WORDS */",
    "  uint32_t len;              /* samples */",
    "  uint32_t loop_start;       /* 0xFFFFFFFF: plays once */",
    "  uint32_t loop_end;",
    "  uint16_t rate_q16;         /* its rate / 44100, Q16 */",
    "  uint8_t root, loop_idx;    /* MIDI note; the ADPCM step index at loop_start */",
    "  int16_t loop_pred, first;  /* the ADPCM predictor at loop_start; the first sample */",
    "} sample_t;",
    "typedef struct {",
    "  uint8_t first, count; /* zones, low to high */",
    "} sample_set_t;",
    "",
    "enum {",
  ]
  h += [f"  SS_{name}," for name, *_ in sets]
  h += ["  SS_COUNT", "};", f"#define SAMPLE_COUNT {len(samples)}", f"#define SAMPLE_BYTES {len(data)}", "",
        "extern const sample_t SAMPLE[SAMPLE_COUNT];", "extern const sample_set_t SAMPLE_SET[SS_COUNT];",
        "extern const uint32_t SAMPLE_WORDS[];", "#endif", ""]
  (ROOT / "src" / "samples.h").write_text("\n".join(h))

  md = ["# Recorded sounds", "",
        "BeepBoop's recorded instruments and drums are real recordings from Versilian Studios' libraries, which are public",
        "domain (CC0 1.0): [VCSL](https://github.com/sgossner/VCSL) and [VSCO-2-CE](https://github.com/sgossner/VSCO-2-CE).",
        "Thank you, Sam Gossner and Versilian Studios. `tools/samples.py` makes them from the sources below; they are",
        "stored as 4-bit IMA ADPCM at 16 or 22.05 kHz.", "",
        f"{len(samples)} samples, {len(data) // 1024} KiB.", "", "| Name | Root | Rate | Source |", "| --- | --- | --- | --- |"]
  for s, (name, src) in zip(samples, credits):
    md.append(f"| {name} | {s['root'] if name not in [d[0] for d in DRUMS] else '-'} | {s['rate']} | {src} |")
  (ROOT / "docs" / "SAMPLES.md").write_text("\n".join(md) + "\n")
  print(f"{len(samples)} samples in {len(sets)} sets, {len(data)} bytes ({len(data) / 1024:.0f} KiB)")


if __name__ == "__main__":
  sys.exit(main())
