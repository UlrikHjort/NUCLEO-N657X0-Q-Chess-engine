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
/* Screenshot of the display sent over the serial console */
#ifndef SCREENSHOT_H
#define SCREENSHOT_H

/* Send the screen (run-length encoded) over the console.
 * Protocol (read by tools/screenshot.py):
 *   "SHOT 921600\n" at the console baud rate, then 100 ms pause,
 *   at 921600 baud: "SHOTDATA <w> <h> <nbytes>\n" + nbytes of RLE data,
 *   then back at the console baud rate: "SHOT DONE\n".
 * RLE records: uint16 count, uint16 RGB565 colour (little endian). */
void screenshot_send(void);

#endif
