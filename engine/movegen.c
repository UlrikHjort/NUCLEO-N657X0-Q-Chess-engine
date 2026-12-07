/***************************************************************************
 --                        N6 Chess - Move generation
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
/* Pseudo-legal move generation, legality filter, perft, notation */
#include <string.h>
#include "chess.h"

static inline void add(movelist_t *ml, move_t m) {
  ml->moves[ml->count++] = m;
}

static void add_promos(movelist_t *ml, int from, int to, move_t fl, int only_queen) {
  add(ml, MOVE_P(from, to, QUEEN, fl));
  if (only_queen) return;
  add(ml, MOVE_P(from, to, KNIGHT, fl));
  add(ml, MOVE_P(from, to, ROOK, fl));
  add(ml, MOVE_P(from, to, BISHOP, fl));
}

static void gen_pawns(const position_t *p, movelist_t *ml, int captures_only) {
  int us = p->side, them = us ^ 1;
  bb_t pawns = p->pieces[us][PAWN];
  bb_t enemy = p->occ[them];
  bb_t empty = ~p->all;
  bb_t promo_rank = us == WHITE ? 0xFF00000000000000ULL : 0xFFULL;
  bb_t third_rank = us == WHITE ? 0x0000000000FF0000ULL : 0x0000FF0000000000ULL;
  int fwd = us == WHITE ? 8 : -8;
  bb_t push1 = us == WHITE ? (pawns << 8) & empty : (pawns >> 8) & empty;
  bb_t b;

  /* promotions by push (queen promotions count as "captures" for qsearch) */
  b = push1 & promo_rank;
  while (b) {
    int to = bb_poplsb(&b);
    add_promos(ml, to - fwd, to, 0, captures_only);
  }

  if (!captures_only) {
    bb_t push2;
    b = push1 & ~promo_rank;
    push2 = us == WHITE ? ((push1 & third_rank) << 8) & empty : ((push1 & third_rank) >> 8) & empty;
    while (b) {
      int to = bb_poplsb(&b);
      add(ml, MOVE(to - fwd, to, 0));
    }
    while (push2) {
      int to = bb_poplsb(&push2);
      add(ml, MOVE(to - 2 * fwd, to, MF_DOUBLE));
    }
  }

  /* captures */
  b = pawns;
  while (b) {
    int from = bb_poplsb(&b);
    bb_t att = pawn_att[us][from] & enemy;
    while (att) {
      int to = bb_poplsb(&att);
      if (BIT(to) & promo_rank) add_promos(ml, from, to, MF_CAPTURE, captures_only);
      else add(ml, MOVE(from, to, MF_CAPTURE));
    }
    if (p->ep >= 0 && (pawn_att[us][from] & BIT(p->ep))) {
      add(ml, MOVE(from, p->ep, MF_EP));
    }
  }
}

static void gen_pieces(const position_t *p, movelist_t *ml, bb_t targets) {
  int us = p->side;
  bb_t enemy = p->occ[us ^ 1];

  for (int t = KNIGHT; t <= KING; t++) {
    bb_t b = p->pieces[us][t];
    while (b) {
      int from = bb_poplsb(&b);
      bb_t att;
      switch (t) {
        case KNIGHT: att = knight_att[from]; break;
        case BISHOP: att = bishop_attacks(from, p->all); break;
        case ROOK:   att = rook_attacks(from, p->all); break;
        case QUEEN:  att = queen_attacks(from, p->all); break;
        default:     att = king_att[from]; break;
      }
      att &= targets;
      while (att) {
        int to = bb_poplsb(&att);
        add(ml, MOVE(from, to, (BIT(to) & enemy) ? MF_CAPTURE : 0));
      }
    }
  }
}

static void gen_castles(const position_t *p, movelist_t *ml) {
  int us = p->side, them = us ^ 1;
  int base = us == WHITE ? 0 : 56;
  int ks = us == WHITE ? CASTLE_WK : CASTLE_BK;
  int qs = us == WHITE ? CASTLE_WQ : CASTLE_BQ;

  if (!(p->castle & (ks | qs))) return;
  if (sq_attacked(p, base + 4, them)) return;

  if ((p->castle & ks) && !(p->all & (BIT(base + 5) | BIT(base + 6))) &&
      !sq_attacked(p, base + 5, them)) {
    /* destination square is checked by the legality filter */
    add(ml, MOVE(base + 4, base + 6, MF_CASTLE));
  }
  if ((p->castle & qs) && !(p->all & (BIT(base + 1) | BIT(base + 2) | BIT(base + 3))) &&
      !sq_attacked(p, base + 3, them)) {
    add(ml, MOVE(base + 4, base + 2, MF_CASTLE));
  }
}

void gen_moves(const position_t *p, movelist_t *ml) {
  ml->count = 0;
  gen_pawns(p, ml, 0);
  gen_pieces(p, ml, ~p->occ[p->side]);
  gen_castles(p, ml);
}

