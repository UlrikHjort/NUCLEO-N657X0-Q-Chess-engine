/***************************************************************************
 --                            N6 Chess - Graphics
 --
 --           Copyright (C) 2026 By Ulrik Hørlyk Hjort
 --
 -- Permission is hereby granted, free of charge, to any person obtaining
 -- a copy of this software and associated documentation files (the
 -- "Software"), to deal in the Software without restriction, including
 -- without limitation the rights to use, copy, modify, merge, publish,
 -- distribute, sublicense, and/or sell copies of the Software, and to
 -- permit persons to whom the Software is furnished to do so, subject to
 -- the following conditions:
 --
 -- The above copyright notice and this permission notice shall be
 -- included in all copies or substantial portions of the Software.
 --
 -- THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 -- EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 -- MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 -- NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 -- LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 -- OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 -- WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 ***************************************************************************/
#include <string.h>
#include "gfx.h"

static inline uint16_t blend(uint16_t bg, uint16_t fg, uint8_t a) {
  uint32_t rb, g;
  if (a == 0) return bg;
  if (a == 255) return fg;
  a = (uint8_t)((a + 4) >> 3); /* 0..32 */
  rb = (((fg & 0xF81F) * a) + ((bg & 0xF81F) * (32 - a))) >> 5;
  g = (((fg & 0x07E0) * a) + ((bg & 0x07E0) * (32 - a))) >> 5;
  return (uint16_t)((rb & 0xF81F) | (g & 0x07E0));
}

void tile_fill(tile_t *t, uint16_t c) {
  int n = t->w * t->h;
  for (int i = 0; i < n; i++) t->px[i] = c;
}

void tile_rect(tile_t *t, int x, int y, int w, int h, uint16_t c) {
  for (int yy = y < 0 ? 0 : y; yy < y + h && yy < t->h; yy++)
    for (int xx = x < 0 ? 0 : x; xx < x + w && xx < t->w; xx++)
      t->px[yy * t->w + xx] = c;
}

void tile_frame(tile_t *t, int x, int y, int w, int h, int k, uint16_t c) {
  tile_rect(t, x, y, w, k, c);
  tile_rect(t, x, y + h - k, w, k, c);
  tile_rect(t, x, y, k, h, c);
  tile_rect(t, x + w - k, y, k, h, c);
}

void tile_alpha(tile_t *t, int x, int y, int w, int h, const uint8_t *alpha, uint16_t c) {
  for (int yy = 0; yy < h; yy++) {
    int ty = y + yy;
    if (ty < 0 || ty >= t->h) continue;
    for (int xx = 0; xx < w; xx++) {
      int tx = x + xx;
      uint8_t a = alpha[yy * w + xx];
      if (tx < 0 || tx >= t->w || !a) continue;
      t->px[ty * t->w + tx] = blend(t->px[ty * t->w + tx], c, a);
    }
  }
}

void tile_disc(tile_t *t, int cx, int cy, int r, uint16_t c) {
  /* anti-aliased with 4x4 super sampling at the edge */
  for (int y = cy - r - 1; y <= cy + r + 1; y++) {
    if (y < 0 || y >= t->h) continue;
    for (int x = cx - r - 1; x <= cx + r + 1; x++) {
      int cov = 0;
      if (x < 0 || x >= t->w) continue;
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          int dx = (x - cx) * 4 + sx - 2 + 1, dy = (y - cy) * 4 + sy - 2 + 1;
          if (dx * dx + dy * dy <= r * r * 16) cov++;
        }
      if (cov) t->px[y * t->w + x] = blend(t->px[y * t->w + x], c, (uint8_t)(cov * 255 / 16));
    }
  }
}

int text_width(const font_t *f, const char *s) {
  int w = 0;
  for (; *s; s++) {
    int ch = (unsigned char)*s;
    if (ch < 32 || ch > 126) ch = '?';
    w += f->glyphs[ch - 32].advance;
  }
  return w;
}

int tile_text(tile_t *t, int x, int y, const font_t *f, const char *s, uint16_t c) {
  for (; *s; s++) {
    int ch = (unsigned char)*s;
    const font_glyph_t *g;
    if (ch < 32 || ch > 126) ch = '?';
    g = &f->glyphs[ch - 32];
    tile_alpha(t, x, y, g->width, f->height, f->bits + g->offset, c);
    x += g->advance;
  }
  return x;
}

void tile_blit(const tile_t *t, int x, int y) {
  lcd_blit(x, y, t->w, t->h, t->px);
}

void gfx_text_box(int x, int y, int w, int h, const font_t *f, const char *s,
                  uint16_t fg, uint16_t bg, int align) {
  static uint16_t buf[LCD_WIDTH * 32];
  tile_t t = { buf, w, h };
  int tx = 0, tw;
  if (w * h > (int)(sizeof buf / sizeof buf[0])) return;
  tile_fill(&t, bg);
  tw = text_width(f, s);
  if (align == 1) tx = (w - tw) / 2;
  else if (align == 2) tx = w - tw - 2;
  tile_text(&t, tx, (h - f->height) / 2, f, s, fg);
  tile_blit(&t, x, y);
}
