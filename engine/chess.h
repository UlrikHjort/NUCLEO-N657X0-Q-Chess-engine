/***************************************************************************
 --                        N6 Chess - Engine interface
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
/*
 * Chess engine - portable C (runs on the STM32N6 and on a PC).
 *
 * Board: square 0 = a1, 7 = h1, 56 = a8, 63 = h8.
 */
#ifndef CHESS_H
#define CHESS_H

#include <stdint.h>

typedef uint64_t bb_t;

/* Hot engine tables can be placed in fast memory by the platform build
 * (the STM32N6 build puts them into the data TCM). Empty elsewhere. */
#ifndef ENGINE_FAST_DATA
#define ENGINE_FAST_DATA
#endif

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PIECE_TYPE = 7 };

/* piece = colour * 8 + type; EMPTY = 15 */
#define MKPIECE(c, t)   ((uint8_t)(((c) << 3) | (t)))
#define PTYPE(p)        ((p) & 7)
#define PCOLOR(p)       ((p) >> 3)
#define EMPTY           15

#define SQ(file, rank)  ((rank) * 8 + (file))
#define FILE_OF(sq)     ((sq) & 7)
#define RANK_OF(sq)     ((sq) >> 3)

/* castling rights */
#define CASTLE_WK 1
#define CASTLE_WQ 2
#define CASTLE_BK 4
#define CASTLE_BQ 8

/*
 * Move encoding (32 bit)
 *   bits  0- 5 from
 *   bits  6-11 to
 *   bits 12-14 promotion piece type (0 = none, else KNIGHT..QUEEN)
 *   bits 15-17 flags
 */
typedef uint32_t move_t;
#define MOVE_NONE      0
#define MF_CAPTURE     (1u << 15)
#define MF_EP          (1u << 16)
#define MF_CASTLE      (1u << 17)
#define MF_DOUBLE      (1u << 18)

#define MOVE(f, t, fl)        ((move_t)((f) | ((t) << 6) | (fl)))
#define MOVE_P(f, t, p, fl)   ((move_t)((f) | ((t) << 6) | ((p) << 12) | (fl)))
#define M_FROM(m)      ((int)((m) & 63))
#define M_TO(m)        ((int)(((m) >> 6) & 63))
#define M_PROMO(m)     ((int)(((m) >> 12) & 7))
#define M_IS_CAP(m)    (((m) & (MF_CAPTURE | MF_EP)) != 0)
#define M_SAME(a, b)   (((a) & 0x7FFFF) == ((b) & 0x7FFFF))

#define MAX_MOVES  256
#define MAX_PLY    128
#define MAX_GAME   1024

typedef struct {
  move_t moves[MAX_MOVES];
  int    scores[MAX_MOVES];
  int    count;
} movelist_t;

typedef struct {
  move_t   move;
  uint8_t  captured;
  uint8_t  castle;
  int8_t   ep;
  uint8_t  halfmove;
  uint64_t hash;
} undo_t;

typedef struct {
  bb_t     pieces[2][6];   /* [colour][type] */
  bb_t     occ[2];         /* by colour */
  bb_t     all;
  uint8_t  board[64];      /* piece or EMPTY */
  int      side;
  int      castle;
  int      ep;             /* en-passant target square or -1 */
  int      halfmove;
  int      fullmove;
  uint64_t hash;
  int      ply;            /* number of entries in hist[] */
  undo_t   hist[MAX_GAME];
} position_t;

/* ---- bitboard helpers ---- */
static inline int  bb_lsb(bb_t b)    { return __builtin_ctzll(b); }
#if defined(__ARM_ARCH) && !defined(__ARM_FEATURE_MVE_POPCOUNT)
/* Cortex-M has no popcount instruction: inline SWAR instead of a libgcc call */
static inline int bb_popcnt32(uint32_t x) {
  x = x - ((x >> 1) & 0x55555555u);
  x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
  x = (x + (x >> 4)) & 0x0F0F0F0Fu;
  return (int)((x * 0x01010101u) >> 24);
}
static inline int  bb_popcnt(bb_t b) { return bb_popcnt32((uint32_t)b) + bb_popcnt32((uint32_t)(b >> 32)); }
#else
static inline int  bb_popcnt(bb_t b) { return __builtin_popcountll(b); }
#endif
static inline int  bb_poplsb(bb_t *b) { int s = __builtin_ctzll(*b); *b &= *b - 1; return s; }
#define BIT(sq) (1ULL << (sq))

extern bb_t knight_att[64], king_att[64], pawn_att[2][64];
bb_t bishop_attacks(int sq, bb_t occ);
bb_t rook_attacks(int sq, bb_t occ);
static inline bb_t queen_attacks(int sq, bb_t occ) { return bishop_attacks(sq, occ) | rook_attacks(sq, occ); }

void engine_init(void);      /* call once: tables + zobrist keys */

/* ---- position ---- */
int  pos_set_fen(position_t *p, const char *fen);   /* 0 ok, -1 error */
void pos_get_fen(const position_t *p, char *out);
void pos_start(position_t *p);
int  sq_attacked(const position_t *p, int sq, int by);
int  in_check(const position_t *p, int side);
void make_move(position_t *p, move_t m);
void unmake_move(position_t *p);
void make_null(position_t *p);
void unmake_null(position_t *p);
int  is_repetition(const position_t *p);            /* at least once before */
int  is_draw_material(const position_t *p);

/* ---- move generation ---- */
void gen_moves(const position_t *p, movelist_t *ml);     /* pseudo legal */
void gen_captures(const position_t *p, movelist_t *ml);  /* captures + queen promotions */
void gen_legal(position_t *p, movelist_t *ml);
int  make_legal(position_t *p, move_t m);  /* make; if it leaves king in check, undo and return 0 */
uint64_t perft(position_t *p, int depth);

/* ---- notation ---- */
void   move_to_uci(move_t m, char *out);        /* e2e4, e7e8q */
move_t move_from_uci(position_t *p, const char *s);  /* MOVE_NONE if illegal */
void   move_to_san(position_t *p, move_t m, char *out);

/* ---- game state ---- */
enum { GAME_ON, GAME_MATE, GAME_STALEMATE, GAME_DRAW_50, GAME_DRAW_REP, GAME_DRAW_MATERIAL };
int game_state(position_t *p);

/* ---- evaluation ---- */
int evaluate(const position_t *p);   /* from side to move's view, centipawns */

/* ---- search ---- */
#define INF        32000
#define MATE       31000
#define MATE_BOUND (MATE - MAX_PLY)

typedef struct {
  int      max_depth;      /* 0 = unlimited (until time) */
  uint32_t time_ms;        /* soft time limit; 0 = no limit */
  uint64_t max_nodes;      /* 0 = no limit */
  /* platform hooks */
  uint32_t (*now_ms)(void);
  int      (*poll_stop)(void);  /* optional, non-zero = abort */
  void     (*on_iter)(int depth, int score, uint64_t nodes, uint32_t ms, const move_t *pv, int pvlen);
} search_limits_t;

typedef struct {
  move_t   best;
  int      score;
  int      depth;
  uint64_t nodes;
  uint32_t ms;
} search_result_t;

/* buffer for the transposition table (any size, >= 16 bytes per entry) */
void tt_init(void *mem, uint32_t bytes);
void tt_clear(void);
void search_reset(void);          /* new game: clear TT + history */
search_result_t search(position_t *p, const search_limits_t *lim);

#endif
