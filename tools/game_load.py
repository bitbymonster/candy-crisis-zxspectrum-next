#!/usr/bin/env python3
"""How the game keeps up with its music on the Next (JNext, headless): for each level asked, the
computer against the computer from that level (src/main.c g_start_level, g_autoplay, set by the
script), for SECONDS from a second after the music starts, at the build's refresh rate
(builddir60: -Dforce_hz=60).

The music is mixed by the line interrupt first (src/music_play.h), and the game has what is left:
it runs a tick each 60th of a second, at once if behind, and lets ticks go past 5 behind
(src/video_next.c video_frame).  Printed for each level, over the seconds measured:
  speed    the game's ticks against the 60 a second it should have run (100%: kept up)
  late     ticks begun late (due before the one before had ended), %
  most     the most ticks due at once (from the start: the first level's included)
  lost     ticks let go
  mlate    the music's halves not mixed in time (the copper played one again): should be 0
  level    the level reached by the end (the computer may win a round or two)

--human: the left player is left alone, the computer on the right only (as in a game against it,
but that nobody plays: the left board fills and the round is lost, again and again).

Usage: tools/game_load.py [--build builddir60] [--seconds 60] [-j 4] [--human] [--seed N] [LEVEL ...]
  (default levels 1-12)"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"
LOAD = 3000  # (frames allowed for the .nex and the first song to load)


def run(build, level, seconds, hz, tmp, auto=1, seed=None):
    end = LOAD + seconds * hz
    script = os.path.join(tmp, f"level{level}.jds")
    w = lambda name, n: " ".join(f"${{mem[@{name}+{i}]}}" for i in range(n))  # noqa: E731
    state = (f'ticks {w("_g_ticks", 4)} late {w("_g_vf_late", 2)} lost {w("_g_vf_lost", 2)} '
             f'most ${{mem[@_g_vf_most]}} mlate {w("_g_mus_late", 2)} level ${{mem[@_level]}}')
    with open(script, "w") as f:
        seeds = "" if seed is None else "".join(f"  set mem[@_g_port_seed+{i}] = {(seed >> 8 * i) & 0xff}\n"
                                                for i in range(4))
        f.write(f"on execute @_GameInit once do\n  set mem[@_g_start_level] = {level}\n"
                f"  set mem[@_g_autoplay] = {auto}\n{seeds}end\n"
                f'on execute @_music_go once do\n  log "GO"\nend\n'
                f'on frame when FRAME % {hz} == 0 do\n  log "S {state}"\nend\n'
                f"on frame when FRAME == {end + 2} do\n  exit 0\nend\n")
    out = subprocess.run(["perl", "-e", f"alarm {seconds * 2 + 200}; exec @ARGV", JNEXT, "--headless",
                          "--silent", "--load", os.path.join(build, "cc_next.nex"),
                          "--map", os.path.join(build, "cc_next.map"), "--script", script],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    go = re.search(r"F:(\d+) C:\d+\] GO", out)
    if not go:
        return level, None
    snaps = []  # (frame, state) from a second after the music started, for SECONDS
    for m in re.finditer(r"F:(\d+) C:\d+\] S ticks (.*?) \[client", out):
        frame, f = int(m.group(1)), m.group(2).split()
        if frame < int(go.group(1)) + hz or len(snaps) > seconds:
            continue
        num = lambda i, n: sum(int(f[i + k]) << (8 * k) for k in range(n))  # noqa: E731
        snaps.append(dict(ticks=num(0, 4), late=num(5, 2), lost=num(8, 2), most=int(f[11]),
                          mlate=num(13, 2), level=int(f[16])))
    if len(snaps) <= seconds:
        return level, None
    a, b = snaps[0], snaps[-1]
    ticks = b["ticks"] - a["ticks"]
    return level, dict(speed=100 * ticks / (seconds * 60), late=100 * (b["late"] - a["late"]) / max(ticks, 1),
                       most=b["most"] / 10, lost=(b["lost"] - a["lost"]) // 10, mlate=b["mlate"] - a["mlate"],
                       level=b["level"])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("levels", nargs="*", type=int, default=list(range(1, 13)))
    ap.add_argument("--build", default="builddir60")
    ap.add_argument("--seconds", type=int, default=60)
    ap.add_argument("--hz", type=int, default=60)
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--human", action="store_true", help="the left player left alone (no computer)")
    ap.add_argument("--seed", type=lambda v: int(v, 0), default=0x1a1b,
                    help="the game's seed (main.c g_port_seed: else the raster line at the start, which "
                         "moves with any change to the loading, and the game with it); -1, as it falls")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(a.j) as pool:
        jobs = [pool.submit(run, os.path.abspath(a.build), lv, a.seconds, a.hz, tmp,
                            0 if a.human else 1, None if a.seed < 0 else a.seed) for lv in a.levels]
        print(f"{'level':>5} {'speed':>6} {'late':>6} {'most':>5} {'lost':>5} {'mlate':>5} {'reached':>7}")
        for j in jobs:
            lv, r = j.result()
            if r is None:
                print(f"{lv:5}  (no result)")
                continue
            print(f"{lv:5} {r['speed']:5.1f}% {r['late']:5.1f}% {r['most']:5.1f} {r['lost']:5} {r['mlate']:5} {r['level']:7}")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
