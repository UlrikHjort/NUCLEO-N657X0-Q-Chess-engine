/***************************************************************************
 --                    N6 Chess - Position and move making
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
/* Position: FEN, make/unmake, attacks, Zobrist hashing */
#include <string.h>
#include <stdio.h>
#include "chess.h"

void bb_init(void);

ENGINE_FAST_DATA uint64_t zob_piece[16][64];
ENGINE_FAST_DATA uint64_t zob_castle[16];
ENGINE_FAST_DATA uint64_t zob_ep[8];
ENGINE_FAST_DATA uint64_t zob_side;

/* castling rights that survive a move touching a square */
ENGINE_FAST_DATA static uint8_t castle_mask[64];

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;
static uint64_t rng64(void) {
  /* xorshift64* */
  rng_state ^= rng_state >> 12;
  rng_state ^= rng_state << 25;
  rng_state ^= rng_state >> 27;
  return rng_state * 2685821657736338717ULL;
}

void engine_init(void) {
  bb_init();
  for (int p = 0; p < 16; p++)
    for (int s = 0; s < 64; s++)
      zob_piece[p][s] = rng64();
  for (int i = 0; i < 16; i++) zob_castle[i] = rng64();
  for (int i = 0; i < 8; i++) zob_ep[i] = rng64();
  zob_side = rng64();

  for (int s = 0; s < 64; s++) castle_mask[s] = 15;
  castle_mask[SQ(4, 0)] &= ~(CASTLE_WK | CASTLE_WQ);
  castle_mask[SQ(7, 0)] &= ~CASTLE_WK;
  castle_mask[SQ(0, 0)] &= ~CASTLE_WQ;
  castle_mask[SQ(4, 7)] &= ~(CASTLE_BK | CASTLE_BQ);
  castle_mask[SQ(7, 7)] &= ~CASTLE_BK;
  castle_mask[SQ(0, 7)] &= ~CASTLE_BQ;
}

static inline void put_piece(position_t *p, int pc, int sq) {
  bb_t b = BIT(sq);
  p->pieces[PCOLOR(pc)][PTYPE(pc)] |= b;
  p->occ[PCOLOR(pc)] |= b;
  p->all |= b;
  p->board[sq] = (uint8_t)pc;
  p->hash ^= zob_piece[pc][sq];
}

static inline void remove_piece(position_t *p, int sq) {
  int pc = p->board[sq];
  bb_t b = BIT(sq);
  p->pieces[PCOLOR(pc)][PTYPE(pc)] ^= b;
  p->occ[PCOLOR(pc)] ^= b;
  p->all ^= b;
  p->board[sq] = EMPTY;
  p->hash ^= zob_piece[pc][sq];
}

static inline void move_piece(position_t *p, int from, int to) {
  int pc = p->board[from];
  bb_t b = BIT(from) | BIT(to);
  p->pieces[PCOLOR(pc)][PTYPE(pc)] ^= b;
  p->occ[PCOLOR(pc)] ^= b;
  p->all ^= b;
  p->board[from] = EMPTY;
  p->board[to] = (uint8_t)pc;
  p->hash ^= zob_piece[pc][from] ^ zob_piece[pc][to];
}

static uint64_t ep_key(const position_t *p) {
  return p->ep >= 0 ? zob_ep[FILE_OF(p->ep)] : 0;
}

static const char piece_chars[] = "PNBRQK??pnbrqk?.";

