#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turns the host tests' screens (PPM) into PNGs, 2x, with no dependencies.

  python3 tools/ppm2png.py DIR      every DIR/*.ppm -> DIR/*.png
"""

import struct
import sys
import zlib
from pathlib import Path


def read_ppm(p):
  data = p.read_bytes()
  parts = data.split(maxsplit=4)
  w, h = int(parts[1]), int(parts[2])
  return w, h, parts[4][: w * h * 3]


def png(path, w, h, rgb, scale=2):
  rows = bytearray()
  for y in range(h):
    line = bytearray()
    for x in range(w):
      line += rgb[(y * w + x) * 3 : (y * w + x) * 3 + 3] * scale
    for _ in range(scale):
      rows += b"\x00" + line

  def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

  out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0))
  out += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
  path.write_bytes(out)


def main():
  d = Path(sys.argv[1])
  for p in sorted(d.glob("*.ppm")):
    w, h, rgb = read_ppm(p)
    png(p.with_suffix(".png"), w, h, rgb)
    p.unlink()


if __name__ == "__main__":
  main()
