/***************************************************************************
 --                        N6 Chess - PC test harness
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
/* PC harness for the engine:
 *   chess_host perft          run the perft test suite
 *   chess_host bench [depth]  search a few positions, print nodes/s
 *   chess_host match ENGINE GAMES MOVETIME_MS [ELO]  play vs. a UCI engine
 *   chess_host                UCI mode (for GUIs / cutechess-cli)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "chess.h"

static uint32_t now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static struct { const char *fen; int depth; uint64_t nodes; } perft_suite[] = {
  { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609ULL },
  { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603ULL },
  { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083ULL },
  { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292ULL },
  { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487ULL },
  { "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594ULL },
};

static int run_perft(void) {
  position_t *p = malloc(sizeof *p);
  int fails = 0;
  for (unsigned i = 0; i < sizeof perft_suite / sizeof perft_suite[0]; i++) {
    uint32_t t0 = now_ms();
    uint64_t n;
    pos_set_fen(p, perft_suite[i].fen);
    n = perft(p, perft_suite[i].depth);
    printf("%-6s %12llu (expected %12llu) %5u ms  %s\n", n == perft_suite[i].nodes ? "OK" : "FAIL",
           (unsigned long long)n, (unsigned long long)perft_suite[i].nodes, now_ms() - t0, perft_suite[i].fen);
    if (n != perft_suite[i].nodes) fails++;
  }
  free(p);
  return fails;
}

static void print_iter(int depth, int score, uint64_t nodes, uint32_t ms, const move_t *pv, int pvlen) {
  char buf[8];
  if (score >= MATE_BOUND)       printf("info depth %d score mate %d", depth, (MATE - score + 1) / 2);
  else if (score <= -MATE_BOUND) printf("info depth %d score mate -%d", depth, (MATE + score) / 2);
  else                           printf("info depth %d score cp %d", depth, score);
  printf(" nodes %llu time %u nps %llu pv", (unsigned long long)nodes, ms,
         (unsigned long long)(ms ? nodes * 1000 / ms : 0));
  for (int i = 0; i < pvlen; i++) {
    move_to_uci(pv[i], buf);
    printf(" %s", buf);
  }
  printf("\n");
  fflush(stdout);
}

static int run_bench(int depth) {
  static const char *fens[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "r1bq1rk1/pp2bppp/2n1pn2/2pp4/3P4/2PBPN2/PP1N1PPP/R2QK2R w KQ - 0 8",
    "8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1",
    "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
    "r1b1kb1r/pp1n1ppp/2p1pn2/q7/2BP4/2N1PN2/PP3PPP/R2QK2R w KQkq - 0 8",
  };
  position_t *p = malloc(sizeof *p);
  uint64_t total = 0;
  uint32_t t0 = now_ms();
  search_limits_t lim = { 0 };
  lim.max_depth = depth;
  lim.now_ms = now_ms;

  for (unsigned i = 0; i < sizeof fens / sizeof fens[0]; i++) {
    search_result_t r;
    char buf[8];
    pos_set_fen(p, fens[i]);
    search_reset();
    r = search(p, &lim);
    move_to_uci(r.best, buf);
    printf("%-5s score %5d nodes %9llu  %s\n", buf, r.score, (unsigned long long)r.nodes, fens[i]);
    total += r.nodes;
  }
  {
    uint32_t ms = now_ms() - t0;
    printf("bench: %llu nodes %u ms %llu nps\n", (unsigned long long)total, ms,
           (unsigned long long)(ms ? total * 1000 / ms : 0));
  }
  free(p);
  return 0;
}

static void uci_loop(void) {
  static position_t pos;
  char line[8192];
  pos_start(&pos);

  while (fgets(line, sizeof line, stdin)) {
    char *s = line;
    if (!strncmp(s, "uci", 3) && (s[3] == '\n' || s[3] == '\r' || s[3] == 0)) {
      printf("id name N6Chess\nid author Ulrik Hørlyk Hjort\n");
      printf("option name Hash type spin default 64 min 1 max 1024\nuciok\n");
    } else if (!strncmp(s, "isready", 7)) {
      printf("readyok\n");
    } else if (!strncmp(s, "ucinewgame", 10)) {
      search_reset();
    } else if (!strncmp(s, "setoption name Hash value ", 26)) {
      int mb = atoi(s + 26);
      static void *mem;
      free(mem);
      mem = malloc((size_t)mb << 20);
      tt_init(mem, (uint32_t)mb << 20);
    } else if (!strncmp(s, "position", 8)) {
      char *mv;
      s += 9;
      if (!strncmp(s, "startpos", 8)) {
        pos_start(&pos);
      } else if (!strncmp(s, "fen ", 4)) {
        pos_set_fen(&pos, s + 4);
      }
      mv = strstr(s, "moves ");
      if (mv) {
        mv += 6;
        while (*mv) {
          move_t m;
          while (*mv == ' ') mv++;
          if (!*mv || *mv == '\n') break;
          m = move_from_uci(&pos, mv);
          if (m == MOVE_NONE) break;
          make_move(&pos, m);
          while (*mv && *mv != ' ') mv++;
        }
      }
    } else if (!strncmp(s, "go", 2)) {
      search_limits_t lim = { 0 };
      search_result_t r;
      char buf[8], *t;
      int wtime = 0, btime = 0, winc = 0, binc = 0, movetime = 0, movestogo = 0, depth = 0;
      if ((t = strstr(s, "wtime"))) wtime = atoi(t + 6);
      if ((t = strstr(s, "btime"))) btime = atoi(t + 6);
      if ((t = strstr(s, "winc"))) winc = atoi(t + 5);
      if ((t = strstr(s, "binc"))) binc = atoi(t + 5);
      if ((t = strstr(s, "movestogo"))) movestogo = atoi(t + 10);
      if ((t = strstr(s, "movetime"))) movetime = atoi(t + 9);
      if ((t = strstr(s, "depth"))) depth = atoi(t + 6);
      lim.now_ms = now_ms;
      lim.on_iter = print_iter;
      lim.max_depth = depth;
      if (movetime) {
        lim.time_ms = (uint32_t)movetime;
      } else if (wtime || btime) {
        int left = pos.side == WHITE ? wtime : btime;
        int inc = pos.side == WHITE ? winc : binc;
        int mtg = movestogo ? movestogo : 30;
        int tm = left / mtg + inc * 3 / 4;
        if (tm > left / 2) tm = left / 2;
        lim.time_ms = (uint32_t)(tm > 5 ? tm : 5);
      }
      r = search(&pos, &lim);
      move_to_uci(r.best, buf);
      printf("bestmove %s\n", buf);
    } else if (!strncmp(s, "quit", 4)) {
      break;
    }
    fflush(stdout);
  }
}

/* ------------------------------------------------ match vs. UCI engine ---- */
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>

