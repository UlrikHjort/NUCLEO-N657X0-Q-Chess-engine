/***************************************************************************
 --                         N6 Chess - User interface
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
/* Chess game user interface: board + side panel on the 480x320 display,
 * input from the touch panel, the UART console and the user button. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "main.h"
#include "board.h"
#include "lcd.h"
#include "gfx.h"
#include "touch.h"
#include "chess.h"
#include "ui.h"
#include "settings.h"
#include "screenshot.h"

#ifndef USE_TOUCH
#define USE_TOUCH 0   /* MAR3501 has no touch panel; set to 1 for a touch shield */
#endif

/* ------------------------------------------------------------ layout ---- */
#define SQ_PX     40
#define PANEL_X   320
#define PANEL_W   160

#define C_LIGHT    rgb565(240, 217, 181)
#define C_DARK     rgb565(181, 136, 99)
#define C_LIGHT_HL rgb565(247, 236, 116)
#define C_DARK_HL  rgb565(218, 195, 72)
#define C_SEL      rgb565(120, 190, 110)
#define C_CHECK    rgb565(230, 70, 60)
#define C_DOT      rgb565(70, 110, 60)
#define C_PANEL    rgb565(38, 36, 33)
#define C_TEXT     rgb565(230, 230, 230)
#define C_DIM      rgb565(150, 150, 150)
#define C_ACCENT   rgb565(129, 182, 76)
#define C_BTN      rgb565(70, 68, 64)
#define C_BTN_HI   rgb565(70, 120, 200)
#define C_CURSOR   rgb565(40, 110, 230)

/* panel rows */
#define Y_TITLE   0
#define Y_STATUS  30
#define Y_INFO    54
#define Y_MOVES   78
#define MOVE_ROWS 8
#define Y_HINT    216
#define ROW_H     17
#define Y_BTN     236
#define BTN_H     38

/* --------------------------------------------------------------- game ---- */
static ENGINE_FAST_DATA position_t pos;   /* hot: every make/unmake */
static char san_hist[MAX_GAME][10];
static int  engine_side = BLACK;   /* -1 = nobody (two players) */
static int  play_as = 0;           /* new game setting: 0 White, 1 Black, 2 Random, 3 two players */
static const char *const play_names[4] = { "White", "Black", "Random", "2 players" };
static int  setup_active, setup_idx;
static int  auto_board = 1;

static void save_settings(void);
static int  flipped = 0;
static int  level = 5;
static int  selected = -1;
static movelist_t sel_moves;
static char info_line[64];
static int verbose;

/* what is currently drawn on each square, to redraw only changes */
static uint32_t drawn[64];
static uint16_t tile_buf[SQ_PX * SQ_PX];

static uint8_t tt_mem[1792 * 1024 - 1024] RAM_EXT;

static const struct { int depth; uint32_t ms; const char *name; } levels[9] = {
  { 0, 0, "" },
  { 1, 0, "1 (depth 1)" }, { 2, 0, "2 (depth 2)" }, { 4, 0, "3 (depth 4)" },
  { 0, 200, "4 (0.2 s)" }, { 0, 500, "5 (0.5 s)" }, { 0, 1000, "6 (1 s)" },
  { 0, 3000, "7 (3 s)" }, { 0, 10000, "8 (10 s)" },
};

static int view_sq(int sq) { return flipped ? 63 - sq : sq; }

static void square_xy(int sq, int *x, int *y) {
  int v = view_sq(sq);
  *x = FILE_OF(v) * SQ_PX;
  *y = (7 - RANK_OF(v)) * SQ_PX;
}

static __attribute__((unused)) int xy_square(int x, int y) {
  int f = x / SQ_PX, r = 7 - y / SQ_PX;
  if (x < 0 || x >= 8 * SQ_PX || y < 0 || y >= 8 * SQ_PX) return -1;
  return view_sq(SQ(f, r));
}

static void save_settings(void) {
  settings_t st = { (uint8_t)play_as, (uint8_t)level, (uint8_t)(auto_board ? 1 : 0), 0 };
  if (settings_save(&st) != 0) printf("settings: save failed\n");
}

/* ------------------------------------------------------------- board ---- */
enum { F_LAST = 1, F_SEL = 2, F_CHECK = 4, F_DOT = 8, F_RING = 16, F_CURSOR = 32 };
static int cursor_sq = -1;

static uint32_t square_state(int sq) {
  uint32_t fl = 0;
  if (pos.ply > 0) {
    move_t lm = pos.hist[pos.ply - 1].move;
    if (lm && (M_FROM(lm) == sq || M_TO(lm) == sq)) fl |= F_LAST;
  }
  if (sq == selected) fl |= F_SEL;
  if (sq == cursor_sq) fl |= F_CURSOR;
  if (PTYPE(pos.board[sq]) == KING && pos.board[sq] != EMPTY &&
      PCOLOR(pos.board[sq]) == pos.side && in_check(&pos, pos.side))
    fl |= F_CHECK;
  for (int i = 0; i < sel_moves.count; i++) {
    if (M_TO(sel_moves.moves[i]) == sq) {
      fl |= pos.board[sq] != EMPTY || (sel_moves.moves[i] & MF_EP) ? F_RING : F_DOT;
      break;
    }
  }
  return (uint32_t)pos.board[sq] | (fl << 8) | ((uint32_t)flipped << 16) | 0x80000000u;
}

