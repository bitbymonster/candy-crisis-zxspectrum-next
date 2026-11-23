#!/usr/bin/env python3
"""Make art/qr_candy.txt: the QR code the WiFi page shows (src/download.c; the address of the
landing page, tools/build_assets.py reads the matrix from the text: no QR library is needed to
build the game).  Needs `pip install segno` (not a build requirement).
Usage: tools/make_qr.py [URL] [OUT.txt]    ('#' a dark module, '.' a light one; no quiet zone)"""
import os
import sys

import segno

url = sys.argv[1] if len(sys.argv) > 1 else "https://bitby.monster/candy"
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "art",
                                                         "qr_candy.txt")
qr = segno.make(url, error="m", micro=False, boost_error=False)
rows = ["".join("#" if m else "." for m in row) for row in qr.matrix]
open(out, "w").write("\n".join(rows) + "\n")
print(f"{url}: version {qr.version}, {len(rows)} modules a side -> {out}")
