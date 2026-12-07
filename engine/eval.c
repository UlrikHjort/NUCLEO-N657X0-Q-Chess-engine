/***************************************************************************
 --                           N6 Chess - Evaluation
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
/* Static evaluation: tapered (middlegame/endgame) material + piece-square
 * tables, pawn structure, mobility, rook files, king safety, mop-up. */
#include <stdlib.h>
#include "chess.h"

#define S(mg, eg) { mg, eg }
typedef struct { int16_t mg, eg; } score2_t;

static const score2_t piece_val[6] = {
  S(100, 120), S(320, 300), S(335, 320), S(480, 530), S(950, 970), S(0, 0)
};
static const int phase_w[6] = { 0, 1, 1, 2, 4, 0 };

/* Tables are written as seen from White with rank 8 on top (index 0 = a8).
 * For a white piece on square sq use [sq ^ 56], for black use [sq]. */
static const int8_t pst_pawn_mg[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,
   40, 45, 45, 50, 50, 45, 45, 40,
   10, 12, 20, 30, 30, 20, 12, 10,
    4,  6, 10, 24, 24, 10,  6,  4,
    0,  0,  5, 20, 20,  5,  0,  0,
    4, -4, -6,  4,  4, -6, -4,  4,
    4,  8,  8,-18,-18,  8,  8,  4,
    0,  0,  0,  0,  0,  0,  0,  0 };
static const int8_t pst_pawn_eg[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,
   70, 70, 65, 60, 60, 65, 70, 70,
   45, 45, 40, 35, 35, 40, 45, 45,
   25, 25, 20, 15, 15, 20, 25, 25,
   12, 12,  8,  5,  5,  8, 12, 12,
    4,  4,  2,  0,  0,  2,  4,  4,
    0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0 };
static const int8_t pst_knight[64] = {
  -50,-40,-30,-30,-30,-30,-40,-50,
  -40,-20,  0,  5,  5,  0,-20,-40,
  -30,  5, 12, 16, 16, 12,  5,-30,
  -30,  5, 16, 22, 22, 16,  5,-30,
  -30,  0, 16, 22, 22, 16,  0,-30,
  -30,  5, 10, 15, 15, 10,  5,-30,
  -40,-20,  0,  5,  5,  0,-20,-40,
  -50,-35,-30,-30,-30,-30,-35,-50 };
static const int8_t pst_bishop[64] = {
  -20,-10,-10,-10,-10,-10,-10,-20,
  -10,  0,  0,  0,  0,  0,  0,-10,
  -10,  0,  5, 10, 10,  5,  0,-10,
  -10,  5,  5, 12, 12,  5,  5,-10,
  -10,  0, 12, 12, 12, 12,  0,-10,
  -10, 10, 10, 10, 10, 10, 10,-10,
  -10, 12,  0,  0,  0,  0, 12,-10,
  -20,-10,-12,-10,-10,-12,-10,-20 };
static const int8_t pst_rook_mg[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,
   10, 15, 15, 15, 15, 15, 15, 10,
   -5,  0,  0,  0,  0,  0,  0, -5,
   -5,  0,  0,  0,  0,  0,  0, -5,
   -5,  0,  0,  0,  0,  0,  0, -5,
   -5,  0,  0,  0,  0,  0,  0, -5,
   -5,  0,  0,  0,  0,  0,  0, -5,
   -4, -2,  2,  8,  8,  4, -2, -4 };
static const int8_t pst_rook_eg[64] = {
    5,  5,  5,  5,  5,  5,  5,  5,
   10, 10, 10, 10, 10, 10, 10, 10,
    0,  2,  2,  2,  2,  2,  2,  0,
    0,  2,  4,  4,  4,  4,  2,  0,
    0,  2,  4,  4,  4,  4,  2,  0,
    0,  2,  2,  2,  2,  2,  2,  0,
   -2,  0,  0,  0,  0,  0,  0, -2,
   -4, -2,  0,  0,  0,  0, -2, -4 };
static const int8_t pst_queen[64] = {
  -20,-10,-10, -5, -5,-10,-10,-20,
  -10,  0,  0,  0,  0,  0,  0,-10,
  -10,  0,  5,  5,  5,  5,  0,-10,
   -5,  0,  5,  5,  5,  5,  0, -5,
   -5,  0,  5,  5,  5,  5,  0, -5,
  -10,  4,  5,  5,  5,  5,  0,-10,
  -10,  0,  4,  0,  0,  0,  0,-10,
  -20,-10,-10, -2, -5,-10,-10,-20 };
static const int8_t pst_king_mg[64] = {
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -20,-30,-30,-40,-40,-30,-30,-20,
  -10,-20,-20,-25,-25,-20,-20,-10,
   15, 15, -5,-10,-10, -5, 15, 15,
   20, 32, 12, -5,  0, 10, 34, 22 };