static void draw_square(int sq, uint32_t st) {
  tile_t t = { tile_buf, SQ_PX, SQ_PX };
  int light = (FILE_OF(sq) + RANK_OF(sq)) & 1;
  int pc = st & 0xFF, fl = (st >> 8) & 0xFF;
  int x, y, v = view_sq(sq);
  uint16_t base = light ? C_LIGHT : C_DARK;

  if (fl & F_LAST) base = light ? C_LIGHT_HL : C_DARK_HL;
  if (fl & F_SEL) base = C_SEL;
  tile_fill(&t, base);
  if (fl & F_CHECK) {
    tile_disc(&t, 20, 20, 19, C_CHECK);
  }

  /* coordinates along the bottom and left edge of the view */
  {
    uint16_t cc = light ? C_DARK : C_LIGHT;
    char s[2] = { 0, 0 };
    if (RANK_OF(v) == 0) {
      s[0] = (char)('a' + FILE_OF(sq));
      tile_text(&t, SQ_PX - 9, SQ_PX - 15, &font_small, s, cc);
    }
    if (FILE_OF(v) == 0) {
      s[0] = (char)('1' + RANK_OF(sq));
      tile_text(&t, 2, 0, &font_small, s, cc);
    }
  }

  if (pc != EMPTY) {
    int tp = PTYPE(pc), off = (SQ_PX - PIECE_SIZE) / 2;
    if (PCOLOR(pc) == WHITE) {
      tile_alpha(&t, off, off, PIECE_SIZE, PIECE_SIZE, piece_sil[tp], rgb565(255, 255, 255));
      tile_alpha(&t, off, off, PIECE_SIZE, PIECE_SIZE, piece_outline[tp], rgb565(0, 0, 0));
    } else {
      tile_alpha(&t, off, off, PIECE_SIZE, PIECE_SIZE, piece_sil[tp], rgb565(200, 200, 200));
      tile_alpha(&t, off, off, PIECE_SIZE, PIECE_SIZE, piece_solid[tp], rgb565(15, 15, 15));
    }
  }
  if (fl & F_DOT) tile_disc(&t, 20, 20, 6, C_DOT);
  if (fl & F_RING) {
    tile_frame(&t, 0, 0, SQ_PX, SQ_PX, 3, C_DOT);
  }
  if (fl & F_CURSOR) {
    tile_frame(&t, 0, 0, SQ_PX, SQ_PX, 4, C_CURSOR);
  }
  square_xy(sq, &x, &y);
  tile_blit(&t, x, y);
}

static void draw_board(int force) {
  for (int sq = 0; sq < 64; sq++) {
    uint32_t st = square_state(sq);
    if (force || st != drawn[sq]) {
      draw_square(sq, st);
      drawn[sq] = st;
    }
  }
}

/* ------------------------------------------------------------- panel ---- */
static const char *btn_label[4] = { "New", "Undo", "Flip", "Level" };

static void draw_button(int i, int pressed) {
  static uint16_t buf[80 * BTN_H];
  tile_t t = { buf, 78, BTN_H - 2 };
  int x = PANEL_X + (i & 1) * 80 + 1, y = Y_BTN + (i >> 1) * BTN_H + 1;
  char s[16];
  const font_t *f = &font_large;
  tile_fill(&t, pressed ? C_BTN_HI : C_BTN);
  if (setup_active) {
    static const char *const setup_label[4] = { NULL, NULL, "Start", "Back" };
    if (i == 0) snprintf(s, sizeof s, "%s", play_names[play_as]);
    else if (i == 1) snprintf(s, sizeof s, "Level %d", level);
    else snprintf(s, sizeof s, "%s", setup_label[i]);
  } else if (i == 3) snprintf(s, sizeof s, "Level %d", level);
  else snprintf(s, sizeof s, "%s", btn_label[i]);
  if (text_width(f, s) > 74) f = &font_small;
  tile_text(&t, (78 - text_width(f, s)) / 2, (BTN_H - 2 - f->height) / 2, f, s, C_TEXT);
  tile_blit(&t, x, y);
}

static void draw_status(const char *s, uint16_t c) {
  gfx_text_box(PANEL_X, Y_STATUS, PANEL_W, 24, &font_bold, s, c, C_PANEL, 1);
}

static void draw_info(void) {
  gfx_text_box(PANEL_X, Y_INFO, PANEL_W, 20, &font_small, info_line, C_DIM, C_PANEL, 1);
}

