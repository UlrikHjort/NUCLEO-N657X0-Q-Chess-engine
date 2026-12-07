/***************************************************************************
 --                             N6 Chess - Search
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
/* Search: iterative deepening, aspiration windows, PVS alpha-beta with a
 * transposition table, null move, reverse futility, LMR, late move pruning,
 * killers, history, quiescence search with SEE pruning. */
#include <string.h>
#include <math.h>
#include "chess.h"

/* ------------------------------------------------ transposition table ---- */
enum { TT_NONE, TT_UPPER, TT_LOWER, TT_EXACT };

typedef struct {
  uint32_t key;
  uint32_t move;
  int16_t  score;
  int16_t  eval;
  int8_t   depth;
  uint8_t  flag;
  uint8_t  age;
  uint8_t  pad;
} tt_entry_t;  /* 16 bytes */

static tt_entry_t *tt;
static uint32_t    tt_count;
static uint8_t     tt_age;

void tt_init(void *mem, uint32_t bytes) {
  tt = (tt_entry_t *)mem;
  tt_count = bytes / sizeof(tt_entry_t);
  tt_clear();
}

void tt_clear(void) {
  if (tt) memset(tt, 0, (size_t)tt_count * sizeof(tt_entry_t));
}

static inline tt_entry_t *tt_slot(uint64_t h) {
  return &tt[(uint32_t)(((uint64_t)(uint32_t)h * tt_count) >> 32)];
}

/* mate scores are stored relative to the node */
static inline int score_to_tt(int s, int ply) {
  return s >= MATE_BOUND ? s + ply : s <= -MATE_BOUND ? s - ply : s;
}
static inline int score_from_tt(int s, int ply) {
  return s >= MATE_BOUND ? s - ply : s <= -MATE_BOUND ? s + ply : s;
}

static tt_entry_t *tt_probe(uint64_t h) {
  tt_entry_t *e;
  if (!tt_count) return NULL;
  e = tt_slot(h);
  return (e->flag != TT_NONE && e->key == (uint32_t)(h >> 32)) ? e : NULL;
}

static void tt_store(uint64_t h, int depth, int score, int flag, move_t m, int eval, int ply) {
  tt_entry_t *e;
  uint32_t key = (uint32_t)(h >> 32);
  if (!tt_count) return;
  e = tt_slot(h);
  /* replace if: different position from an older search, or not much deeper */
  if (e->key != key || e->age != tt_age || depth + 3 >= e->depth || flag == TT_EXACT) {
    if (m != MOVE_NONE || e->key != key) e->move = m;
    e->key = key;
    e->score = (int16_t)score_to_tt(score, ply);
    e->eval = (int16_t)eval;
    e->depth = (int8_t)depth;
    e->flag = (uint8_t)flag;
    e->age = tt_age;
  }
}

/* ------------------------------------------------------------- state ---- */
static const search_limits_t *L;
static uint64_t nodes;
static uint32_t t_start;
static int      stopped;
static int      sel_depth;

ENGINE_FAST_DATA static move_t  killers[MAX_PLY][2];
ENGINE_FAST_DATA static int     history[2][64][64];
static move_t  pv[MAX_PLY][MAX_PLY];
ENGINE_FAST_DATA static int     pv_len[MAX_PLY];
ENGINE_FAST_DATA static int     static_eval_stack[MAX_PLY];
ENGINE_FAST_DATA static uint8_t lmr_table[64][64];
static int     lmr_ready;

static const int see_val[7] = { 100, 320, 330, 500, 950, 20000, 0 };

void search_reset(void) {
  tt_clear();
  memset(history, 0, sizeof history);
  memset(killers, 0, sizeof killers);
}

static void check_time(void) {
  if (L->max_nodes && nodes >= L->max_nodes) stopped = 1;
  if (L->time_ms && L->now_ms && L->now_ms() - t_start >= L->time_ms) stopped = 1;
  if (L->poll_stop && L->poll_stop()) stopped = 1;
}

