#!/usr/bin/env python3
# ***************************************************************************
#                      N6 Chess - Brace style tool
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
"""Convert C sources to K&R brace style: the opening brace goes on the line
of the function header / if / for / while / switch / else / do / struct /
case label,
and "}" + "else" are joined to "} else". Nothing else is touched.

    tools/kr_braces.py file.c ...        (rewrites the files in place)
"""
import re
import sys

OPENER = re.compile(r"""(
      \)\s*$                                  # function header, if (...), for (...), while (...), switch (...)
    | (^|[\s}])else\s*$                       # else
    | (^|\s)do\s*$                            # do
    | ^\s*(typedef\s+)?(struct|union|enum)\b[^;=]*$   # struct / union / enum definitions
    | =\s*$                                   # initialiser: x =
    | ^\s*(case\b.*|default\s*):\s*$          # case X: {
)""", re.X)


def convert(text):
    lines = text.split("\n")
    out = []
    for line in lines:
        s = line.strip()
        if s == "{" and out:
            prev = out[-1]
            ps = prev.rstrip()
            if ps and not ps.lstrip().startswith(("#", "//", "/*", "*")) and OPENER.search(ps):
                out[-1] = ps + " {"
                continue
        if re.match(r"^\s*else\b", line) and out and out[-1].strip() == "}":
            out[-1] = out[-1].rstrip() + " " + s
            continue
        out.append(line)
    return "\n".join(out)


for path in sys.argv[1:]:
    src = open(path, encoding="utf-8").read()
    dst = convert(src)
    if dst != src:
        open(path, "w", encoding="utf-8").write(dst)
        print("converted", path)