static void draw_moves(void) {
  /* show the last MOVE_ROWS full moves */
  int nfull = (pos.ply + 1) / 2;
  int first = nfull > MOVE_ROWS ? nfull - MOVE_ROWS : 0;
  /* ply 0 might be black's move if the game started from a FEN with black to move;
   * keep it simple and number from the start position */
  for (int row = 0; row < MOVE_ROWS; row++) {
    static uint16_t buf[PANEL_W * ROW_H];
    tile_t t = { buf, PANEL_W, ROW_H };
    int mv = first + row;
    tile_fill(&t, C_PANEL);
    if (mv < nfull) {
      char num[12];
      int wp = mv * 2, bp = mv * 2 + 1;
      snprintf(num, sizeof num, "%d.", mv + 1);
      tile_text(&t, 6, 1, &font_small, num, C_DIM);
      tile_text(&t, 36, 1, &font_small, san_hist[wp], wp == pos.ply - 1 ? C_ACCENT : C_TEXT);
      if (bp < pos.ply)
        tile_text(&t, 98, 1, &font_small, san_hist[bp], bp == pos.ply - 1 ? C_ACCENT : C_TEXT);
    }
    tile_blit(&t, PANEL_X, Y_MOVES + row * ROW_H);
  }
}

static void draw_panel(void) {
  lcd_fill(PANEL_X, 0, PANEL_W, LCD_HEIGHT, C_PANEL);
  gfx_text_box(PANEL_X, Y_TITLE, PANEL_W, 28, &font_large, "N6 Chess", C_ACCENT, C_PANEL, 1);
  draw_moves();
  draw_info();
  for (int i = 0; i < 4; i++) draw_button(i, 0);
}

static void update_status(void) {
  int st = game_state(&pos);
  const char *side = pos.side == WHITE ? "White" : "Black";
  char s[40];
  /* game over: short headline in the status line, result in the info line */
  if (st != GAME_ON) {
    static const char *const why[] = { "", "", "stalemate", "50 move rule", "repetition", "insufficient material" };
    if (st == GAME_MATE) {
      draw_status("Checkmate", C_ACCENT);
      snprintf(info_line, sizeof info_line, "%s   %s wins",
               pos.side == WHITE ? "0-1" : "1-0", pos.side == WHITE ? "Black" : "White");
    } else {
      draw_status("Draw", C_ACCENT);
      snprintf(info_line, sizeof info_line, "1/2-1/2   %s", why[st]);
    }
    draw_info();
    return;
  }
  snprintf(s, sizeof s, "%s to move%s", side, in_check(&pos, pos.side) ? " +" : "");
  draw_status(s, C_TEXT);
}

/* ------------------------------------------------------------ actions ---- */
static void clear_selection(void) {
  selected = -1;
  sel_moves.count = 0;
}

static void do_move(move_t m) {
  move_to_san(&pos, m, san_hist[pos.ply]);
  make_move(&pos, m);
  clear_selection();
  draw_board(0);
  draw_moves();
  update_status();
}

static void new_game(const char *fen) {
  if (!fen || pos_set_fen(&pos, fen) != 0) pos_start(&pos);
  if (play_as == 3) {
    engine_side = -1;
    flipped = 0;
  } else {
    int human = play_as == 2 ? (int)(cycles() >> 3) & 1 : play_as;
    engine_side = human ^ 1;
    flipped = human == BLACK;
  }
  save_settings();
  printf("new game: you play %s, level %s\n",
         engine_side < 0 ? "both sides" : engine_side == BLACK ? "White" : "Black", levels[level].name);
  search_reset();
  clear_selection();
  info_line[0] = 0;
  draw_board(1);
  draw_panel();
  update_status();
}

static void undo(void) {
  if (pos.ply == 0) return;
  unmake_move(&pos);
  /* take back the engine's reply too so it is the human's turn again */
  if (pos.side == engine_side && pos.ply > 0) unmake_move(&pos);
  clear_selection();
  draw_board(0);
  draw_moves();
  update_status();
}

static void flip(void) {
  flipped ^= 1;
  if (engine_side >= 0) engine_side ^= 1;
  clear_selection();
  draw_board(1);
}

/* ------------------------------------------------------------- engine ---- */
static uint32_t now_ms(void) { return HAL_GetTick(); }

static int demo, demo_stop_req;
static uint32_t demo_over_t;

static int poll_stop(void) {
  /* blue button = "move now" (in demo mode: stop the demo) */
  if (button_pressed()) {
    if (demo) demo_stop_req = 1;
    return 1;
  }
  return 0;
}

/* a little opening variety for the demo games */
static move_t demo_book_move(void) {
  static const char *const white[] = { "e2e4", "d2d4", "c2c4", "g1f3" };
  static const char *const black[] = { "e7e5", "c7c5", "e7e6", "c7c6", "d7d5", "g8f6", "g7g6", "d7d6" };
  static uint32_t rnd;
  move_t m;
  rnd = rnd * 1664525u + 1013904223u + cycles();
  if (pos.ply == 0) return move_from_uci(&pos, white[(rnd >> 16) % 4]);
  for (int tries = 0; tries < 8; tries++) {
    m = move_from_uci(&pos, black[((rnd >> 16) + tries) % 8]);
    if (m != MOVE_NONE) return m;
  }
  return MOVE_NONE;
}