static FILE *eng_in, *eng_out;
static pid_t eng_pid;

static void eng_start(const char *path) {
  int to[2], from[2];
  if (pipe(to) || pipe(from)) { perror("pipe"); exit(1); }
  eng_pid = fork();
  if (eng_pid == 0) {
    dup2(to[0], 0);
    dup2(from[1], 1);
    close(to[1]); close(from[0]);
    execl(path, path, (char *)NULL);
    perror("exec");
    _exit(1);
  }
  close(to[0]); close(from[1]);
  eng_in = fdopen(to[1], "w");
  eng_out = fdopen(from[0], "r");
  setvbuf(eng_in, NULL, _IOLBF, 0);
}

static void eng_send(const char *s) { fprintf(eng_in, "%s\n", s); fflush(eng_in); }

static void eng_wait(const char *prefix, char *line, int n) {
  while (fgets(line, n, eng_out))
    if (!strncmp(line, prefix, strlen(prefix))) return;
  fprintf(stderr, "engine died\n");
  exit(1);
}

/* returns 1 = we win, 0 = draw, -1 = loss */
static int play_game(int we_white, int movetime, const char *opening, char *pgn, int pgn_n) {
  static position_t pos;
  char cmd[16384], line[4096], buf[8], san[16];
  int plies = 0, result = 2;
  search_limits_t lim = { 0 };
  lim.now_ms = now_ms;
  lim.time_ms = (uint32_t)movetime;

  pos_start(&pos);
  search_reset();
  eng_send("ucinewgame");
  strcpy(cmd, "position startpos moves");
  pgn[0] = 0;

  /* opening moves (uci, space separated) */
  {
    char op[256], *tok;
    strncpy(op, opening, sizeof op - 1);
    op[sizeof op - 1] = 0;
    for (tok = strtok(op, " "); tok; tok = strtok(NULL, " ")) {
      move_t m = move_from_uci(&pos, tok);
      if (!m) break;
      move_to_san(&pos, m, san);
      if (pos.side == WHITE) snprintf(pgn + strlen(pgn), pgn_n - strlen(pgn), "%d. ", pos.fullmove);
      snprintf(pgn + strlen(pgn), pgn_n - strlen(pgn), "%s ", san);
      make_move(&pos, m);
      strcat(cmd, " ");
      strcat(cmd, tok);
      plies++;
    }
  }

  while (result == 2) {
    int st = game_state(&pos);
    move_t m;
    if (st == GAME_MATE) { result = (pos.side == WHITE) == we_white ? -1 : 1; break; }
    if (st != GAME_ON) { result = 0; break; }
    if (plies > 400) { result = 0; break; }

    if ((pos.side == WHITE) == we_white) {
      search_result_t r = search(&pos, &lim);
      m = r.best;
    } else {
      char *bm;
      eng_send(cmd);
      snprintf(line, sizeof line, "go movetime %d", movetime);
      eng_send(line);
      eng_wait("bestmove", line, sizeof line);
      bm = line + 9;
      m = move_from_uci(&pos, bm);
      if (!m) { fprintf(stderr, "bad move from engine: %s", line); result = 1; break; }
    }
    move_to_uci(m, buf);
    move_to_san(&pos, m, san);
    if (pos.side == WHITE) snprintf(pgn + strlen(pgn), pgn_n - strlen(pgn), "%d. ", pos.fullmove);
    snprintf(pgn + strlen(pgn), pgn_n - strlen(pgn), "%s ", san);
    make_move(&pos, m);
    strcat(cmd, " ");
    strcat(cmd, buf);
    plies++;
  }
  return result;
}

