#!/usr/bin/env python3
# ***************************************************************************
#                      N6 Chess - Serial console tool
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
"""Send console commands to the board and print the replies.
   tools/term.py [-t SECONDS] "cmd1" "cmd2" ...   (default port /dev/ttyACM0)"""
import os, sys, termios, time, select
port, wait, cmds = "/dev/ttyACM0", 3.0, []
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == "-t": wait = float(args.pop(0))
    elif a == "-p": port = args.pop(0)
    else: cmds.append(a)
fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
att = termios.tcgetattr(fd)
att[0] = att[1] = att[3] = 0
att[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
att[4] = att[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, att)
def drain(t):
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            sys.stdout.write(os.read(fd, 4096).decode(errors="replace")); sys.stdout.flush()
for c in cmds:
    os.write(fd, (c + "\r\n").encode())
    drain(wait)
if not cmds: drain(wait)