static void on_iter(int depth, int score, uint64_t nodes, uint32_t ms, const move_t *pv, int pvlen) {
  char sc[16];
  int s = pos.side == WHITE ? score : -score;  /* white's point of view */
  (void)pv;
  (void)pvlen;
  if (score >= MATE_BOUND) snprintf(sc, sizeof sc, "#%d", (MATE - score + 1) / 2);
  else if (score <= -MATE_BOUND) snprintf(sc, sizeof sc, "#-%d", (MATE + score) / 2);
  else snprintf(sc, sizeof sc, "%+d.%02d", s / 100, abs(s) % 100);
  if (nodes >= 1000000)
    snprintf(info_line, sizeof info_line, "d%d %s %lu.%luM %luk/s", depth, sc,
             (unsigned long)(nodes / 1000000), (unsigned long)(nodes / 100000 % 10),
             (unsigned long)(ms ? nodes / ms : 0));
  else
    snprintf(info_line, sizeof info_line, "d%d %s %luk %luk/s", depth, sc,
             (unsigned long)(nodes / 1000), (unsigned long)(ms ? nodes / ms : 0));
  draw_info();
  if (verbose) printf("info depth %d score %d nodes %lu time %lu\n", depth, score, (unsigned long)nodes, (unsigned long)ms);
}

static void engine_move(void) {
  search_limits_t lim = {0};
  search_result_t r;
  lim.max_depth = levels[level].depth;
  lim.time_ms = levels[level].ms;
  lim.now_ms = now_ms;
  lim.poll_stop = poll_stop;
  lim.on_iter = on_iter;

  draw_status("Thinking...", C_ACCENT);
  led_set(1, 1);
  r = search(&pos, &lim);
  led_set(1, 0);
  while (button_pressed()) {}
  if (r.best != MOVE_NONE) do_move(r.best);
}

/* -------------------------------------------------------------- input ---- */
#if USE_TOUCH
static int ask_promotion(void) {
  /* replace the buttons with Q R B N choices */
  static const int types[4] = { QUEEN, ROOK, BISHOP, KNIGHT };
  int x, y;
  for (int i = 0; i < 4; i++) {
    static uint16_t buf[80 * BTN_H];
    tile_t t = { buf, 78, BTN_H - 2 };
    tile_fill(&t, C_BTN);
    tile_alpha(&t, 20, -1, PIECE_SIZE, PIECE_SIZE, piece_sil[types[i]], rgb565(255, 255, 255));
    tile_alpha(&t, 20, -1, PIECE_SIZE, PIECE_SIZE, piece_outline[types[i]], 0);
    tile_blit(&t, PANEL_X + (i & 1) * 80 + 1, Y_BTN + (i >> 1) * BTN_H + 1);
  }
  draw_status("Promote to?", C_ACCENT);
  for (;;) {
    while (touch_read(&x, &y)) HAL_Delay(10);
    while (!touch_read(&x, &y)) HAL_Delay(10);
    if (x >= PANEL_X && y >= Y_BTN) {
      int i = ((y - Y_BTN) / BTN_H) * 2 + (x - PANEL_X) / 80;
      while (touch_read(&x, &y)) HAL_Delay(10);
      for (int b = 0; b < 4; b++) draw_button(b, 0);
      return types[i & 3];
    }
  }
}

static void tap_board(int sq) {
  /* tap on a destination of the selected piece */
  if (selected >= 0) {
    move_t m = MOVE_NONE;
    int promo = 0;
    for (int i = 0; i < sel_moves.count; i++) {
      if (M_TO(sel_moves.moves[i]) == sq) {
        m = sel_moves.moves[i];
        if (M_PROMO(m)) promo = 1;
        break;
      }
    }
    if (m != MOVE_NONE) {
      if (promo) {
        int t = ask_promotion();
        for (int i = 0; i < sel_moves.count; i++)
          if (M_TO(sel_moves.moves[i]) == sq && M_PROMO(sel_moves.moves[i]) == t)
            m = sel_moves.moves[i];
      }
      do_move(m);
      return;
    }
  }

  /* (re)select one of our pieces */
  clear_selection();
  if (pos.board[sq] != EMPTY && PCOLOR(pos.board[sq]) == pos.side) {
    movelist_t all;
    selected = sq;
    gen_legal(&pos, &all);
    for (int i = 0; i < all.count; i++)
      if (M_FROM(all.moves[i]) == sq) sel_moves.moves[sel_moves.count++] = all.moves[i];
  }
  draw_board(0);
}

#endif /* USE_TOUCH */

/* ------------------------------------------------------------- menu ---- */
#define MENU_BACK 4

static void menu_action(int i) {
  switch (i) {
    case 1: undo(); break;
    case 2: flip(); break;
    case 3:
      level = level % 8 + 1;
      snprintf(info_line, sizeof info_line, "Level %s", levels[level].name);
      draw_info();
      printf("level %s\n", levels[level].name);
      save_settings();
      break;
    default: break;
  }
  draw_button(3, 0);
}

