#!/usr/bin/env python3
"""The title menu's time on the Next (JNext, headless), left alone from frame --start for
--seconds, at the build's refresh rate (builddir60, builddir50):

  mixing        the music's mixing (mus_fill, from the interrupt)
  rest of isr   the rest of the interrupt (the copper's halves, the sprites, the AY's effects)
  idle          the game waiting in video_frame (the interrupt's time in it taken out)
  menu work     the rest: the menu's ticks (src/menu.c: the blobs, the items' glow)

and how smooth it looks: for each frame shown (the sprites put up at line 240), the menu's ticks
finished since the last.  At 60Hz every frame should have 1; at 50Hz (60 ticks a second) 1, 1, 1,
1, 2, the 2s 5 frames apart.  A 0 is a frame shown again; late ticks are counted too (video_frame
g_vf_late, from the start), and the music's late halves (g_mus_late: should be 0).

Usage: tools/menu_load.py [BUILD ...] [--start 2500] [--seconds 30]  (default builddir60)"""
import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"


def run(build, start, seconds, tmp):
    hz = 50 if build.rstrip("/").endswith("50") else 60
    end = start + seconds * hz
    state = "late ${mem16[@_g_vf_late]} mlate ${mem16[@_g_mus_late]}"
    marks = [("_music_isr", "I", ""), ("isr_done", "D", ""),
             ("_mus_fill", "M", " and nextreg[0x53] == 48"), ("mus_back_own", "m", ""),
             ("_video_frame", "V", ""), ("_s_tick_start", "T", ""),
             ("_video_sprites_end", "E", ""), ("_video_sprites_isr", "S", "")]
    script = os.path.join(tmp, os.path.basename(build.rstrip("/")) + ".jds")
    with open(script, "w") as f:
        f.write(f'on frame when FRAME == {start} do\n  log "BEGIN {state}"\nend\n')
        for sym, tag, cond in marks:
            f.write(f'on execute @{sym} when FRAME >= {start}{cond} do\n  log "{tag}"\nend\n')
        f.write(f'on frame when FRAME == {end} do\n  log "END {state}"\nend\n'
                f"on frame when FRAME == {end + 2} do\n  exit 0\nend\n")
    out = subprocess.run(["perl", "-e", f"alarm {seconds * 4 + 300}; exec @ARGV", JNEXT, "--headless",
                          "--silent", "--load", os.path.join(build, "cc_next.nex"),
                          "--map", os.path.join(build, "cc_next.map"), "--script", script],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    ev = [(int(m.group(1)), m.group(2)) for m in re.finditer(r"\[jds F:\d+ C:(\d+)\] (\w+)", out)]
    states = dict(re.findall(r"\] (BEGIN|END) (late \d+ mlate \d+)", out))
    b = next(c for c, e in ev if e == "BEGIN")
    z = next(c for c, e in ev if e == "END")
    ev = [(c, e) for c, e in ev if b <= c <= z and e not in ("BEGIN", "END")]
    isr = mix = idle = 0
    depth = isr_t = mix_t = wait_t = in_wait = 0
    waiting = False
    shown, n = [], None
    for c, e in ev:
        if e == "I":
            if depth == 0:
                isr_t = c
            depth += 1
        elif e == "D" and depth:
            depth -= 1
            if depth == 0:
                isr += c - isr_t
                if waiting:
                    in_wait += c - isr_t
        elif e == "M":
            mix_t = c
        elif e == "m" and mix_t:
            mix += c - mix_t
        elif e == "V":
            waiting, wait_t, in_wait = True, c, 0
        elif e == "T" and waiting:
            waiting = False
            idle += c - wait_t - in_wait
        elif e == "S":
            if n is not None:
                shown.append(n)
            n = 0
        elif e == "E" and n is not None:
            n += 1
    total = z - b
    twos = [i for i, x in enumerate(shown) if x == 2]
    gaps = collections.Counter(q - p for p, q in zip(twos, twos[1:]))
    return "\n".join([
        f"{build}: {total / (seconds * hz):.0f} cycles a frame",
        f"  mixing      {100 * mix / total:5.1f}%",
        f"  rest of isr {100 * (isr - mix) / total:5.1f}%",
        f"  idle        {100 * idle / total:5.1f}%  ({idle / (seconds * hz):.0f} cycles a frame)",
        f"  menu work   {100 * (total - isr - idle) / total:5.1f}%",
        f"  ticks shown a frame: {dict(sorted(collections.Counter(shown).items()))} over {len(shown)} frames;"
        f" 2s apart: {dict(sorted(gaps.items()))}",
        f"  at the start: {states.get('BEGIN')}; at the end: {states.get('END')}"])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("builds", nargs="*", default=["builddir60"])
    ap.add_argument("--start", type=int, default=2500)
    ap.add_argument("--seconds", type=int, default=30)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(len(a.builds)) as pool:
        for text in pool.map(lambda bd: run(bd, a.start, a.seconds, tmp), a.builds):
            print(text)


if __name__ == "__main__":
    sys.exit(main())