/* --------------------------------------------- static exchange eval ---- */
static bb_t attackers_to(const position_t *p, int sq, bb_t occ) {
  return (pawn_att[BLACK][sq] & p->pieces[WHITE][PAWN]) |
         (pawn_att[WHITE][sq] & p->pieces[BLACK][PAWN]) |
         (knight_att[sq] & (p->pieces[0][KNIGHT] | p->pieces[1][KNIGHT])) |
         (king_att[sq] & (p->pieces[0][KING] | p->pieces[1][KING])) |
         (bishop_attacks(sq, occ) & (p->pieces[0][BISHOP] | p->pieces[1][BISHOP] |
                                     p->pieces[0][QUEEN] | p->pieces[1][QUEEN])) |
         (rook_attacks(sq, occ) & (p->pieces[0][ROOK] | p->pieces[1][ROOK] |
                                   p->pieces[0][QUEEN] | p->pieces[1][QUEEN]));
}

/* Is the static exchange value of move m >= threshold? */
static int see_ge(const position_t *p, move_t m, int threshold) {
  int from = M_FROM(m), to = M_TO(m);
  int swap, side;
  bb_t occ, att, bishops, rooks;

  if (m & (MF_CASTLE | MF_EP) || M_PROMO(m)) return 0 >= threshold;

  swap = (p->board[to] == EMPTY ? 0 : see_val[PTYPE(p->board[to])]) - threshold;
  if (swap < 0) return 0;
  swap = see_val[PTYPE(p->board[from])] - swap;
  if (swap <= 0) return 1;

  occ = p->all ^ BIT(from) ^ BIT(to);
  att = attackers_to(p, to, occ) & occ;
  bishops = p->pieces[0][BISHOP] | p->pieces[1][BISHOP] | p->pieces[0][QUEEN] | p->pieces[1][QUEEN];
  rooks = p->pieces[0][ROOK] | p->pieces[1][ROOK] | p->pieces[0][QUEEN] | p->pieces[1][QUEEN];
  side = p->side;
  {
    int res = 1;
    for (;;) {
      bb_t mine, b;
      int t;
      side ^= 1;
      att &= occ;
      mine = att & p->occ[side];
      if (!mine) break;
      res ^= 1;
      for (t = PAWN; t <= KING; t++) {
        b = mine & p->pieces[side][t];
        if (b) break;
      }
      if (t == KING) {
        /* king can only capture if the other side has no attackers left */
        return (att & p->occ[side ^ 1] & occ) ? res ^ 1 : res;
      }
      swap = see_val[t] - swap;
      if (swap < res) break;
      occ ^= b & -b;
      if (t == PAWN || t == BISHOP || t == QUEEN) att |= bishop_attacks(to, occ) & bishops;
      if (t == ROOK || t == QUEEN) att |= rook_attacks(to, occ) & rooks;
    }
    return res;
  }
}

/* ---------------------------------------------------- move ordering ---- */
#define SC_TT      (1 << 30)
#define SC_GOODCAP (1 << 28)
#define SC_KILLER1 (1 << 27)
#define SC_KILLER2 ((1 << 27) - 1)
#define SC_BADCAP  (-(1 << 28))

static void score_moves(const position_t *p, movelist_t *ml, move_t ttm, int ply) {
  for (int i = 0; i < ml->count; i++) {
    move_t m = ml->moves[i];
    int s;
    if (M_SAME(m, ttm)) {
      s = SC_TT;
    } else if (M_IS_CAP(m) || M_PROMO(m) == QUEEN) {
      int victim = (m & MF_EP) ? PAWN : (p->board[M_TO(m)] == EMPTY ? PAWN : PTYPE(p->board[M_TO(m)]));
      int attacker = PTYPE(p->board[M_FROM(m)]);
      s = see_val[victim] * 16 - attacker + (M_PROMO(m) == QUEEN ? 9000 : 0);
      s += see_ge(p, m, 0) ? SC_GOODCAP : SC_BADCAP;
    } else if (M_SAME(m, killers[ply][0])) {
      s = SC_KILLER1;
    } else if (M_SAME(m, killers[ply][1])) {
      s = SC_KILLER2;
    } else if (M_PROMO(m)) {
      s = -(1 << 27); /* under-promotions last */
    } else {
      s = history[p->side][M_FROM(m)][M_TO(m)];
    }
    ml->scores[i] = s;
  }
}