#if USE_TOUCH
static void tap_button(int i) {
  draw_button(i, 1);
  menu_action(i);
  draw_button(i, 0);
}

static void handle_touch(void) {
  static int was_down;
  int x, y;
  int down = touch_read(&x, &y);

  if (down && !was_down) {
    if (x < 8 * SQ_PX) {
      int sq = xy_square(x, y);
      if (sq >= 0 && pos.side != engine_side && game_state(&pos) == GAME_ON) tap_board(sq);
    } else if (y >= Y_BTN) {
      tap_button(((y - Y_BTN) / BTN_H) * 2 + (x - PANEL_X) / 80);
    }
  }
  was_down = down;
}
#endif

/* ------------------------------------------------- one-button input ---- */
/*
 * short press      : next item
 * long press  >0.5s: select / confirm
 * hold        >1.5s: menu (New, Undo, Flip, Level, Back)
 */
#define LONG_MS   500
#define MENU_MS   1500

enum { BM_PIECE, BM_DEST, BM_PROMO, BM_MENU, BM_SETUP };
static int bmode = BM_PIECE;
static int list[66], nlist, lidx;
static int menu_idx;
static const int promo_types[4] = { QUEEN, ROOK, BISHOP, KNIGHT };
static const char *promo_names[4] = { "Queen", "Rook", "Bishop", "Knight" };
static int promo_to;

static void draw_hint(const char *s) {
  gfx_text_box(PANEL_X, Y_HINT, PANEL_W, 18, &font_small, s, C_DIM, C_PANEL, 1);
}

/* order squares as seen on the screen: top row first, left to right */
static int view_key(int sq) { int v = view_sq(sq); return (7 - RANK_OF(v)) * 8 + FILE_OF(v); }

static void sort_list(void) {
  for (int i = 1; i < nlist; i++)
    for (int j = i; j > 0 && view_key(list[j]) < view_key(list[j - 1]); j--) {
      int t = list[j]; list[j] = list[j - 1]; list[j - 1] = t;
    }
}

static int human_turn(void) {
  return !demo && pos.side != engine_side && game_state(&pos) == GAME_ON;
}

/* (re)build the list of movable pieces; keep the cursor where it was if possible */
static void enter_piece_mode(void) {
  movelist_t all;
  int keep = cursor_sq;
  bmode = BM_PIECE;
  clear_selection();
  nlist = 0;
  lidx = 0;
  cursor_sq = -1;
  if (human_turn()) {
    gen_legal(&pos, &all);
    for (int i = 0; i < all.count; i++) {
      int f = M_FROM(all.moves[i]), seen = 0;
      for (int k = 0; k < nlist; k++) if (list[k] == f) seen = 1;
      if (!seen) list[nlist++] = f;
    }
    sort_list();
    for (int k = 0; k < nlist; k++) if (list[k] == keep) lidx = k;
    if (nlist) cursor_sq = list[lidx];
    draw_hint("short: next  long: select");
  } else {
    draw_hint(demo ? "Demo - button: stop" : "hold: menu");
  }
  draw_board(0);
}

static void enter_dest_mode(int from) {
  movelist_t all;
  bmode = BM_DEST;
  selected = from;
  sel_moves.count = 0;
  gen_legal(&pos, &all);
  nlist = 0;
  for (int i = 0; i < all.count; i++) {
    if (M_FROM(all.moves[i]) != from) continue;
    sel_moves.moves[sel_moves.count++] = all.moves[i];
    {
      int t = M_TO(all.moves[i]), seen = 0;
      for (int k = 0; k < nlist; k++) if (list[k] == t) seen = 1;
      if (!seen) list[nlist++] = t;
    }
  }
  sort_list();
  list[nlist++] = from;          /* last entry: back to piece selection */
  lidx = 0;
  cursor_sq = list[0];
  draw_hint("long: move   (piece = back)");
  draw_board(0);
}

static void show_promo(void) {
  char s[40];
  snprintf(s, sizeof s, "Promote: %s", promo_names[lidx]);
  draw_status(s, C_ACCENT);
}

static void show_menu(void) {
  for (int i = 0; i < 4; i++) draw_button(i, i == menu_idx);
  draw_status(menu_idx == MENU_BACK ? "Menu: Back" : "Menu", C_ACCENT);
  draw_hint("short: next   long: choose");
}

static void show_setup(void) {
  static const char *const hints[4] = { "long: change side", "long: change level", "long: start game", "long: back" };
  setup_active = 1;
  for (int i = 0; i < 4; i++) draw_button(i, i == setup_idx);
  draw_status("New game", C_ACCENT);
  snprintf(info_line, sizeof info_line, "You: %s   Level %s", play_names[play_as], levels[level].name);
  draw_info();
  draw_hint(hints[setup_idx]);
}

static void end_setup(void) {
  setup_active = 0;
  for (int i = 0; i < 4; i++) draw_button(i, 0);
}