int pos_set_fen(position_t *p, const char *fen) {
  int sq, rank = 7, file = 0;
  const char *s = fen;

  memset(p, 0, sizeof *p);
  for (sq = 0; sq < 64; sq++) p->board[sq] = EMPTY;
  p->ep = -1;
  p->fullmove = 1;

  while (*s == ' ') s++;
  for (; *s && *s != ' '; s++) {
    if (*s == '/') {
      rank--;
      file = 0;
    } else if (*s >= '1' && *s <= '8') {
      file += *s - '0';
    } else {
      const char *c = strchr(piece_chars, *s);
      if (!c || file > 7 || rank < 0) return -1;
      put_piece(p, (int)(c - piece_chars), SQ(file, rank));
      file++;
    }
  }
  if (*s) s++;
  p->side = (*s == 'b') ? BLACK : WHITE;
  while (*s && *s != ' ') s++;
  while (*s == ' ') s++;
  for (; *s && *s != ' '; s++) {
    switch (*s) {
      case 'K': p->castle |= CASTLE_WK; break;
      case 'Q': p->castle |= CASTLE_WQ; break;
      case 'k': p->castle |= CASTLE_BK; break;
      case 'q': p->castle |= CASTLE_BQ; break;
      default: break;
    }
  }
  while (*s == ' ') s++;
  if (*s >= 'a' && *s <= 'h' && s[1] >= '1' && s[1] <= '8') {
    p->ep = SQ(s[0] - 'a', s[1] - '1');
    s += 2;
  } else if (*s == '-') {
    s++;
  }
  while (*s == ' ') s++;
  if (*s) {
    int hm = 0, fm = 0;
    if (sscanf(s, "%d %d", &hm, &fm) >= 1) p->halfmove = hm;
    if (fm > 0) p->fullmove = fm;
  }

  if (bb_popcnt(p->pieces[WHITE][KING]) != 1 || bb_popcnt(p->pieces[BLACK][KING]) != 1)
    return -1;

  if (p->side == BLACK) p->hash ^= zob_side;
  p->hash ^= zob_castle[p->castle] ^ ep_key(p);
  return 0;
}

void pos_get_fen(const position_t *p, char *out) {
  for (int r = 7; r >= 0; r--) {
    int empty = 0;
    for (int f = 0; f < 8; f++) {
      int pc = p->board[SQ(f, r)];
      if (pc == EMPTY) {
        empty++;
        continue;
      }
      if (empty) *out++ = (char)('0' + empty);
      empty = 0;
      *out++ = piece_chars[pc];
    }
    if (empty) *out++ = (char)('0' + empty);
    if (r) *out++ = '/';
  }
  *out++ = ' ';
  *out++ = p->side == WHITE ? 'w' : 'b';
  *out++ = ' ';
  if (!p->castle) *out++ = '-';
  if (p->castle & CASTLE_WK) *out++ = 'K';
  if (p->castle & CASTLE_WQ) *out++ = 'Q';
  if (p->castle & CASTLE_BK) *out++ = 'k';
  if (p->castle & CASTLE_BQ) *out++ = 'q';
  *out++ = ' ';
  if (p->ep >= 0) {
    *out++ = (char)('a' + FILE_OF(p->ep));
    *out++ = (char)('1' + RANK_OF(p->ep));
  } else {
    *out++ = '-';
  }
  sprintf(out, " %d %d", p->halfmove, p->fullmove);
}