static move_t pick_next(movelist_t *ml, int i) {
  int best = i;
  for (int j = i + 1; j < ml->count; j++) {
    if (ml->scores[j] > ml->scores[best]) best = j;
  }
  if (best != i) {
    move_t tm = ml->moves[i];
    int ts = ml->scores[i];
    ml->moves[i] = ml->moves[best];
    ml->scores[i] = ml->scores[best];
    ml->moves[best] = tm;
    ml->scores[best] = ts;
  }
  return ml->moves[i];
}

static void update_history(int side, move_t m, int bonus) {
  int *h = &history[side][M_FROM(m)][M_TO(m)];
  /* gravity: keeps values bounded */
  *h += bonus - *h * (bonus < 0 ? -bonus : bonus) / 16384;
}

/* ------------------------------------------------------- quiescence ---- */
static int qsearch(position_t *p, int alpha, int beta, int ply) {
  movelist_t ml;
  int stand, best;
  tt_entry_t *e;

  if ((++nodes & 2047) == 0) check_time();
  if (stopped) return 0;
  if (ply > sel_depth) sel_depth = ply;
  if (ply >= MAX_PLY - 1) return evaluate(p);

  e = tt_probe(p->hash);
  if (e) {
    int s = score_from_tt(e->score, ply);
    if (e->flag == TT_EXACT || (e->flag == TT_LOWER && s >= beta) || (e->flag == TT_UPPER && s <= alpha))
      return s;
  }

  stand = evaluate(p);
  if (stand >= beta) return stand;
  if (stand > alpha) alpha = stand;
  best = stand;

  gen_captures(p, &ml);
  score_moves(p, &ml, MOVE_NONE, ply);
  for (int i = 0; i < ml.count; i++) {
    move_t m = pick_next(&ml, i);
    int score;

    if (ml.scores[i] < SC_GOODCAP - (1 << 20) && !M_PROMO(m)) break; /* only losing captures left */
    /* delta pruning */
    if (!M_PROMO(m)) {
      int victim = (m & MF_EP) ? PAWN : PTYPE(p->board[M_TO(m)]);
      if (stand + see_val[victim] + 200 < alpha) continue;
    }
    if (!make_legal(p, m)) continue;
    score = -qsearch(p, -beta, -alpha, ply + 1);
    unmake_move(p);
    if (stopped) return 0;
    if (score > best) {
      best = score;
      if (score > alpha) {
        alpha = score;
        if (score >= beta) break;
      }
    }
  }
  return best;
}

/* ------------------------------------------------------- main search ---- */
static int has_non_pawns(const position_t *p, int side) {
  return (p->pieces[side][KNIGHT] | p->pieces[side][BISHOP] |
          p->pieces[side][ROOK] | p->pieces[side][QUEEN]) != 0;
}