static int run_match(const char *engine, int games, int movetime, int elo) {
  static const char *openings[] = {
    "e2e4 e7e5", "e2e4 c7c5", "d2d4 d7d5", "d2d4 g8f6", "c2c4 e7e5", "e2e4 e7e6",
    "e2e4 c7c6", "g1f3 d7d5", "d2d4 g8f6 c2c4 e7e6", "e2e4 e7e5 g1f3 b8c6",
  };
  int w = 0, d = 0, l = 0;
  char line[4096], pgn[32768];

  eng_start(engine);
  eng_send("uci");
  eng_wait("uciok", line, sizeof line);
  eng_send("setoption name Threads value 1");
  eng_send("setoption name Hash value 16");
  if (elo > 0) {
    eng_send("setoption name UCI_LimitStrength value true");
    snprintf(line, sizeof line, "setoption name UCI_Elo value %d", elo);
    eng_send(line);
  }
  eng_send("isready");
  eng_wait("readyok", line, sizeof line);

  for (int g = 0; g < games; g++) {
    int we_white = (g & 1) == 0;
    int r = play_game(we_white, movetime, openings[(g / 2) % 10], pgn, sizeof pgn);
    if (r > 0) w++; else if (r == 0) d++; else l++;
    printf("game %3d (%s) %s  +%d =%d -%d\n", g + 1, we_white ? "white" : "black",
           r > 0 ? "win " : r == 0 ? "draw" : "loss", w, d, l);
    if (getenv("PGN")) printf("%s\n\n", pgn);
  }
  {
    double score = (w + 0.5 * d) / games;
    double diff = score <= 0 ? -800 : score >= 1 ? 800 : -400.0 * log10(1.0 / score - 1.0);
    printf("score %.1f%% -> about %+.0f Elo vs. opponent\n", 100.0 * score, diff);
  }
  eng_send("quit");
  waitpid(eng_pid, NULL, 0);
  return 0;
}

int main(int argc, char **argv) {
  static uint8_t tt_mem[64 << 20];
  engine_init();
  tt_init(tt_mem, sizeof tt_mem);
  setvbuf(stdout, NULL, _IOLBF, 0);

  if (argc > 1 && !strcmp(argv[1], "perft")) return run_perft();
  if (argc > 1 && !strcmp(argv[1], "match"))
    return run_match(argc > 2 ? argv[2] : "stockfish", argc > 3 ? atoi(argv[3]) : 10,
                     argc > 4 ? atoi(argv[4]) : 200, argc > 5 ? atoi(argv[5]) : 0);
  if (argc > 1 && !strcmp(argv[1], "bench")) return run_bench(argc > 2 ? atoi(argv[2]) : 10);
  uci_loop();
  return 0;
}
