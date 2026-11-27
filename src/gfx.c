/* SPDX-License-Identifier: MIT */
/* BeepBoop: shapes, integers only. */
#include "gfx.h"

#include "bb.h"

static int clip_y0, clip_y1 = SCREEN_H;
void clip_rows(int y0, int y1) {
  clip_y0 = CLAMP(y0, 0, SCREEN_H);
  clip_y1 = CLAMP(y1, 0, SCREEN_H);
}

void crect(int x, int y, int w, int h, uint16_t c) {
  if (y < clip_y0) {
    h -= clip_y0 - y;
    y = clip_y0;
  }
  if (y + h > clip_y1) {
    h = clip_y1 - y;
  }
  if (h > 0 && w > 0) {
    rect(x, y, w, h, c);
  }
}

int isqrt(int v) {
  int r = 0, b = 1 << 14;
  if (v <= 0) {
    return 0;
  }
  while (b > v) {
    b >>= 2;
  }
  while (b) {
    if (v >= r + b) {
      v -= r + b;
      r = (r >> 1) + b;
    } else {
      r >>= 1;
    }
    b >>= 2;
  }
  return r;
}

void fill_circle(int cx, int cy, int r, uint16_t c) {
  int dy;
  if (r <= 0) {
    return;
  }
  for (dy = -r; dy <= r; dy++) {
    int dx = isqrt(r * r - dy * dy);
    crect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

void fill_ellipse(int cx, int cy, int rx, int ry, uint16_t c) {
  int dy;
  if (rx <= 0 || ry <= 0) {
    return;
  }
  for (dy = -ry; dy <= ry; dy++) {
    int dx = rx * isqrt(ry * ry - dy * dy) / ry;
    crect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

void ring(int cx, int cy, int r, int t, uint16_t c) {
  int dy, ri = r - t;
  for (dy = -r; dy <= r; dy++) {
    int dxo = isqrt(r * r - dy * dy), dxi = (dy > -ri && dy < ri) ? isqrt(ri * ri - dy * dy) : -1;
    if (dxi < 0) {
      crect(cx - dxo, cy + dy, 2 * dxo + 1, 1, c);
    } else {
      crect(cx - dxo, cy + dy, dxo - dxi, 1, c);
      crect(cx + dxi + 1, cy + dy, dxo - dxi, 1, c);
    }
  }
}

void fill_rrect(int x, int y, int w, int h, int r, uint16_t c) {
  int j;
  if (r * 2 > h) {
    r = h / 2;
  }
  if (r * 2 > w) {
    r = w / 2;
  }
  for (j = 0; j < h; j++) {
    int in = 0, d;
    if (j < r) {
      d = r - j;
      in = r - isqrt(r * r - d * d);
    } else if (j >= h - r) {
      d = j - (h - r - 1);
      in = r - isqrt(r * r - d * d);
    }
    crect(x + in, y + j, w - 2 * in, 1, c);
  }
}

void fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  int t, y;
  if (y0 > y1) {
    t = y0, y0 = y1, y1 = t, t = x0, x0 = x1, x1 = t;
  }
  if (y0 > y2) {
    t = y0, y0 = y2, y2 = t, t = x0, x0 = x2, x2 = t;
  }
  if (y1 > y2) {
    t = y1, y1 = y2, y2 = t, t = x1, x1 = x2, x2 = t;
  }
  if (y2 == y0) {
    return;
  }
  for (y = y0; y <= y2; y++) {
    int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0), xb;
    if (y < y1) {
      xb = y1 == y0 ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
    } else {
      xb = y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
    }
    if (xa > xb) {
      t = xa, xa = xb, xb = t;
    }
    crect(xa, y, xb - xa + 1, 1, c);
  }
}

void thick_line(int x0, int y0, int x1, int y1, int t, uint16_t c) {
  int dx = x1 - x0, dy = y1 - y0, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i;
  int r = t / 2;
  if (n == 0) {
    fill_circle(x0, y0, r, c);
    return;
  }
  for (i = 0; i <= n; i += (r > 1 ? r : 1)) {
    int x = x0 + dx * i / n, y = y0 + dy * i / n;
    if (r <= 1) {
      crect(x, y, t > 0 ? t : 1, t > 0 ? t : 1, c);
    } else {
      fill_circle(x, y, r, c);
    }
  }
  if (r > 1) {
    fill_circle(x1, y1, r, c);
  }
}

uint16_t mix565(uint16_t a, uint16_t b, int t) {
  int r, g, bl;
  t = CLAMP(t, 0, 256);
  r = ((a >> 11) * (256 - t) + (b >> 11) * t) >> 8;
  g = (((a >> 5) & 63) * (256 - t) + ((b >> 5) & 63) * t) >> 8;
  bl = ((a & 31) * (256 - t) + (b & 31) * t) >> 8;
  return (uint16_t)(r << 11 | g << 5 | bl);
}

uint16_t dim565(uint16_t c, int t) { return mix565(0, c, t); }

void vgrad(int x, int y, int w, int h, uint16_t top, uint16_t bottom) {
  int j, step = 4;
  for (j = 0; j < h; j += step) {
    crect(x, y + j, w, h - j < step ? h - j : step, mix565(top, bottom, h > 1 ? j * 256 / (h - 1) : 0));
  }
}

static const int16_t SIN_Q[91] = {
    0,   4,   9,   13,  18,  22,  27,  31,  36,  40,  44,  49,  53,  58,  62,  66,  71,  75,  79,  83,  88,  92,  96,
    100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 139, 143, 147, 150, 154, 158, 161, 165, 168, 171, 175, 178, 181,
    184, 187, 190, 193, 196, 199, 202, 204, 207, 210, 212, 215, 217, 219, 222, 224, 226, 228, 230, 232, 234, 236, 237,
    239, 241, 242, 243, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 254, 255, 255, 255, 256, 256, 256, 256};

int isin(int deg) {
  deg %= 360;
  if (deg < 0) {
    deg += 360;
  }
  if (deg <= 90) {
    return SIN_Q[deg];
  }
  if (deg <= 180) {
    return SIN_Q[180 - deg];
  }
  if (deg <= 270) {
    return -SIN_Q[deg - 180];
  }
  return -SIN_Q[360 - deg];
}

int icos(int deg) { return isin(deg + 90); }