static void play_dest(int to) {
  move_t m = MOVE_NONE;
  for (int i = 0; i < sel_moves.count; i++)
    if (M_TO(sel_moves.moves[i]) == to) { m = sel_moves.moves[i]; break; }
  if (m == MOVE_NONE) return;
  if (M_PROMO(m)) {
    bmode = BM_PROMO;
    promo_to = to;
    lidx = 0;
    show_promo();
    return;
  }
  cursor_sq = to;
  do_move(m);
  enter_piece_mode();
}

static void button_short(void) {
  switch (bmode) {
    case BM_PIECE:
    case BM_DEST:
      if (!nlist) { menu_idx = 0; bmode = BM_MENU; show_menu(); return; }
      lidx = (lidx + 1) % nlist;
      cursor_sq = list[lidx];
      draw_board(0);
      break;
    case BM_PROMO:
      lidx = (lidx + 1) % 4;
      show_promo();
      break;
    case BM_MENU:
      menu_idx = (menu_idx + 1) % 5;
      show_menu();
      break;
    case BM_SETUP:
      setup_idx = (setup_idx + 1) % 4;
      show_setup();
      break;
  }
}

static void button_long(void) {
  switch (bmode) {
    case BM_PIECE:
      if (!nlist) { menu_idx = 0; bmode = BM_MENU; show_menu(); return; }
      enter_dest_mode(list[lidx]);
      break;
    case BM_DEST:
      if (list[lidx] == selected) {
        cursor_sq = selected;
        enter_piece_mode();
      } else {
        play_dest(list[lidx]);
      }
      break;
    case BM_PROMO:
      for (int i = 0; i < sel_moves.count; i++) {
        move_t m = sel_moves.moves[i];
        if (M_TO(m) == promo_to && M_PROMO(m) == promo_types[lidx]) {
          cursor_sq = promo_to;
          do_move(m);
          break;
        }
      }
      enter_piece_mode();
      break;
    case BM_MENU: {
      int i = menu_idx;
      for (int b = 0; b < 4; b++) draw_button(b, 0);
      update_status();
      if (i == 0) {
        bmode = BM_SETUP;
        setup_idx = 0;
        show_setup();
        break;
      }
      if (i != MENU_BACK) menu_action(i);
      enter_piece_mode();
      break;
    }
    case BM_SETUP:
      switch (setup_idx) {
        case 0: play_as = (play_as + 1) % 4; show_setup(); break;
        case 1: level = level % 8 + 1; show_setup(); break;
        case 2: end_setup(); new_game(NULL); enter_piece_mode(); break;
        default:
          end_setup();
          info_line[0] = 0;
          draw_info();
          update_status();
          enter_piece_mode();
          break;
      }
      break;
  }
}

static void handle_button(void) {
  static int down, stage;
  static uint32_t t_down;
  int b = button_pressed();
  uint32_t now = HAL_GetTick();

  if (b && !down) {
    down = 1;
    stage = 0;
    t_down = now;
  } else if (b && down) {
    uint32_t d = now - t_down;
    if (d >= LONG_MS && stage < 1) {
      stage = 1;
      led_set(0, 1);                     /* green: release = select */
      draw_hint(bmode == BM_MENU || bmode == BM_SETUP ? "release: choose" : "release: select");
    }
    if (d >= MENU_MS && stage < 2 && bmode != BM_MENU && bmode != BM_SETUP) {
      stage = 2;
      led_set(2, 1);                     /* red: release = menu */
      draw_hint("release: menu");
    }
  } else if (!b && down) {
    uint32_t d = now - t_down;
    down = 0;
    led_set(0, 0);
    led_set(2, 0);
    if (d < 30) return;                  /* contact bounce */
    if (stage == 2) {
      if (setup_active) end_setup();
      menu_idx = 0;
      bmode = BM_MENU;
      clear_selection();
      cursor_sq = -1;
      draw_board(0);
      show_menu();
    } else if (stage == 1) {
      button_long();
    } else {
      button_short();
    }
    if (bmode == BM_PIECE && stage != 1)
      draw_hint(human_turn() ? "short: next  long: select" : "hold: menu");
  }
}

/* ----------------------------------------------------------- console ---- */

static void print_board(void) {
  static const char pc[] = "PNBRQK??pnbrqk?.";
  printf("\n   +-----------------+\n");
  for (int row = 0; row < 8; row++) {
    int r = flipped ? row : 7 - row;
    printf(" %d | ", r + 1);
    for (int col = 0; col < 8; col++) {
      int f = flipped ? 7 - col : col;
      printf("%c ", pc[pos.board[SQ(f, r)]]);
    }
    printf("|\n");
  }
  printf("   +-----------------+\n     %s\n", flipped ? "h g f e d c b a" : "a b c d e f g h");
  {
    int st = game_state(&pos);
    static const char *res[] = { "", "checkmate", "stalemate", "draw (50 moves)", "draw (repetition)", "draw (material)" };
    if (st != GAME_ON) printf("   %s\n", res[st]);
    else printf("   %s to move%s\n", pos.side == WHITE ? "White" : "Black", in_check(&pos, pos.side) ? " (check)" : "");
  }
}

