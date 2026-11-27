/* SPDX-License-Identifier: MIT */
/* BeepBoop: shapes on top of fm1.h's rect(), integers only. Everything clips at the screen's edges (rect does). */
#ifndef BB_GFX_H
#define BB_GFX_H
#include <stdint.h>

void clip_rows(int y0, int y1); /* draw only rows y0..y1-1 (the stage must not paint over the keys) */
void crect(int x, int y, int w, int h, uint16_t c);
int isqrt(int v);
void fill_circle(int cx, int cy, int r, uint16_t c);
void fill_ellipse(int cx, int cy, int rx, int ry, uint16_t c);
void ring(int cx, int cy, int r, int t, uint16_t c);
void fill_rrect(int x, int y, int w, int h, int r, uint16_t c);
void fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
void thick_line(int x0, int y0, int x1, int y1, int t, uint16_t c);
void vgrad(int x, int y, int w, int h, uint16_t top, uint16_t bottom); /* a vertical gradient */
uint16_t mix565(uint16_t a, uint16_t b, int t);                        /* t 0..256: a .. b */
uint16_t dim565(uint16_t c, int t);                                    /* t 0..256 of the brightness */
int isin(int deg);                                                     /* sin, -256..256 */
int icos(int deg);

#endif
