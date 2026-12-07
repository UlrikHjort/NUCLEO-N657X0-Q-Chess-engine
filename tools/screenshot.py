#!/usr/bin/env python3
# ***************************************************************************
#                        N6 Chess - Screenshot tool
#
#           Copyright (C) 2026 By Ulrik Hørlyk Hjort
#
# Permission is hereby granted, free of charge, to any person obtaining
# a copy of this software and associated documentation files (the
# "Software"), to deal in the Software without restriction, including
# without limitation the rights to use, copy, modify, merge, publish,
# distribute, sublicense, and/or sell copies of the Software, and to
# permit persons to whom the Software is furnished to do so, subject to
# the following conditions:
#
# The above copyright notice and this permission notice shall be
# included in all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
# EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
# MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
# NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
# LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
# OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
# WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
# ***************************************************************************
"""Take a screenshot of the chess display over the serial console.

    tools/screenshot.py [-p /dev/ttyACM0] [out.png]

Sends 'shot' to the board, receives the run-length encoded frame buffer at
921600 baud (the board switches temporarily) and writes a PNG.
Close minicom first - only one program can use the port.
"""
import os, sys, termios, time, select, struct
from PIL import Image

port = "/dev/ttyACM0"
out = None
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == "-p":
        port = args.pop(0)
    else:
        out = a
if out is None:
    out = time.strftime("n6chess-%Y%m%d-%H%M%S.png")

fd = os.open(port, os.O_RDWR | os.O_NOCTTY)


def set_baud(b):
    att = termios.tcgetattr(fd)
    att[0] = att[1] = att[3] = 0
    att[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    att[4] = att[5] = b
    att[6][termios.VMIN] = 0
    att[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, att)


class Reader:
    """Buffered reader: nothing read from the port is ever thrown away."""
    def __init__(self):
        self.buf = b""

    def _fill(self, end):
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            self.buf += os.read(fd, 65536)
        if time.time() > end:
            raise SystemExit("timeout (got %d bytes)" % len(self.buf))

    def until(self, token, timeout):
        """Return the data before token and consume it including token."""
        end = time.time() + timeout
        while token not in self.buf:
            self._fill(end)
        head, self.buf = self.buf.split(token, 1)
        return head

    def exact(self, n, timeout):
        end = time.time() + timeout
        while len(self.buf) < n:
            self._fill(end)
        data, self.buf = self.buf[:n], self.buf[n:]
        return data


rd = Reader()
set_baud(termios.B115200)
termios.tcflush(fd, termios.TCIFLUSH)
os.write(fd, b"shot\r")
rd.until(b"SHOT 921600", 5)
set_baud(termios.B921600)
rd.buf = b""                       # rest of that line was sent at the old rate
rd.until(b"SHOTDATA ", 5)
w, h, size = (int(x) for x in rd.until(b"\n", 2).split())
data = rd.exact(size, 30)
set_baud(termios.B115200)

pixels = bytearray()
for i in range(0, size, 4):
    count, c = struct.unpack_from("<HH", data, i)
    r = (c >> 11) & 31
    g = (c >> 5) & 63
    b = c & 31
    pixels += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))) * count
if len(pixels) != w * h * 3:
    raise SystemExit("bad image size %d" % len(pixels))
Image.frombytes("RGB", (w, h), bytes(pixels)).save(out)
print("saved %s (%dx%d, %d bytes received)" % (out, w, h, size))