static void print_moves(void) {
  movelist_t ml;
  char san[12];
  gen_legal(&pos, &ml);
  printf("%d legal moves:", ml.count);
  for (int i = 0; i < ml.count; i++) {
    move_to_san(&pos, ml.moves[i], san);
    printf(" %s", san);
  }
  printf("\n");
}

static void print_help(void) {
  printf("\n"
         "  e2e4, e7e8q   play a move (UCI notation); SAN like Nf3 also works\n"
         "  new [side]    new game; side = white|black|random|both (2 players)\n"
         "  undo          take back a move\n"
         "  flip          swap sides          go       engine plays the side to move\n"
         "  level [1-8]   show/set strength   fen <F>  set up a position\n"
         "  board         show the board      moves    list legal moves\n"
         "  auto on|off   board after each move   info on|off  engine search output\n"
         "  d             print FEN           bench    5 s search benchmark\n"
         "  defaults      reset the saved settings (White, level 5)\n"
         "  demo / stop   engine plays itself, game after game (button also stops)\n"
         "  shot          screenshot over the serial port (tools/screenshot.py)\n"
         "  perft <n>     move generator test\n\n");
}

/* accept SAN too: compare against the SAN of every legal move (ignoring +/#) */
static move_t parse_move(const char *s) {
  movelist_t ml;
  char san[12];
  move_t m = move_from_uci(&pos, s);
  if (m != MOVE_NONE) return m;
  gen_legal(&pos, &ml);
  for (int i = 0; i < ml.count; i++) {
    size_t n;
    move_to_san(&pos, ml.moves[i], san);
    n = strcspn(san, "+#");
    san[n] = 0;
    if (!strncmp(s, san, n) && (s[n] == 0 || s[n] == '+' || s[n] == '#')) return ml.moves[i];
    /* allow 0-0 for O-O */
    if (san[0] == 'O') {
      char alt[8];
      strcpy(alt, san);
      for (char *c = alt; *c; c++) if (*c == 'O') *c = '0';
      if (!strcmp(s, alt)) return ml.moves[i];
    }
  }
  return MOVE_NONE;
}

static void prompt(void) {
  printf("> ");
  fflush(stdout);
}

static void run_command(char *line) {
  if (!strcmp(line, "help") || !strcmp(line, "?")) print_help();
  else if (!strcmp(line, "new")) new_game(NULL);
  else if (!strncmp(line, "new ", 4) || !strncmp(line, "side ", 5)) {
    const char *a = strchr(line, ' ') + 1;
    int k = -1;
    if (!strcmp(a, "white") || !strcmp(a, "w")) k = 0;
    else if (!strcmp(a, "black") || !strcmp(a, "b")) k = 1;
    else if (!strcmp(a, "random") || !strcmp(a, "r")) k = 2;
    else if (!strcmp(a, "both") || !strcmp(a, "2")) k = 3;
    if (k < 0) printf("use: new white|black|random|both\n");
    else { play_as = k; new_game(NULL); if (auto_board) print_board(); }
  } else if (!strncmp(line, "fen ", 4)) new_game(line + 4);
  else if (!strcmp(line, "undo")) undo();
  else if (!strcmp(line, "flip")) flip();
  else if (!strcmp(line, "go")) engine_side = pos.side;
  else if (!strcmp(line, "board")) print_board();
  else if (!strcmp(line, "moves")) print_moves();
  else if (!strcmp(line, "shot")) screenshot_send();
  else if (!strcmp(line, "demo")) {
    demo = 1;
    demo_over_t = 0;
    new_game(NULL);
    printf("demo: the engine plays both sides at level %s; 'stop' or the button ends it\n", levels[level].name);
  } else if (!strcmp(line, "stop")) {
    if (demo) {
      demo = 0;
      new_game(NULL);
    }
  } else if (!strcmp(line, "defaults")) {
    play_as = 0;
    level = 5;
    auto_board = 1;
    save_settings();
    draw_button(3, 0);
    printf("settings reset: you play White, level %s (applies to the next game)\n", levels[level].name);
  } else if (!strcmp(line, "auto on")) { auto_board = 1; save_settings(); }
  else if (!strcmp(line, "auto off")) { auto_board = 0; save_settings(); }
  else if (!strcmp(line, "info on")) verbose = 1;
  else if (!strcmp(line, "info off")) verbose = 0;
  else if (!strcmp(line, "level")) printf("level %s\n", levels[level].name);
  else if (!strncmp(line, "level ", 6)) {
    int l = atoi(line + 6);
    if (l >= 1 && l <= 8) level = l;
    printf("level %s\n", levels[level].name);
    save_settings();
    draw_button(3, 0);
  } else if (!strcmp(line, "d")) {
    char fen[100];
    pos_get_fen(&pos, fen);
    printf("%s\n", fen);
  } else if (!strcmp(line, "bench")) {
    search_limits_t lim = {0};
    search_result_t r;
    lim.time_ms = 5000;
    lim.now_ms = now_ms;
    lim.on_iter = on_iter;
    search_reset();
    r = search(&pos, &lim);
    printf("bench: depth %d nodes %lu time %lu ms -> %lu nps\n", r.depth, (unsigned long)r.nodes,
           (unsigned long)r.ms, (unsigned long)(r.ms ? r.nodes * 1000 / r.ms : 0));
  } else if (!strncmp(line, "perft ", 6)) {
    int d = atoi(line + 6);
    uint32_t t0 = HAL_GetTick();
    uint64_t n = perft(&pos, d);
    printf("perft %d: %lu (%lu ms)\n", d, (unsigned long)n, (unsigned long)(HAL_GetTick() - t0));
  }
#if USE_TOUCH
  else if (!strcmp(line, "cal")) { touch_calibrate(); draw_board(1); draw_panel(); update_status(); }
#endif
  else if (!strcmp(line, "adctest")) touch_adc_test();
  else if (!strcmp(line, "tprobe")) { touch_probe(); draw_board(1); draw_panel(); update_status(); }
  else {
    move_t m = parse_move(line);
    if (game_state(&pos) != GAME_ON) printf("game is over - type 'new'\n");
    else if (pos.side == engine_side) printf("it is the engine's turn\n");
    else if (m == MOVE_NONE) printf("unknown command or illegal move '%s' (type 'help')\n", line);
    else {
      do_move(m);
      if (auto_board && pos.side != engine_side) print_board();
    }
  }
  enter_piece_mode();
}

