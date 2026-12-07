/***************************************************************************
 --                          N6 Chess - Screenshots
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
#include <stdio.h>
#include "main.h"
#include "board.h"
#include "lcd.h"
#include "screenshot.h"

#define SHOT_BAUD    921600u
#define CONSOLE_BAUD 115200u

/* walk the shadow frame buffer as runs; if out != NULL also emit them */
static uint32_t rle(void (*emit)(uint16_t count, uint16_t color)) {
  const uint16_t *px = lcd_shadow();
  const uint32_t n = LCD_WIDTH * LCD_HEIGHT;
  uint32_t bytes = 0, i = 0;
  while (i < n) {
    uint16_t c = px[i];
    uint32_t run = 1;
    while (i + run < n && px[i + run] == c && run < 65535) run++;
    if (emit) emit((uint16_t)run, c);
    bytes += 4;
    i += run;
  }
  return bytes;
}

static uint8_t out_buf[1024];
static uint32_t out_len;

static void flush(void) {
  console_write(out_buf, out_len);
  out_len = 0;
}

static void emit(uint16_t count, uint16_t color) {
  if (out_len + 4 > sizeof out_buf) flush();
  out_buf[out_len++] = (uint8_t)count;
  out_buf[out_len++] = (uint8_t)(count >> 8);
  out_buf[out_len++] = (uint8_t)color;
  out_buf[out_len++] = (uint8_t)(color >> 8);
}

void screenshot_send(void) {
  char line[48];
  uint32_t size = rle(NULL);
  int n;

  printf("SHOT %lu\n", (unsigned long)SHOT_BAUD);
  HAL_Delay(100);
  console_set_baud(SHOT_BAUD);
  HAL_Delay(100);
  n = snprintf(line, sizeof line, "SHOTDATA %d %d %lu\n", LCD_WIDTH, LCD_HEIGHT, (unsigned long)size);
  console_write(line, (uint32_t)n);
  rle(emit);
  flush();
  console_set_baud(CONSOLE_BAUD);
  HAL_Delay(100);
  printf("SHOT DONE (%lu bytes)\n", (unsigned long)size);
}
