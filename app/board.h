/***************************************************************************
 --                         N6 Chess - Board support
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
/* Board support for NUCLEO-N657X0-Q: LEDs, user button, UART console, timing, SRAM */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include "main.h"

/* Put large zero-initialised-by-us buffers in the extra SRAM banks */
#define RAM_HI  __attribute__((section(".ram_hi"), aligned(32)))  /* 512 KB */
#define RAM_EXT __attribute__((section(".ram_ext"), aligned(32))) /* 1792 KB */

void board_init(void);

void led_set(int led, int on);   /* 0 = green, 1 = blue, 2 = red */
void led_toggle(int led);
int  button_pressed(void);       /* USER1 (blue) button */

/* Non-blocking console input: returns -1 if no character is pending */
int  console_getc(void);
void console_write(const void *buf, uint32_t len);   /* raw bytes, blocking */
void console_set_baud(uint32_t baud);

uint32_t millis(void);
static inline uint32_t cycles(void) { return DWT->CYCCNT; }

#endif