void pos_start(position_t *p) {
  pos_set_fen(p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

int sq_attacked(const position_t *p, int sq, int by) {
  const bb_t *pc = p->pieces[by];
  if (pawn_att[by ^ 1][sq] & pc[PAWN]) return 1;
  if (knight_att[sq] & pc[KNIGHT]) return 1;
  if (king_att[sq] & pc[KING]) return 1;
  if (bishop_attacks(sq, p->all) & (pc[BISHOP] | pc[QUEEN])) return 1;
  if (rook_attacks(sq, p->all) & (pc[ROOK] | pc[QUEEN])) return 1;
  return 0;
}

int in_check(const position_t *p, int side) {
  return sq_attacked(p, bb_lsb(p->pieces[side][KING]), side ^ 1);
}

void make_move(position_t *p, move_t m) {
  int from = M_FROM(m), to = M_TO(m);
  int us = p->side;
  int pc = p->board[from];
  undo_t *u = &p->hist[p->ply++];

  u->move = m;
  u->castle = (uint8_t)p->castle;
  u->ep = (int8_t)p->ep;
  u->halfmove = (uint8_t)(p->halfmove > 255 ? 255 : p->halfmove);
  u->hash = p->hash;
  u->captured = EMPTY;

  p->hash ^= ep_key(p);
  p->ep = -1;
  p->halfmove++;

  if (m & MF_EP) {
    int cap = to + (us == WHITE ? -8 : 8);
    u->captured = p->board[cap];
    remove_piece(p, cap);
    p->halfmove = 0;
  } else if (p->board[to] != EMPTY) {
    u->captured = p->board[to];
    remove_piece(p, to);
    p->halfmove = 0;
  }

  move_piece(p, from, to);

  if (PTYPE(pc) == PAWN) {
    p->halfmove = 0;
    if (m & MF_DOUBLE) {
      p->ep = (from + to) / 2;
      p->hash ^= ep_key(p);
    } else if (M_PROMO(m)) {
      remove_piece(p, to);
      put_piece(p, MKPIECE(us, M_PROMO(m)), to);
    }
  } else if (m & MF_CASTLE) {
    if (to > from) move_piece(p, to + 1, to - 1);  /* king side: h -> f */
    else           move_piece(p, to - 2, to + 1);  /* queen side: a -> d */
  }

  p->hash ^= zob_castle[p->castle];
  p->castle &= castle_mask[from] & castle_mask[to];
  p->hash ^= zob_castle[p->castle];

  p->side ^= 1;
  p->hash ^= zob_side;
  if (us == BLACK) p->fullmove++;
}

void unmake_move(position_t *p) {
  undo_t *u = &p->hist[--p->ply];
  move_t m = u->move;
  int from = M_FROM(m), to = M_TO(m);
  int us;

  p->side ^= 1;
  us = p->side;
  if (us == BLACK) p->fullmove--;

  if (M_PROMO(m)) {
    remove_piece(p, to);
    put_piece(p, MKPIECE(us, PAWN), to);
  }
  move_piece(p, to, from);

  if (m & MF_CASTLE) {
    if (to > from) move_piece(p, to - 1, to + 1);
    else           move_piece(p, to + 1, to - 2);
  }

  if (u->captured != EMPTY) {
    int cap = (m & MF_EP) ? to + (us == WHITE ? -8 : 8) : to;
    put_piece(p, u->captured, cap);
  }

  p->castle = u->castle;
  p->ep = u->ep;
  p->halfmove = u->halfmove;
  p->hash = u->hash;
}

void make_null(position_t *p) {
  undo_t *u = &p->hist[p->ply++];
  u->move = MOVE_NONE;
  u->castle = (uint8_t)p->castle;
  u->ep = (int8_t)p->ep;
  u->halfmove = (uint8_t)(p->halfmove > 255 ? 255 : p->halfmove);
  u->hash = p->hash;
  u->captured = EMPTY;
  p->hash ^= ep_key(p);
  p->ep = -1;
  p->halfmove++;
  p->side ^= 1;
  p->hash ^= zob_side;
}

void unmake_null(position_t *p) {
  undo_t *u = &p->hist[--p->ply];
  p->side ^= 1;
  p->ep = u->ep;
  p->halfmove = u->halfmove;
  p->hash = u->hash;
}

int is_repetition(const position_t *p) {
  /* only positions with the same side to move, back to the last irreversible move */
  int n = p->halfmove;
  for (int i = p->ply - 2; i >= 0 && i >= p->ply - n; i -= 2) {
    if (p->hist[i].hash == p->hash) return 1;
  }
  return 0;
}

int is_draw_material(const position_t *p) {
  const bb_t (*pc)[6] = p->pieces;
  if (pc[0][PAWN] | pc[1][PAWN] | pc[0][ROOK] | pc[1][ROOK] | pc[0][QUEEN] | pc[1][QUEEN])
    return 0;
  int minors = bb_popcnt(p->all) - 2;
  if (minors <= 1) return 1;  /* K v K, K+minor v K */
  /* K+B v K+B with bishops on the same colour */
  if (minors == 2 && !(pc[0][KNIGHT] | pc[1][KNIGHT]) && pc[0][BISHOP] && pc[1][BISHOP]) {
    const bb_t dark = 0xAA55AA55AA55AA55ULL;
    int a = (pc[0][BISHOP] & dark) != 0, b = (pc[1][BISHOP] & dark) != 0;
    return a == b;
  }
  return 0;
}
