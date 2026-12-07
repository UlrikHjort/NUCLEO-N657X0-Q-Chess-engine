# NUCLEO-N657X0-Q Chess engine

A standalone chess game for the **NUCLEO-N657X0-Q** (STM32N657, Cortex-M55)
with the **MAR3501 3.5" 480x320 Arduino shield** (ILI9486, 8-bit 8080 bus). The chess engine is written from scratch in portable C and
runs on the board; the same engine also builds on a PC for testing.

![N6 Chess running on the NUCLEO-N657X0-Q with the MAR3501 display](screenshots/gameonboard.jpg)

*The board playing a game against itself (demo mode). Below: a screenshot
of the display, taken over the serial port with `tools/screenshot.py`.*

![N6 Chess screenshot](screenshots/middlegame.png)

Built with a plain Makefile and `arm-none-eabi-gcc`, with no STM32CubeIDE project.

## Hardware

Plug the display shield into the Arduino header of the Nucleo. The pin
mapping (from the original display driver) is:

| LCD  | MCU  | | LCD  | MCU  |
|------|------|-|------|------|
| D0   | PD12 | | D4   | PE0  |
| D1   | PD7  | | D5   | PE10 |
| D2   | PD0  | | D6   | PD5  |
| D3   | PE9  | | D7   | PE11 |
| RD   | PF5  | | RS   | PF6  |
| WR   | PC10 | | CS   | PA2  |
| RST  | PC12 | |      |      |

Input is the blue user
button and the serial console. `app/touch.c` holds a working driver for the
usual 4-wire shield wiring (XP = D0/PD12, YM = D1/PD7, XM = RS/PF6 = ADC1 ch15,
YP = CS/PA2 = ADC1 ch14). Set `USE_TOUCH` to 1 in `app/ui.c` for a shield that has one.

## Boot switches (BOOT0 / BOOT1)

The STM32N657 has **no internal flash**. After reset the boot ROM either
loads a program from the external NOR flash, or does nothing and waits for a
debugger. The two switches on the Nucleo select which:

| Mode | BOOT0 | BOOT1 | What happens at reset |
|------|-------|-------|-----------------------|
| **Boot from flash** (normal use) | 1-2 | 1-2 | Boot ROM loads our FSBL from external flash, the FSBL loads the chess app. The game starts by itself. |
| **Development** | any | 2-3 | Boot ROM waits for the debugger. Nothing runs and the display stays white until `make run`. |

When to use which:

* **Playing / normal use:** boot from flash. Power on or press reset and the
  game starts.
* **Flashing a new build:** `make flash` / `make flash-app` work in **both**
  modes. Our FSBL re-opens the debug port after the boot ROM closes it, so the
  programmer can attach while the game runs.
  * Exception: if the flash holds no valid FSBL, or one that does not re-open
    debug (for example an old program or an ST example), the programmer
    cannot connect in boot-from-flash mode. Switch to development mode,
    press reset, `make flash`, then switch back.
* **Debugging / quick test without touching the flash FSBL:** development
  mode plus `make run`. This loads the FSBL into RAM through the debugger and
  starts it; it then loads the app from flash as usual.

Always press **reset** after moving a switch; the boot ROM only reads the
switches at reset.

## Build and flash

Get the sources including the ST/ARM submodules:

```
git clone --recursive <repository url>
# or, in an existing clone:
git submodule update --init
```

Requirements (paths can be overridden on the make command line):

* Arm GNU toolchain: `TOOLCHAIN=~/toolchains/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin`
* STM32CubeProgrammer CLI + signing tool: `CUBEPROG=` (taken from the STM32CubeIDE 2.0.0 install)

```
make              # build FSBL + app, both signed (build/*-trusted.bin)
make flash        # program FSBL (0x70000000) and app (0x70100000) into the NOR flash
make flash-app    # program only the app (normal case while developing)
make run          # development mode: start via debugger
make host         # PC build of the engine (host/chess_host)
make -C host test # perft test suite on the PC
```

## Playing

### With the blue USER button

