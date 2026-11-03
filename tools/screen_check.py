#!/usr/bin/env python3
"""Check that the Next build shows exactly what the host build's model of the video shows:
the host build's picture at a frame against JNext's screenshot of the .nex (headless, at a
frame well after it has loaded), pixel for pixel.

Usage: tools/screen_check.py [BUILDDIR] [--host-frame N] [--next-frame N] [--keep DIR]
Prints the number of pixels that differ; exits 1 if any do."""
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"

ap = argparse.ArgumentParser()
ap.add_argument("builddir", nargs="?", default="builddir")
ap.add_argument("--host-frame", type=int, default=2)
ap.add_argument("--next-frame", type=int, default=900)
ap.add_argument("--keep", help="leave the two pictures in this directory")
a = ap.parse_args()
build = os.path.abspath(a.builddir)

with tempfile.TemporaryDirectory() as tmp:
    out = a.keep or tmp
    host, nxt = os.path.join(out, "host.bmp"), os.path.join(out, "next.png")
    env = dict(os.environ, CC_SCREENSHOT=host, CC_SCREENSHOT_FRAME=str(a.host_frame))
    subprocess.run([os.path.join(build, "candycrisis")], cwd=build, env=env, check=True)
    subprocess.run(["perl", "-e", "alarm 120; exec @ARGV", JNEXT, "--headless", "--silent",
                    "--load", os.path.join(build, "cc_next.nex"), "--delayed-screenshot", nxt,
                    "--delayed-screenshot-frames", str(a.next_frame)],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    h = np.asarray(Image.open(host).convert("RGB")).astype(int)
    n = np.asarray(Image.open(nxt).convert("RGB")).astype(int)
    if n.shape[0] == 2 * h.shape[0]:  # (JNext's screenshots are twice the size)
        n = n[::2, ::2]
    diff = (np.abs(n - h).sum(2) > 0).sum()
    print(f"{diff} of {h.shape[0] * h.shape[1]} pixels differ")
    sys.exit(1 if diff else 0)