static const int8_t pst_king_eg[64] = {
  -50,-35,-25,-20,-20,-25,-35,-50,
  -30,-15, -5,  0,  0, -5,-15,-30,
  -25, -5, 15, 22, 22, 15, -5,-25,
  -25, -5, 22, 30, 30, 22, -5,-25,
  -25, -5, 22, 30, 30, 22, -5,-25,
  -25, -5, 15, 22, 22, 15, -5,-25,
  -30,-20, -5,  0,  0, -5,-20,-30,
  -50,-35,-30,-25,-25,-30,-35,-50 };

static const int8_t *pst_mg[6] = { pst_pawn_mg, pst_knight, pst_bishop, pst_rook_mg, pst_queen, pst_king_mg };
static const int8_t *pst_eg[6] = { pst_pawn_eg, pst_knight, pst_bishop, pst_rook_eg, pst_queen, pst_king_eg };

/* passed pawn bonus by relative rank (0 = own back rank) */
static const score2_t passed_bonus[8] = {
  S(0, 0), S(2, 8), S(5, 12), S(12, 25), S(25, 50), S(45, 85), S(70, 130), S(0, 0)
};
static const score2_t mob_w[6] = { S(0,0), S(4,4), S(5,5), S(2,4), S(1,2), S(0,0) };
static const int mob_base[6] = { 0, 4, 6, 6, 12, 0 };

ENGINE_FAST_DATA static bb_t file_mask[8];
ENGINE_FAST_DATA static bb_t adj_files[8];
ENGINE_FAST_DATA static bb_t passed_mask[2][64];  /* squares in front (own + adjacent files) */
ENGINE_FAST_DATA static bb_t front_span[2][64];   /* squares in front on own file */
static int  tables_ready;

static void eval_init(void) {
  for (int f = 0; f < 8; f++) {
    file_mask[f] = 0x0101010101010101ULL << f;
  }
  for (int f = 0; f < 8; f++) {
    adj_files[f] = (f > 0 ? file_mask[f - 1] : 0) | (f < 7 ? file_mask[f + 1] : 0);
  }
  for (int sq = 0; sq < 64; sq++) {
    int f = FILE_OF(sq), r = RANK_OF(sq);
    bb_t fw = 0, bw = 0;
    for (int rr = r + 1; rr < 8; rr++) fw |= 0xFFULL << (rr * 8);
    for (int rr = r - 1; rr >= 0; rr--) bw |= 0xFFULL << (rr * 8);
    passed_mask[WHITE][sq] = fw & (file_mask[f] | adj_files[f]);
    passed_mask[BLACK][sq] = bw & (file_mask[f] | adj_files[f]);
    front_span[WHITE][sq] = fw & file_mask[f];
    front_span[BLACK][sq] = bw & file_mask[f];
  }
  tables_ready = 1;
}

static int dist(int a, int b) {
  int df = abs(FILE_OF(a) - FILE_OF(b)), dr = abs(RANK_OF(a) - RANK_OF(b));
  return df > dr ? df : dr;
}

static int center_dist(int sq) {
  int f = FILE_OF(sq), r = RANK_OF(sq);
  int df = f < 4 ? 3 - f : f - 4;
  int dr = r < 4 ? 3 - r : r - 4;
  return df + dr;
}

