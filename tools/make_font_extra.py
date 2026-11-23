#!/usr/bin/env python3
"""Draw art/font_extra.png: the characters the score's font (the original's PICT_203) lacks, which
the text screens want (build_assets.py EXTRA_CHARS: "/,:-").  Each is a cell of 8 x 16 pixels, in
that order, left to right; ink is any opaque pixel darker than mid grey (here black on white).
Edit the png by hand, if you like: build_assets.py colours the ink as the font's own letters
(a gradient down the cell, the darker edge) and ignores everything else.
Usage: tools/make_font_extra.py [OUT.png]"""
import os
import sys

import numpy as np
from PIL import Image

CHARS = "/,:-"


def glyph(c):
    g = np.zeros((16, 8), bool)
    if c == "/":  # a stroke 3 wide, leaning right
        for y in range(16):
            x = round(6 - y * 5 / 15)
            g[y, max(0, x - 1):min(8, x + 2)] = True
    elif c == ":":  # two dots like the font's '.' (rows 8-11, columns 2-5), one above
        for top in (2, 9):
            g[top:top + 4, 2:6] = True
            g[top, 2:6] = [False, True, True, False]
            g[top + 3, 2:6] = [False, True, True, False]
    elif c == ",":  # a dot, low, with a tail
        g[9:13, 2:6] = True
        g[9, 2], g[9, 5], g[12, 2], g[12, 5] = False, False, False, False
        g[13:15, 2:5] = True
        g[15, 1:4] = True
    elif c == "-":
        g[7:9, 1:7] = True
    return g


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                             "..", "art", "font_extra.png")
    sheet = np.full((16, 8 * len(CHARS)), 255, np.uint8)
    for i, c in enumerate(CHARS):
        sheet[:, i * 8:i * 8 + 8][glyph(c)] = 0
    Image.fromarray(sheet).save(out)


if __name__ == "__main__":
    main()
