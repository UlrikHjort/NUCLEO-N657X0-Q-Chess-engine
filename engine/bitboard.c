/***************************************************************************
 --                     N6 Chess - Bitboard attack tables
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
/* Attack tables. Sliding pieces use the "classical" ray method: for each
 * direction take the ray, find the first blocker with a bit scan and cut
 * the ray behind it. Small tables (4 KB) and no 64-bit multiplies, which
 * suits a 32-bit core. */
#include "chess.h"

ENGINE_FAST_DATA bb_t knight_att[64];
ENGINE_FAST_DATA bb_t king_att[64];
ENGINE_FAST_DATA bb_t pawn_att[2][64];

/* directions: 0..3 positive (lsb is nearest), 4..7 negative (msb is nearest) */
enum { D_N, D_E, D_NE, D_NW, D_S, D_W, D_SW, D_SE };
static const int dfile[8] = { 0, 1, 1, -1, 0, -1, -1, 1 };
static const int drank[8] = { 1, 0, 1, 1, -1, 0, -1, -1 };
ENGINE_FAST_DATA static bb_t rays[8][64];

static inline bb_t ray_pos(int d, int sq, bb_t occ) {
  bb_t r = rays[d][sq];
  bb_t b = r & occ;
  if (b) {
    r ^= rays[d][__builtin_ctzll(b)];
  }
  return r;
}

static inline bb_t ray_neg(int d, int sq, bb_t occ) {
  bb_t r = rays[d][sq];
  bb_t b = r & occ;
  if (b) {
    r ^= rays[d][63 - __builtin_clzll(b)];
  }
  return r;
}

bb_t rook_attacks(int sq, bb_t occ) {
  return ray_pos(D_N, sq, occ) | ray_pos(D_E, sq, occ) |
         ray_neg(D_S, sq, occ) | ray_neg(D_W, sq, occ);
}

bb_t bishop_attacks(int sq, bb_t occ) {
  return ray_pos(D_NE, sq, occ) | ray_pos(D_NW, sq, occ) |
         ray_neg(D_SW, sq, occ) | ray_neg(D_SE, sq, occ);
}

static bb_t step_mask(int sq, const int (*d)[2], int n) {
  bb_t m = 0;
  int f = FILE_OF(sq), r = RANK_OF(sq);
  for (int i = 0; i < n; i++) {
    int nf = f + d[i][0], nr = r + d[i][1];
    if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
      m |= BIT(SQ(nf, nr));
    }
  }
  return m;
}

void bb_init(void) {
  static const int kn[8][2] = { {1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2} };
  static const int kg[8][2] = { {1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1} };
  static const int pw[2][2] = { {-1,1},{1,1} };
  static const int pb[2][2] = { {-1,-1},{1,-1} };

  for (int sq = 0; sq < 64; sq++) {
    knight_att[sq] = step_mask(sq, kn, 8);
    king_att[sq] = step_mask(sq, kg, 8);
    pawn_att[WHITE][sq] = step_mask(sq, pw, 2);
    pawn_att[BLACK][sq] = step_mask(sq, pb, 2);
    for (int d = 0; d < 8; d++) {
      bb_t m = 0;
      int f = FILE_OF(sq) + dfile[d], r = RANK_OF(sq) + drank[d];
      while (f >= 0 && f < 8 && r >= 0 && r < 8) {
        m |= BIT(SQ(f, r));
        f += dfile[d];
        r += drank[d];
      }
      rays[d][sq] = m;
    }
  }
}
