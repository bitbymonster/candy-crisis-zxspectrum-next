#!/usr/bin/env python3
"""Check that the Next build shows exactly what the host build's model of the video shows:
JNext's screenshot of the .nex at a frame (headless, well after it has loaded), against the host
build's picture of the same game at the same tick, pixel for pixel.  The game is held between two
ticks at --frame (src/video_next.c g_vf_hold), and the picture taken a few frames later, once the
last tick's sprites are up: with the music taking the time, the game is mid-tick at most frames,
the screen a mixture.

The game starts by itself, from a seed of the moment: a JNext script takes the screenshot and
logs the tick count and the seed then, and the host build runs from that seed (minus the ticks:
main.c adds one each tick) to that tick.  (The script's own screenshot, not
--delayed-screenshot-frames, whose frames are not the script's.)

--level N, --autoplay (the computer on both sides), --two (a game of two players), --solo
(solitaire), --tutorial and --seed S (main.c g_port_seed, set at the
start) choose the game, as tools/tick_profile.py's do; the host build is given the same.

Usage: tools/screen_check.py [BUILDDIR] [--frame N] [--keep DIR] [--level N] [--autoplay] [--two]
                             [--solo] [--tutorial] [--seed S]
Prints the number of pixels that differ; exits 1 if any do."""
import argparse
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"

ap = argparse.ArgumentParser()
ap.add_argument("builddir", nargs="?", default="builddir")
ap.add_argument("--frame", type=int, default=1200, help="JNext's frame")
ap.add_argument("--keep", help="leave the two pictures in this directory")
ap.add_argument("--level", type=int)
ap.add_argument("--autoplay", action="store_true")
ap.add_argument("--two", action="store_true", help="a game of two players (main.c g_start_2p)")
ap.add_argument("--solo", action="store_true", help="solitaire (main.c g_start_solo)")
ap.add_argument("--tutorial", action="store_true", help="the tutorial (main.c g_start_tutorial)")
ap.add_argument("--seed", type=lambda v: int(v, 0))
a = ap.parse_args()
build = os.path.abspath(a.builddir)



def u32(log, name):
    m = re.search(name + r" (\d+) (\d+) (\d+) (\d+)", log)
    return sum(int(m.group(k + 1)) << (8 * k) for k in range(4))


with tempfile.TemporaryDirectory() as tmp:
    out = os.path.abspath(a.keep) if a.keep else tmp
    os.makedirs(out, exist_ok=True)
    host, nxt = os.path.join(out, "host.bmp"), os.path.join(out, "next.png")
    script = os.path.join(tmp, "shot.jds")
    with open(script, "w") as f:
        # (the computer's search a fixed number of placements a tick, as the host build's, not as
        # many as there is time for: src/game/control.c g_ai_tries)
        start = "  set mem[@_g_ai_tries] = 3\n"
        start += f"  set mem[@_g_start_level] = {a.level or 1}\n"  # (straight into a game: no menu)
        if a.autoplay:
            start += "  set mem[@_g_autoplay] = 1\n"
        if a.two:
            start += "  set mem[@_g_start_2p] = 1\n"
        if a.solo:
            start += "  set mem[@_g_start_solo] = 1\n"
        if a.tutorial:
            start += "  set mem[@_g_start_tutorial] = 1\n"
        if a.seed is not None:
            start += "".join(f"  set mem[@_g_port_seed+{i}] = {(a.seed >> 8 * i) & 0xff}\n" for i in range(4))
        f.write(f'on execute @_GameInit once do\n{start}end\n')
        f.write(f'on frame when FRAME == {a.frame} do\n  set mem[@_g_vf_hold] = 1\nend\n'
                f'on frame once when FRAME >= {a.frame + 3} and mem[@_g_vf_shown] == 1 do\n'
                f'  screenshot "{nxt}"\n'
                '  log "ticks ${mem[@_g_ticks]} ${mem[@_g_ticks+1]} ${mem[@_g_ticks+2]} ${mem[@_g_ticks+3]}"\n'
                '  log "seed ${mem[@_g_port_seed]} ${mem[@_g_port_seed+1]} ${mem[@_g_port_seed+2]} '
                '${mem[@_g_port_seed+3]}"\nend\n'
                f'on frame when FRAME == {a.frame + 30} do\n  exit 0\nend\n')  # (the picture written)
    log = subprocess.run(["perl", "-e", "alarm 120; exec @ARGV", JNEXT, "--headless", "--silent",
                          "--load", os.path.join(build, "cc_next.nex"),
                          "--map", os.path.join(build, "cc_next.map"), "--script", script],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    ticks, seed = u32(log, "ticks"), u32(log, "seed")
    n = np.asarray(Image.open(nxt).convert("RGB")).astype(int)
    if n.shape[0] == 512:  # (JNext's screenshots are twice the size)
        n = n[::2, ::2]
    # (the screenshot is taken somewhere in a tick: the picture of the tick before, or this one)
    best = None
    for frame in (ticks - 1, ticks, ticks + 1):
        env = dict(os.environ, CC_SCREENSHOT=host, CC_SCREENSHOT_FRAME=str(frame),
                   CC_SEED=str((seed - ticks) & 0xffffffff))
        if a.level:
            env["CC_LEVEL"] = str(a.level)
        if a.autoplay:
            env["CC_AUTOPLAY"] = "1"
        if a.two:
            env["CC_2P"] = "1"
        if a.solo:
            env["CC_SOLO"] = "1"
        if a.tutorial:
            env["CC_TUTORIAL"] = "1"

        subprocess.run([os.path.join(build, "candycrisis")], cwd=build, env=env, check=True)
        h = np.asarray(Image.open(host).convert("RGB")).astype(int)
        diff = (np.abs(n - h).sum(2) > 0).sum()
        if best is None or diff < best[0]:
            best = (diff, frame)
    print(f"tick {ticks}, seed {seed - ticks & 0xffffffff:#x}: {best[0]} of {h.shape[0] * h.shape[1]} "
          f"pixels differ (host frame {best[1]})")
    sys.exit(1 if best[0] else 0)