void gen_captures(const position_t *p, movelist_t *ml) {
  ml->count = 0;
  gen_pawns(p, ml, 1);
  gen_pieces(p, ml, p->occ[p->side ^ 1]);
}

int make_legal(position_t *p, move_t m) {
  make_move(p, m);
  if (in_check(p, p->side ^ 1)) {
    unmake_move(p);
    return 0;
  }
  return 1;
}

void gen_legal(position_t *p, movelist_t *ml) {
  movelist_t tmp;
  gen_moves(p, &tmp);
  ml->count = 0;
  for (int i = 0; i < tmp.count; i++) {
    if (make_legal(p, tmp.moves[i])) {
      unmake_move(p);
      add(ml, tmp.moves[i]);
    }
  }
}

uint64_t perft(position_t *p, int depth) {
  movelist_t ml;
  uint64_t n = 0;

  gen_moves(p, &ml);
  for (int i = 0; i < ml.count; i++) {
    if (!make_legal(p, ml.moves[i])) continue;
    n += depth <= 1 ? 1 : perft(p, depth - 1);
    unmake_move(p);
  }
  return n;
}

int game_state(position_t *p) {
  movelist_t ml;
  gen_legal(p, &ml);
  if (ml.count == 0) return in_check(p, p->side) ? GAME_MATE : GAME_STALEMATE;
  if (p->halfmove >= 100) return GAME_DRAW_50;
  if (is_draw_material(p)) return GAME_DRAW_MATERIAL;
  /* threefold: current position occurred twice before */
  {
    int reps = 0;
    for (int i = p->ply - 2; i >= 0 && i >= p->ply - p->halfmove; i -= 2)
      if (p->hist[i].hash == p->hash) reps++;
    if (reps >= 2) return GAME_DRAW_REP;
  }
  return GAME_ON;
}

/* ---------------------------------------------------------- notation ---- */

void move_to_uci(move_t m, char *out) {
  static const char promo[] = " nbrq";
  if (m == MOVE_NONE) {
    strcpy(out, "0000");
    return;
  }
  out[0] = (char)('a' + FILE_OF(M_FROM(m)));
  out[1] = (char)('1' + RANK_OF(M_FROM(m)));
  out[2] = (char)('a' + FILE_OF(M_TO(m)));
  out[3] = (char)('1' + RANK_OF(M_TO(m)));
  out[4] = M_PROMO(m) ? promo[M_PROMO(m)] : 0;
  out[5] = 0;
}

move_t move_from_uci(position_t *p, const char *s) {
  movelist_t ml;
  char buf[6];
  gen_legal(p, &ml);
  for (int i = 0; i < ml.count; i++) {
    size_t len;
    move_to_uci(ml.moves[i], buf);
    len = strlen(buf);
    if (strncmp(buf, s, len) == 0 &&
        (len == 5 || s[4] == 0 || !strchr("nbrqNBRQ", s[4]))) {
      return ml.moves[i];
    }
  }
  return MOVE_NONE;
}

void move_to_san(position_t *p, move_t m, char *out) {
  static const char pc_char[] = "PNBRQK";
  int from = M_FROM(m), to = M_TO(m);
  int t = PTYPE(p->board[from]);
  char *o = out;

  if (m & MF_CASTLE) {
    strcpy(o, to > from ? "O-O" : "O-O-O");
    o += strlen(o);
  } else {
    if (t == PAWN) {
      if (M_IS_CAP(m)) *o++ = (char)('a' + FILE_OF(from));
    } else {
      movelist_t ml;
      int amb = 0, same_file = 0, same_rank = 0;
      *o++ = pc_char[t];
      gen_legal(p, &ml);
      for (int i = 0; i < ml.count; i++) {
        int f2 = M_FROM(ml.moves[i]);
        if (M_TO(ml.moves[i]) == to && f2 != from && PTYPE(p->board[f2]) == t) {
          amb = 1;
          if (FILE_OF(f2) == FILE_OF(from)) same_file = 1;
          if (RANK_OF(f2) == RANK_OF(from)) same_rank = 1;
        }
      }
      if (amb) {
        if (!same_file) *o++ = (char)('a' + FILE_OF(from));
        else if (!same_rank) *o++ = (char)('1' + RANK_OF(from));
        else { *o++ = (char)('a' + FILE_OF(from)); *o++ = (char)('1' + RANK_OF(from)); }
      }
    }
    if (M_IS_CAP(m)) *o++ = 'x';
    *o++ = (char)('a' + FILE_OF(to));
    *o++ = (char)('1' + RANK_OF(to));
    if (M_PROMO(m)) {
      *o++ = '=';
      *o++ = pc_char[M_PROMO(m)];
    }
  }

  make_move(p, m);
  if (in_check(p, p->side)) {
    movelist_t ml;
    gen_legal(p, &ml);
    *o++ = ml.count ? '+' : '#';
  }
  unmake_move(p);
  *o = 0;
}
