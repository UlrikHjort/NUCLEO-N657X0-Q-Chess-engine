/***************************************************************************
 --                        N6 Chess - Settings storage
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
/* Persistent settings stored in the external NOR flash */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>

typedef struct {
  uint8_t play_as;   /* 0 White, 1 Black, 2 Random, 3 two players */
  uint8_t level;     /* 1..8 */
  uint8_t flags;     /* bit0: print board after each move (console) */
  uint8_t reserved;
} settings_t;

/* Initialise the flash access and load the settings.
 * Returns 0 and fills *s if valid settings were found, -1 otherwise. */
int settings_load(settings_t *s);

/* Store the settings (only writes if they changed). Returns 0 on success. */
int settings_save(const settings_t *s);

#endif