static int negamax(position_t *p, int depth, int alpha, int beta, int ply, int do_null) {
  int pv_node = beta - alpha > 1;
  int check, eval, best = -INF, legal = 0, flag = TT_UPPER;
  int alpha0 = alpha, improving;
  move_t ttm = MOVE_NONE, best_move = MOVE_NONE;
  move_t quiets[64];
  int nquiets = 0;
  tt_entry_t *e;
  movelist_t ml;

  pv_len[ply] = ply;

  if (ply > 0) {
    if (p->halfmove >= 100 || is_repetition(p) || is_draw_material(p)) return 0;
    /* mate distance pruning */
    if (alpha < -MATE + ply) alpha = -MATE + ply;
    if (beta > MATE - ply - 1) beta = MATE - ply - 1;
    if (alpha >= beta) return alpha;
  }
  if (ply >= MAX_PLY - 1) return evaluate(p);

  check = in_check(p, p->side);
  if (check) depth++;
  if (depth <= 0) return qsearch(p, alpha, beta, ply);

  if ((++nodes & 2047) == 0) check_time();
  if (stopped) return 0;

  e = tt_probe(p->hash);
  if (e) {
    int s = score_from_tt(e->score, ply);
    ttm = e->move;
    if (!pv_node && e->depth >= depth &&
        (e->flag == TT_EXACT || (e->flag == TT_LOWER && s >= beta) || (e->flag == TT_UPPER && s <= alpha))) {
      if (e->flag != TT_UPPER && ttm && !M_IS_CAP(ttm) && !check) {
        /* reward the TT move like a fresh beta cutoff */
        update_history(p->side, ttm, depth * depth);
      }
      return s;
    }
  }

  eval = check ? -INF : (e && e->eval != 0 ? e->eval : evaluate(p));
  static_eval_stack[ply] = eval;
  improving = !check && ply >= 2 && eval > static_eval_stack[ply - 2];

  if (!pv_node && !check) {
    /* reverse futility pruning */
    if (depth <= 6 && eval - 80 * depth + (improving ? 40 : 0) >= beta && eval < MATE_BOUND)
      return eval;

    /* null move pruning */
    if (do_null && depth >= 3 && eval >= beta && has_non_pawns(p, p->side)) {
      int r = 3 + depth / 4 + ((eval - beta) / 200 > 2 ? 2 : (eval - beta) / 200);
      int s;
      make_null(p);
      s = -negamax(p, depth - 1 - r, -beta, -beta + 1, ply + 1, 0);
      unmake_null(p);
      if (stopped) return 0;
      if (s >= beta) return s >= MATE_BOUND ? beta : s;
    }
  }

  /* internal iterative reduction: no TT move in a deep node -> search shallower */
  if (depth >= 4 && ttm == MOVE_NONE) depth--;

  gen_moves(p, &ml);
  score_moves(p, &ml, ttm, ply);

  for (int i = 0; i < ml.count; i++) {
    move_t m = pick_next(&ml, i);
    int quiet = !M_IS_CAP(m) && !M_PROMO(m);
    int score, new_depth, gives_check;

    if (best > -MATE_BOUND && !check && quiet && !pv_node) {
      /* late move pruning */
      if (depth <= 4 && legal >= 3 + depth * depth * (improving ? 2 : 1)) continue;
      /* futility pruning */
      if (depth <= 3 && eval + 100 + 90 * depth <= alpha) continue;
    }
    /* skip clearly losing captures at shallow depth */
    if (!pv_node && !check && !quiet && depth <= 4 && best > -MATE_BOUND &&
        ml.scores[i] < 0 && !see_ge(p, m, -100 * depth))
      continue;

    if (!make_legal(p, m)) continue;
    legal++;
    gives_check = in_check(p, p->side);
    new_depth = depth - 1;

    if (legal == 1) {
      score = -negamax(p, new_depth, -beta, -alpha, ply + 1, 1);
    } else {
      int r = 0;
      if (depth >= 3 && legal > 2 + pv_node && quiet && !gives_check && !check) {
        r = lmr_table[depth < 64 ? depth : 63][legal < 64 ? legal : 63];
        if (!pv_node) r++;
        if (!improving) r++;
        if (M_SAME(m, killers[ply][0]) || M_SAME(m, killers[ply][1])) r--;
        r -= history[p->side ^ 1][M_FROM(m)][M_TO(m)] / 6000;
        if (r < 0) r = 0;
        if (r > new_depth - 1) r = new_depth - 1;
      }
      score = -negamax(p, new_depth - r, -alpha - 1, -alpha, ply + 1, 1);
      if (score > alpha && r > 0)
        score = -negamax(p, new_depth, -alpha - 1, -alpha, ply + 1, 1);
      if (score > alpha && score < beta)
        score = -negamax(p, new_depth, -beta, -alpha, ply + 1, 1);
    }
    unmake_move(p);
    if (stopped) return 0;

    if (score > best) {
      best = score;
      if (score > alpha) {
        best_move = m;
        alpha = score;
        flag = TT_EXACT;
        pv[ply][ply] = m;
        for (int k = ply + 1; k < pv_len[ply + 1]; k++) pv[ply][k] = pv[ply + 1][k];
        pv_len[ply] = pv_len[ply + 1];

        if (score >= beta) {
          flag = TT_LOWER;
          if (quiet) {
            int bonus = depth * depth;
            if (!M_SAME(killers[ply][0], m)) {
              killers[ply][1] = killers[ply][0];
              killers[ply][0] = m;
            }
            update_history(p->side, m, bonus);
            for (int q = 0; q < nquiets; q++) update_history(p->side, quiets[q], -bonus);
          }
          break;
        }
      }
    }
    if (quiet && nquiets < 64) quiets[nquiets++] = m;
  }

  if (legal == 0) return check ? -MATE + ply : 0;

  if (flag == TT_EXACT && alpha0 == alpha) flag = TT_UPPER;
  tt_store(p->hash, depth, best, flag, best_move, check ? 0 : eval, ply);
  return best;
}