| Press | Choosing a piece | Choosing a target | Menu |
|-------|------------------|-------------------|------|
| short (< 0.5 s) | next movable piece | next target square | next item |
| long (> 0.5 s, green LED on) | select the piece | make the move (the piece's own square = back) | choose |
| hold (> 1.5 s, red LED on) | open the menu | open the menu | |

* The blue frame is the cursor. When a piece is selected its square turns
  green and its targets are marked (dot = quiet move, frame = capture).
* Promotion: short press steps through Queen / Rook / Bishop / Knight,
  long press chooses.
* Menu: **New** game opens the new-game setup (see below), **Undo** (takes back your move and the engine's
  reply), **Flip** (swap sides; the engine plays the other colour),
  **Level** (1-8: depth 1, depth 2, depth 4, 0.2 s, 0.5 s, 1 s, 3 s, 10 s
  per move), **Back**.
* While the engine thinks (blue LED on), a press means "move now".

**New-game setup:** the four buttons become *Side*, *Level*, *Start* and
*Back*. Short press = next button, long press = change the value (Side cycles
White, Black, Random, 2 players; Level cycles 1-8) or Start / Back. You play
from the bottom of the screen. In "2 players" mode the engine only checks
the rules.

### With the serial console (minicom)

The ST-LINK virtual COM port is a full console:

```
minicom -D /dev/ttyACM0 -b 115200
```

(In minicom turn off hardware flow control: Ctrl-A O, "Serial port setup", F.)
You get a text board and a `>` prompt. Moves are accepted in SAN
(`e4`, `Nf3`, `O-O`, `exd5`, `e8=Q`) or UCI form (`e2e4`, `e7e8q`).

| Command | |
|---------|-|
| `help` | list commands |
| `board`, `moves` | show the board / list legal moves |
| `new [white\|black\|random\|both]` | new game, optionally choosing your side (`both` = 2 players); `side ...` does the same |
| `undo`, `flip` | take back, swap sides mid-game |
| `go` | engine plays the side to move |
| `level [1-8]` | show / set strength |
| `fen <FEN>`, `d` | set up / print a position |
| `auto on` / `auto off` | print the board after each move (default on) |
| `info on` / `info off` | print the engine's search progress |
| `bench`, `perft <n>` | 5 s search benchmark, move generator test |
| `defaults` | reset the saved settings |
| `demo`, `stop` | the engine plays itself, game after game (the button also stops it) |
| `shot` | screenshot over the serial port, use `tools/screenshot.py` |

`tools/term.py` sends commands from a script, e.g. `tools/term.py -t 10 bench`.

### Screenshots

The display cannot be read back, so the LCD driver keeps a copy of every
pixel it draws (300 KB in the `RAM_HI` bank). `tools/screenshot.py` asks
the board for it and writes a PNG:

```
tools/screenshot.py screenshots/mygame.png
```

The board switches the serial port to 921600 baud for the transfer (about
50-60 KB run-length encoded, under a second) and back to 115200. Close
minicom first, because only one program can use the port. The images in
`screenshots/` were taken this way while the board played itself (`demo`).

## How it boots

```
 boot ROM --> FSBL (boot/, runs in AXISRAM2 @ 0x34180400)
                |  clocks: 600 MHz CPU, external flash in memory-mapped mode
                |  re-opens the debug port
                |  copies the signed app image from flash 0x70100000
                v
              app (app/ + engine/, runs from RAM @ 0x34000400)
                  powers on AXISRAM3..6, uses them for the hash table
```

* The app then raises the CPU to **800 MHz**: it switches the Nucleo's SMPS to
  overdrive (PB12 high), sets regulator scale VOS0, and reprograms PLL1 to
  2400 MHz (CPU = /3). Bus clocks stay as the FSBL set them. Build with
  `make CPU_MHZ=600` to stay at 600 MHz.
* Code and data: up to 1.5 MB at 0x34000400 (below the FSBL), including a
  512 KB stack. The search needs about 2.5 KB per ply and can go 128 plies
  deep. The Cortex-M55 stack limit register (MSPLIM) turns an overflow into
  a fault instead of silent memory corruption.
* `RAM_HI` section: 512 KB at 0x34180000 (where the FSBL was), holds the
  screen copy used for screenshots.
* `RAM_EXT` section: 1.75 MB at 0x34200000 (AXISRAM3..6), used for the
  engine's transposition table.
* ITCM (64 KB at 0x10000000): the engine's code. DTCM (128 KB at
  0x30000000): the engine's hot tables. See "Speeding up the engine with the
  TCMs" below.

The FSBL (`boot/main.c`) uses the load-and-run helper of ST's ExtMem
manager. It **never programs OTP fuses**: it only reads the VDDIO3
high-speed fuse to choose the flash clock (200 MHz if set, else 50 MHz).

## Saved settings

Side, level and the console's `auto` setting are kept in the external NOR
flash and restored at power-on. They are saved when a new game starts or
when the level or `auto` setting changes.

* Location: the last 4 KB sector of the 64 MB flash, `0x73FFF000`
  (flash offset `0x03FFF000`), far from the FSBL (`0x70000000`) and the app
  (`0x70100000`). `make flash` does not touch it.