static void handle_console(void) {
  static char line[100];
  static int len, last;
  int c;
  while ((c = console_getc()) >= 0) {
    int prev = last;
    last = c;
    if (c == '\n' && prev == '\r') continue;   /* CR LF = one Enter */
    if (c == '\r' || c == '\n') {
      printf("\n");
      line[len] = 0;
      len = 0;
      /* trim trailing spaces */
      for (int i = (int)strlen(line) - 1; i >= 0 && line[i] == ' '; i--) line[i] = 0;
      if (line[0]) run_command(line);
      prompt();
    } else if (c == 8 || c == 127) {
      if (len > 0) {
        len--;
        printf("\b \b");
        fflush(stdout);
      }
    } else if (c >= 32 && c < 127 && len < (int)sizeof line - 1) {
      line[len++] = (char)c;
      putchar(c);   /* echo for terminal programs like minicom */
      fflush(stdout);
    }
  }
}

/* --------------------------------------------------------------- main ---- */
void ui_run(void) {
  engine_init();
  tt_init(tt_mem, sizeof tt_mem);
#if USE_TOUCH
  touch_init();
  if (button_pressed()) {
    while (button_pressed()) {}
    touch_calibrate();
  }
#endif

  {
    settings_t st;
    if (settings_load(&st) == 0 && st.play_as < 4 && st.level >= 1 && st.level <= 8) {
      play_as = st.play_as;
      level = st.level;
      auto_board = st.flags & 1;
      printf("settings loaded: side %s, level %d\n", play_names[play_as], level);
    } else {
      printf("no stored settings, using defaults\n");
    }
  }
  new_game(NULL);
  enter_piece_mode();
  printf("\nN6 Chess - type 'help' for commands.\n");
  print_board();
  prompt();

  for (;;) {
    handle_console();
    if (demo) {
      if (demo_stop_req) {
        demo = 0;
        demo_stop_req = 0;
        printf("\ndemo stopped\n");
        new_game(NULL);
        enter_piece_mode();
        prompt();
        continue;
      }
      if (game_state(&pos) != GAME_ON) {
        /* show the final position for a while, then start the next game */
        if (!demo_over_t) {
          demo_over_t = HAL_GetTick();
          printf("\ndemo: game over\n");
          prompt();
        } else if (HAL_GetTick() - demo_over_t > 8000) {
          demo_over_t = 0;
          new_game(NULL);
        }
        if (button_pressed()) {
          while (button_pressed()) {}
          demo_stop_req = 1;
        }
        HAL_Delay(10);
        continue;
      }
      engine_side = pos.side;
      draw_hint("Demo - button: stop");
      if (pos.ply < 2) {
        move_t m = demo_book_move();
        if (m != MOVE_NONE) {
          HAL_Delay(600);
          do_move(m);
          continue;
        }
      }
    }
    if (pos.side == engine_side && game_state(&pos) == GAME_ON) {
      char san[12];
      move_t last;
      engine_move();
      last = pos.ply ? pos.hist[pos.ply - 1].move : MOVE_NONE;
      if (last) {
        unmake_move(&pos);
        move_to_san(&pos, last, san);
        make_move(&pos, last);
        printf("\nengine plays %s   (%s)\n", san, info_line);
        if (auto_board) print_board();
        prompt();
      }
      enter_piece_mode();
      continue;
    }
#if USE_TOUCH
    handle_touch();
#endif
    handle_button();
    HAL_Delay(10);
  }
}