search_result_t search(position_t *p, const search_limits_t *lim) {
  search_result_t res = { MOVE_NONE, 0, 0, 0, 0 };
  int max_depth = lim->max_depth > 0 && lim->max_depth < MAX_PLY - 4 ? lim->max_depth : MAX_PLY - 4;
  int score = 0;
  movelist_t legal;

  if (!lmr_ready) {
    for (int d = 1; d < 64; d++)
      for (int n = 1; n < 64; n++)
        lmr_table[d][n] = (uint8_t)(0.5 + log((double)d) * log((double)n) / 2.4);
    lmr_ready = 1;
  }

  L = lim;
  nodes = 0;
  stopped = 0;
  t_start = lim->now_ms ? lim->now_ms() : 0;
  tt_age++;
  memset(killers, 0, sizeof killers);
  /* age the history so old games/moves fade */
  for (int c = 0; c < 2; c++)
    for (int a = 0; a < 64; a++)
      for (int b = 0; b < 64; b++)
        history[c][a][b] /= 2;

  gen_legal(p, &legal);
  if (legal.count == 0) return res;
  res.best = legal.moves[0];
  if (legal.count == 1 && lim->time_ms) {
    /* forced move: answer immediately */
    res.depth = 1;
    return res;
  }

  for (int depth = 1; depth <= max_depth; depth++) {
    int delta = 25, alpha = -INF, beta = INF, s;
    sel_depth = 0;
    if (depth >= 5) {
      alpha = score - delta;
      beta = score + delta;
    }
    for (;;) {
      s = negamax(p, depth, alpha, beta, 0, 0);
      if (stopped) break;
      if (s <= alpha) {
        beta = (alpha + beta) / 2;
        alpha = s - delta > -INF ? s - delta : -INF;
      } else if (s >= beta) {
        beta = s + delta < INF ? s + delta : INF;
      } else {
        break;
      }
      delta += delta / 2 + 10;
      if (delta > 1000) { alpha = -INF; beta = INF; }
    }
    if (stopped && depth > 1) break;

    score = s;
    if (pv_len[0] > 0) res.best = pv[0][0];
    res.score = score;
    res.depth = depth;
    res.nodes = nodes;
    res.ms = lim->now_ms ? lim->now_ms() - t_start : 0;
    if (lim->on_iter) lim->on_iter(depth, score, nodes, res.ms, pv[0], pv_len[0]);

    /* found a mate: no need to go deeper than needed */
    if (score >= MATE_BOUND && MATE - score <= depth) break;
    /* unlikely to finish the next iteration in time */
    if (lim->time_ms && res.ms > lim->time_ms / 2) break;
  }
  res.nodes = nodes;
  res.ms = lim->now_ms ? lim->now_ms() - t_start : 0;
  return res;
}