int evaluate(const position_t *p) {
  int mg[2] = { 0, 0 }, eg[2] = { 0, 0 };
  int phase = 0;
  int npm[2] = { 0, 0 };   /* non-pawn material */
  bb_t pawn_att_bb[2];

  if (!tables_ready) eval_init();

  {
    bb_t wp = p->pieces[WHITE][PAWN], bp = p->pieces[BLACK][PAWN];
    pawn_att_bb[WHITE] = ((wp << 7) & ~file_mask[7]) | ((wp << 9) & ~file_mask[0]);
    pawn_att_bb[BLACK] = ((bp >> 9) & ~file_mask[7]) | ((bp >> 7) & ~file_mask[0]);
  }

  for (int c = 0; c < 2; c++) {
    int them = c ^ 1;
    bb_t own_pawns = p->pieces[c][PAWN], their_pawns = p->pieces[them][PAWN];
    int their_king = bb_lsb(p->pieces[them][KING]);
    bb_t king_zone = king_att[their_king] | BIT(their_king);
    int king_attackers = 0, king_attack_w = 0;
    bb_t safe = ~(p->occ[c] | pawn_att_bb[them]);

    for (int t = PAWN; t <= KING; t++) {
      bb_t b = p->pieces[c][t];
      while (b) {
        int sq = bb_poplsb(&b);
        int idx = c == WHITE ? sq ^ 56 : sq;
        bb_t att = 0;

        mg[c] += piece_val[t].mg + pst_mg[t][idx];
        eg[c] += piece_val[t].eg + pst_eg[t][idx];
        phase += phase_w[t];
        if (t != PAWN && t != KING) npm[c] += piece_val[t].mg;

        switch (t) {
          case PAWN: {
            int f = FILE_OF(sq);
            int rel = c == WHITE ? RANK_OF(sq) : 7 - RANK_OF(sq);
            if (!(passed_mask[c][sq] & their_pawns) && !(front_span[c][sq] & own_pawns)) {
              mg[c] += passed_bonus[rel].mg;
              eg[c] += passed_bonus[rel].eg;
              /* king proximity matters in the endgame */
              {
                int stop = c == WHITE ? sq + 8 : sq - 8;
                eg[c] += (dist(stop, their_king) - dist(stop, bb_lsb(p->pieces[c][KING]))) * rel;
              }
              if (front_span[c][sq] & p->all) eg[c] -= passed_bonus[rel].eg / 3;
            }
            if (!(adj_files[f] & own_pawns)) {
              mg[c] -= 10;
              eg[c] -= 15;
            }
            if (front_span[c][sq] & own_pawns) {
              mg[c] -= 10;
              eg[c] -= 20;
            }
            continue;
          }
          case KNIGHT: att = knight_att[sq]; break;
          case BISHOP: att = bishop_attacks(sq, p->all ^ p->pieces[c][QUEEN]); break;
          case ROOK: {
            int f = FILE_OF(sq);
            att = rook_attacks(sq, p->all ^ p->pieces[c][QUEEN] ^ p->pieces[c][ROOK]);
            if (!(file_mask[f] & own_pawns)) {
              int open = !(file_mask[f] & their_pawns);
              mg[c] += open ? 25 : 12;
              eg[c] += open ? 10 : 5;
            }
            break;
          }
          case QUEEN: att = queen_attacks(sq, p->all); break;
          default: continue; /* king */
        }

        {
          int mob = bb_popcnt(att & safe) - mob_base[t];
          mg[c] += mob * mob_w[t].mg;
          eg[c] += mob * mob_w[t].eg;
        }
        if (att & king_zone) {
          static const int aw[6] = { 0, 2, 2, 3, 5, 0 };
          king_attackers++;
          king_attack_w += aw[t] * bb_popcnt(att & king_zone);
        }
      }
    }

    /* king attack: only dangerous with several attackers */
    if (king_attackers >= 2 && p->pieces[c][QUEEN]) {
      mg[c] += king_attack_w * king_attack_w / 2 + king_attackers * 4;
    }

    /* bishop pair */
    if (bb_popcnt(p->pieces[c][BISHOP]) >= 2) {
      mg[c] += 30;
      eg[c] += 50;
    }

    /* pawn shield for our king */
    {
      int k = bb_lsb(p->pieces[c][KING]);
      int kf = FILE_OF(k), kr = RANK_OF(k);
      int rel = c == WHITE ? kr : 7 - kr;
      if (rel <= 1) {
        bb_t front2 = 0;
        for (int d = 1; d <= 2; d++) {
          int rr = c == WHITE ? kr + d : kr - d;
          front2 |= 0xFFULL << (rr * 8);
        }
        mg[c] += 12 * bb_popcnt(front2 & (file_mask[kf] | adj_files[kf]) & own_pawns);
      }
    }
  }

  if (phase > 24) phase = 24;

  {
    int us = p->side;
    int mgs = mg[us] - mg[us ^ 1] + 10; /* tempo */
    int egs = eg[us] - eg[us ^ 1];
    int score = (mgs * phase + egs * (24 - phase)) / 24;

    /* Mop-up: drive a lone king to the edge and bring our king closer */
    {
      int strong = score > 0 ? us : us ^ 1;
      int weak = strong ^ 1;
      if (!p->pieces[weak][PAWN] && npm[weak] == 0 && npm[strong] >= piece_val[ROOK].mg) {
        int wk = bb_lsb(p->pieces[weak][KING]), sk = bb_lsb(p->pieces[strong][KING]);
        int bonus = 10 * center_dist(wk) + 4 * (14 - (abs(FILE_OF(wk) - FILE_OF(sk)) + abs(RANK_OF(wk) - RANK_OF(sk))));
        score += strong == us ? bonus : -bonus;
      }
    }

    /* Scale down when the side ahead cannot win: no pawns, at most a minor more */
    {
      int strong = score > 0 ? us : us ^ 1;
      if (!p->pieces[strong][PAWN] && npm[strong] - npm[strong ^ 1] <= piece_val[BISHOP].mg) {
        score /= 8;
      }
    }
    return score;
  }
}