* Format: a log of 16-byte records (magic, sequence number, data, checksum).
  A save appends a record; the sector is erased only when all 256 slots are
  used. The newest valid record wins.
* Reset to defaults with the console command `defaults` (White, level 5).

## Source layout

```
Makefile
boot/         FSBL: clocks, XSPI2 + external NOR, load & jump to app
app/          board.c (UART, LEDs, button, SRAM), lcd.c (display driver),
              touch.c (unused, see above), gfx.c (tiles + text), ui.c (game UI,
              button + console input), settings.c (flash storage),
              screenshot.c (screen dump over UART),
              assets.c (generated)
engine/       chess engine: bitboards, move generation, evaluation, search
host/         PC harness: perft tests, benchmark, UCI, match vs. a UCI engine
tools/        gen_assets.py (piece/font bitmaps), run.sh/run.gdb, term.py,
              screenshot.py, kr_braces.py (brace style)
screenshots/  screenshots taken from the board
common/       shared by FSBL and app: exception handlers, C library glue,
              HAL and ExtMem configuration
third_party/  git submodules: ST HAL, CMSIS device, ARM CMSIS 6, ST ExtMem
```

## License

N6 Chess is released under the MIT license, see `LICENSE`.

The ST and ARM code it builds on is not part of this repository. It comes
in as git submodules from the official repositories, each with its own
license (BSD-3-Clause, Apache-2.0, and ST's SLA0044 for the ExtMem
manager). The few other exceptions (the HAL configuration header, derived
from ST's BSD-3-Clause template, and the font the piece bitmaps are rendered
from) are listed in `THIRD_PARTY_NOTICES.md`.

## Engine

* Bitboards with "classical" ray attacks (small tables, no 64-bit multiplies).
* Pseudo-legal move generation plus a legality check; perft-verified on 6 standard positions.
* Iterative deepening, aspiration windows, PVS alpha-beta, transposition table,
  null move, reverse futility, late move reductions and pruning, killers,
  history, quiescence search with SEE.
* Tapered evaluation: material, piece-square tables, pawn structure, passed
  pawns, mobility, rook files, king safety, mop-up for basic endgames.

Testing on the PC:

```
cd host && make
./chess_host perft
./chess_host bench 12
./chess_host match /path/to/stockfish 30 100 2200   # 30 games, 100 ms/move, Stockfish limited to Elo 2200
```

At 100 ms per move on the PC it scores about 95% against Stockfish limited to
Elo 2200 and about 12% against Elo 2800.

On the board it searches about 95k nodes/s at 800 MHz, see the next section.

## Speeding up the engine with the TCMs

The Cortex-M55 in the STM32N657 has two tightly coupled memories (TCMs)
next to the core: 64 KB of instruction TCM (ITCM) and 128 KB of data TCM
(DTCM). They run at CPU speed with no wait states and never miss, unlike
the AXI SRAM, which is only fast while the data is in the caches. (The N6
can be configured for larger TCMs; this project uses the sizes the chip
has after reset.)

The engine does not fit completely: its 1.75 MB hash table and its stack
(up to about 313 KB) are far too big. But its code (17 KB) and its hot
tables (72 KB) do, and those are what every searched position touches.

### How to measure

Speed was measured on the board with the console command `bench`: a 5 s
search of the Kiwipete position
(`r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1`).
The search is deterministic, so every build searched exactly the same
241568 nodes to depth 13. Only the time changes, which makes the numbers
directly comparable, and it also proves that the changes did not alter the
search. Each build was run twice and gave identical times.

### Step 1: engine code into ITCM

The linker script (`app/app.ld`) gets two more memory regions and an
`.itcm` output section that collects the code of the engine objects. Its
run address (VMA) is in ITCM, its load address (LMA) is in the normal RAM
image, so the code travels inside the signed application image:

```
MEMORY
{
  ...
  ITCM    (rx)  : ORIGIN = 0x10000000, LENGTH = 64K
  DTCM    (rw)  : ORIGIN = 0x30000000, LENGTH = 128K
}

  /* engine code, run from ITCM (loaded from the image, see tcm_init) */
  .itcm : {
    . = ALIGN(8);
    _sitcm = .;
    *engine/*.o(.text .text.*)
    . = ALIGN(8);
    _eitcm = .;
  } >ITCM AT>RAM
  _sitcm_load = LOADADDR(.itcm);
```

The section must come before the general `.text` section, otherwise
`*(.text*)` grabs the engine code first. Calls between RAM (0x34000000)
and ITCM (0x10000000) are too far for a normal branch; the linker inserts
long-branch veneers automatically.

`tcm_init()` in `app/main.c` copies the code into ITCM. It is the first
thing `main()` does, before any engine function can run.

