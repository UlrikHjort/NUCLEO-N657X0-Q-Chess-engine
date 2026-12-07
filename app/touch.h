/***************************************************************************
 --                       N6 Chess - Touch panel driver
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
/* 4-wire resistive touch panel of the MAR3501 shield.
 * The panel shares pins with the LCD bus:
 *   XP = LCD_D0 (PD12)   XM = LCD_RS (PF6, ADC ch15)
 *   YP = LCD_CS (PA2, ADC ch14)   YM = LCD_D1 (PD7)
 * so it can only be read between LCD transfers. */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>

typedef struct {
  /* screen = (raw - off) * scale / 65536, after optional axis swap */
  int swap;
  int x_off, x_scale;
  int y_off, y_scale;
} touch_cal_t;

void touch_init(void);
/* raw reading: returns 1 if pressed and fills raw values */
int  touch_read_raw(int *rx, int *ry, int *rz);
/* calibrated reading in screen coordinates, returns 1 if pressed */
int  touch_read(int *x, int *y);
void touch_set_cal(const touch_cal_t *c);
const touch_cal_t *touch_get_cal(void);
int  touch_calibrate(void);
void touch_adc_test(void);
void touch_probe(void);   /* interactive, draws on the LCD */

#endif
