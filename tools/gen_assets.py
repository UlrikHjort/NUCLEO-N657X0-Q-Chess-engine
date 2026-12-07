#!/usr/bin/env python3
# ***************************************************************************
#                        N6 Chess - Asset generator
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
"""Generate app/assets.c + app/assets.h: chess piece alpha masks and two
anti-aliased fonts, rendered from DejaVu Sans (Bitstream Vera licence,
which allows embedding).

    python3 tools/gen_assets.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
PIECE_SIZE = 38          # square is 40x40
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "app")

# order matches engine: PAWN KNIGHT BISHOP ROOK QUEEN KING
OUTLINE = ["♙", "♘", "♗", "♖", "♕", "♔"]  # white (outline) glyphs
SOLID = ["♟", "♞", "♝", "♜", "♛", "♚"]    # black (solid) glyphs


def render_glyph(ch, font, size):
    img = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(img)
    # centre using the bounding box of the outline glyph of the same piece
    bb = d.textbbox((0, 0), ch, font=font)
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    x = (size - w) // 2 - bb[0]
    y = (size - h) // 2 - bb[1]
    d.text((x, y), ch, font=font, fill=255)
    return img, (x, y)


def silhouette(outline):
    """Everything not reachable from the border without crossing ink."""
    w, h = outline.size
    px = outline.load()
    outside = [[False] * w for _ in range(h)]
    stack = [(x, 0) for x in range(w)] + [(x, h - 1) for x in range(w)] + \
            [(0, y) for y in range(h)] + [(w - 1, y) for y in range(h)]
    while stack:
        x, y = stack.pop()
        if x < 0 or y < 0 or x >= w or y >= h or outside[y][x] or px[x, y] > 100:
            continue
        outside[y][x] = True
        stack += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
    sil = Image.new("L", (w, h), 0)
    sp = sil.load()
    for y in range(h):
        for x in range(w):
            sp[x, y] = 0 if outside[y][x] else 255
    # keep anti-aliased edge of the outline itself
    for y in range(h):
        for x in range(w):
            sp[x, y] = max(sp[x, y], px[x, y])
    return sil


def c_array(name, data, per_line=24):
    s = "const uint8_t %s[%d] = {\n" % (name, len(data))
    for i in range(0, len(data), per_line):
        s += "  " + ",".join("%d" % b for b in data[i:i + per_line]) + ",\n"
    return s + "};\n"


def gen_pieces():
    # choose the font size so the king fills ~90% of the piece box
    size = PIECE_SIZE
    while True:
        font = ImageFont.truetype(FONT, size)
        bb = ImageDraw.Draw(Image.new("L", (1, 1))).textbbox((0, 0), OUTLINE[5], font=font)
        if max(bb[2] - bb[0], bb[3] - bb[1]) <= PIECE_SIZE - 4:
            break
        size -= 1
    out = ""
    names = []
    for t in range(6):
        o, pos = render_glyph(OUTLINE[t], font, PIECE_SIZE)
        img = Image.new("L", (PIECE_SIZE, PIECE_SIZE), 0)
        ImageDraw.Draw(img).text(pos, SOLID[t], font=font, fill=255)
        # flood fill on outline+solid so gaps in either glyph cannot leak
        comb = Image.new("L", o.size, 0)
        comb.putdata([max(a, b) for a, b in zip(o.tobytes(), img.tobytes())])
        sil = silhouette(comb)
        out += c_array("piece_sil_%d" % t, list(sil.tobytes()))
        out += c_array("piece_outline_%d" % t, list(o.tobytes()))
        out += c_array("piece_solid_%d" % t, list(img.tobytes()))
        names.append(t)
    out += "const uint8_t *const piece_sil[6] = {%s};\n" % ",".join("piece_sil_%d" % t for t in names)
    out += "const uint8_t *const piece_outline[6] = {%s};\n" % ",".join("piece_outline_%d" % t for t in names)
    out += "const uint8_t *const piece_solid[6] = {%s};\n" % ",".join("piece_solid_%d" % t for t in names)
    return out


def gen_font(cname, path, px):
    font = ImageFont.truetype(path, px)
    ascent, descent = font.getmetrics()
    height = ascent + descent
    data = []
    glyphs = []
    for c in range(32, 127):
        ch = chr(c)
        adv = int(round(font.getlength(ch)))
        bb = font.getbbox(ch)
        w = max(1, bb[2] - min(bb[0], 0))
        img = Image.new("L", (w + 1, height), 0)
        ImageDraw.Draw(img).text((-min(bb[0], 0), 0), ch, font=font, fill=255)
        glyphs.append((len(data), w + 1, adv))
        data += list(img.tobytes())
    s = c_array("%s_bits" % cname, data)
    s += "const font_glyph_t %s_glyphs[95] = {\n" % cname
    for off, w, adv in glyphs:
        s += "  {%d, %d, %d},\n" % (off, w, adv)
    s += "};\n"
    s += "const font_t %s = { %s_glyphs, %s_bits, %d, %d };\n\n" % (cname, cname, cname, height, ascent)
    return s


def license_header(desc):
    """The MIT license text from LICENSE as the project's C comment block."""
    here = os.path.dirname(os.path.abspath(__file__))
    text = open(os.path.join(here, "..", "LICENSE"), encoding="utf-8").read()
    text = text.split("MIT License", 1)[1].split("This license applies", 1)[0].strip("\n")
    title = "N6 Chess - " + desc
    out = ["/" + "*" * 75, " --" + " " * max(1, (75 - len(title)) // 2) + title, " --"]
    for line in text.split("\n"):
        if line.startswith("Copyright"):
            out.append(" --           " + line)
        elif line.strip():
            out.append(" -- " + line)
        else:
            out.append(" --")
    out.append(" " + "*" * 75 + "/")
    return "\n".join(out) + "\n"


def main():
    h = license_header("Graphics assets") + """/* Generated by tools/gen_assets.py - do not edit */
#ifndef ASSETS_H
#define ASSETS_H
#include <stdint.h>

#define PIECE_SIZE %d

typedef struct { uint32_t offset; uint8_t width; uint8_t advance; } font_glyph_t;
typedef struct { const font_glyph_t *glyphs; const uint8_t *bits; uint8_t height; uint8_t ascent; } font_t;

extern const uint8_t *const piece_sil[6];
extern const uint8_t *const piece_outline[6];
extern const uint8_t *const piece_solid[6];
extern const font_t font_small, font_large, font_bold;

#endif
""" % PIECE_SIZE
    c = license_header("Graphics assets") + "/* Generated by tools/gen_assets.py - do not edit.\n * Glyphs rendered from DejaVu Sans (Bitstream Vera licence). */\n"
    c += '#include "assets.h"\n\n'
    c += gen_pieces()
    c += gen_font("font_small", FONT, 13)
    c += gen_font("font_large", FONT, 18)
    c += gen_font("font_bold", FONT_BOLD, 16)
    open(os.path.join(OUT, "assets.h"), "w").write(h)
    open(os.path.join(OUT, "assets.c"), "w").write(c)
    print("wrote app/assets.[ch]")


if __name__ == "__main__":
    main()
