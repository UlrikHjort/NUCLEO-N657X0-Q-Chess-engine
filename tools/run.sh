#!/bin/sh
# ***************************************************************************
#                       N6 Chess - Debug start script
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
# Start ST-LINK gdbserver, load + start the FSBL in RAM (dev boot mode), detach.
set -e
CUBE=/opt/st/stm32cubeide_2.0.0/plugins
GDBSRV=$(ls -d $CUBE/com.st.stm32cube.ide.mcu.externaltools.stlink-gdb-server.*/tools/bin | head -1)/ST-LINK_gdbserver
CP=$(ls -d $CUBE/com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.*/tools/bin | head -1)
GDB=${GDB:-arm-none-eabi-gdb}
$GDBSRV -p 61234 -l 1 -d -s -cp "$CP" -m 1 > build/gdbserver.log 2>&1 &
SRV=$!
sleep 2
$GDB -batch -x tools/run.gdb build/fsbl.elf
kill $SRV 2>/dev/null || true