The engine counted bits with `__builtin_popcountll`, which on Cortex-M
becomes a call to a libgcc helper. That helper would have stayed outside
ITCM, so on ARM `bb_popcnt()` in `engine/chess.h` is now an inline
SWAR bit count (the PC build keeps the native instruction).

Result: 3182 ms -> 3037 ms, about 5% faster. Small, because the
instruction cache already held most of the engine's hot code.

### Step 2: hot tables into DTCM

The engine marks its hot tables with `ENGINE_FAST_DATA`. In the portable
engine the macro is empty (`engine/chess.h`):

```
#ifndef ENGINE_FAST_DATA
#define ENGINE_FAST_DATA
#endif
```

The board build defines it in the Makefile so the variables land in a
section of their own:

```
-DENGINE_FAST_DATA=__attribute__((section(".dtcm_bss")))
```

and the linker script puts that section into DTCM:

```
  .dtcm_bss (NOLOAD) : {
    . = ALIGN(8);
    _sdtcm_bss = .;
    *(.dtcm_bss .dtcm_bss.*)
    . = ALIGN(8);
    _edtcm_bss = .;
  } >DTCM
```

Marked are the history table (32 KB), the game position with its undo
stack (25 KB, `pos` in `app/ui.c`, touched by every make/unmake), the
Zobrist hash keys, the attack and ray tables, the evaluation masks, the
LMR table, the killer moves and a few small per-ply arrays: 72 KB in total.
All of them are zero-initialised or filled at start-up, so `tcm_init()`
only has to clear the section.

Left out on purpose: the principal-variation table (64 KB, only touched
when the best line changes) and the hash table and stack (too big).

Result: 3037 ms -> 2541 ms, another 16%.

### The pitfall: ECC

The first ITCM build crashed at once with a HardFault. The fault status
register said `CFSR = 0x00000100`: IBUSERR, a bus error on instruction
fetch. The TCM control registers showed both TCMs enabled with the right
sizes (`ITCMCR = 0x39`, `DTCMCR = 0x41`), and the TCM gate units marked
every block as secure, matching the secure application. The hint was that
the debugger could read the first word of ITCM but not the second.

The TCMs are protected by ECC, ITCM per 64-bit word. The copy loop wrote
32 bits at a time, and with the read-modify-write mode switched off (bit 1
of ITCMCR/DTCMCR, `RMW`, is 0 after reset) every 32-bit write left half a
word with an invalid check code. The first fetch from it faulted.

The fix in `tcm_init()`:

```
#define TCMCR_RMW (1u << 1)   /* ITCMCR/DTCMCR.RMW (Cortex-M55 TRM) */

static void tcm_init(void) {
  extern uint32_t _sitcm, _eitcm, _sitcm_load, _sdtcm_bss, _edtcm_bss;
  volatile uint64_t *dst = (volatile uint64_t *)&_sitcm;
  const uint32_t *src = &_sitcm_load;

  MEMSYSCTL->ITCMCR |= TCMCR_RMW;
  MEMSYSCTL->DTCMCR |= TCMCR_RMW;
  __DSB();
  while ((uintptr_t)dst < (uintptr_t)&_eitcm) {
    *dst++ = (uint64_t)src[0] | ((uint64_t)src[1] << 32);
    src += 2;
  }
  /* zero the DTCM tables (this also gives every word a valid ECC) */
  for (volatile uint64_t *p = (volatile uint64_t *)&_sdtcm_bss; (uintptr_t)p < (uintptr_t)&_edtcm_bss; p++) *p = 0;
  __DSB();
  __ISB();
}
```

ITCM is filled with aligned 64-bit stores, and read-modify-write is
switched on for both TCMs so that narrower writes (the engine writes
single bytes into DTCM, for example the board array) keep the ECC valid.
The barriers make sure the code is in ITCM before the first fetch.

### Result

| Build | Time to depth 13 | Nodes/s | Gain |
|-------|------------------|---------|------|
| 600 MHz | (depth 12 only) | 57k | |
| 800 MHz | 3182 ms | 76k | +33% (clock) |
| + engine code in ITCM | 3037 ms | 80k | +5% |
| + hot tables in DTCM | 2541 ms | 95k | +20% |

From 800 MHz without TCMs to the final build: 3182 ms -> 2541 ms, the
same search 20% faster in time, 25% more nodes per second. Together with
the clock increase the engine is about 1.65 times as fast as the first
600 MHz version.

Checked afterwards on the board: `perft 5` still gives 4865609 (4.5 s,
it was 6.5 s at 600 MHz), and the engine played complete games against
itself in demo mode.
