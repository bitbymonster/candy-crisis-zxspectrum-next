#!/usr/bin/env python3
"""Check that the game on the Next plays its music exactly as s3mplay's host build mixes it: for
each level asked, the computer against the computer from that level (src/main.c g_start_level,
g_autoplay) in JNext, headless, its DAC writes traced, against s3mplay_host's for the level's
song (the original's mod_(128 + n), a MOD converted by tools/mod2s3m.py as the build does), with
s3mplay's tools/dac_compare.py.  So it checks the music's integration: the interrupt, its pages
and stack, the ring, the copper's halves while the game runs.  The game's FastMusic (a player
in a panic) would make them differ: it is reported if it happened.  A round that ends within
the time stops the song (victory.c EndRound: ChooseMusic(-1)): the comparison stops 6 frames
before it, and says so.

Usage: tools/music_check.py [--build builddir60] [--hz 60] [--seconds 30] [-j 4] LEVEL ...
  (--s3mplay DIR: s3mplay's checkout, built, default ../s3mplay)"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mod2s3m  # noqa: E402

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"
MUS_RATE = {60: (8040, 67), 50: (8000, 80)}  # (samples a second, a half: src/music_engine.c s_set_rate)
MUS_RATE_TITLE = {60: (15240, 127), 50: (12700, 127)}  # (the title song's, on the menu)
SONG_TITLE = 13
RES = os.path.expanduser("~/Developer/opensource/CandyCrisis/CandyCrisisResources")


def song_of(level):
    """The level's ChooseMusic number: level.c characterList's .music (its 7th field); the
    title's for 0"""
    if level == 0:
        return SONG_TITLE
    src = open(os.path.join(HERE, "../src/game/level.c")).read()
    rows = re.findall(r"^\s*\{\s*(-?\d+),\s*(\d+),\s*(\d+),\s*\{[^}]*\},\s*(\d+),\s*(\d+),\s*(\d+),",
                      src, re.M)
    return int(rows[level - 1][5])


def run(a, level, tmp):
    song = song_of(level)
    s3m = os.path.join(tmp, f"song{level}.s3m")
    mod = os.path.join(RES, f"mod_{128 + song}.mod")
    if os.path.exists(mod):
        open(s3m, "wb").write(mod2s3m.convert(open(mod, "rb").read()))
    else:
        s3m = os.path.join(RES, f"mod_{128 + song}.s3m")
    frames = 1200 + a.seconds * a.hz
    script = os.path.join(tmp, f"level{level}.jds")
    with open(script, "w") as f:
        if level:
            f.write(f"on execute @_GameInit once do\n  set mem[@_g_start_level] = {level}\n"
                    "  set mem[@_g_autoplay] = 1\nend\n")
        f.write(
                'on execute @_FastMusic once do\n  log "FAST"\nend\n'
                'on execute @_music_go once do\n  log "GO"\nend\n'
                'on execute @_EndRound once do\n  log "END"\nend\n'
                f'on frame when FRAME == {frames} do\n  log "late ${{mem16[@_g_mus_late]}}"\n  exit 0\nend\n')
    trace = os.path.join(tmp, f"level{level}.csv")
    log = subprocess.run(["perl", "-e", f"alarm {a.seconds * 4 + 200}; exec @ARGV", JNEXT, "--headless",
                          "--silent", "--load", os.path.join(a.build, "cc_next.nex"),
                          "--map", os.path.join(a.build, "cc_next.map"), "--script", script,
                          "--dac-trace", trace],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    host = os.path.join(tmp, f"level{level}.dac")
    rate, half = (MUS_RATE_TITLE if level == 0 else MUS_RATE)[a.hz]
    subprocess.run([os.path.join(a.s3mplay, "builddir/s3mplay_host"), s3m, "-d", host,
                    "-s", str(a.seconds + 30), "-r", str(rate), "-n", str(half)],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    # (the round's end, if within the time: the song's samples to it, from its start, less 6 frames: it
    # stops a frame or two before EndRound's frame, counted from music_go's)
    go, end = re.search(r"F:(\d+) C:\d+\] GO", log), re.search(r"F:(\d+) C:\d+\] END", log)
    until = []
    if go and end:
        frames_played = int(end.group(1)) - int(go.group(1)) - 6
        until = [str(frames_played * rate // a.hz)]
    cmp = subprocess.run([sys.executable, os.path.join(a.s3mplay, "tools/dac_compare.py"), trace, host] + until,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    late = re.search(r"late (\d+)", log)
    notes = [f"late {late.group(1) if late else '?'}"] + (["FastMusic happened"] if "FAST" in log else [])
    if until:
        notes.append(f"the round ended {frames_played / a.hz:.1f} s in: compared to there")
    return level, song, cmp.returncode == 0, cmp.stdout.strip().replace("\n", "; "), ", ".join(notes)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("levels", nargs="+", type=int)
    ap.add_argument("--build", default="builddir60")
    ap.add_argument("--hz", type=int, default=60)
    ap.add_argument("--seconds", type=int, default=30)
    ap.add_argument("--s3mplay", default=os.path.join(HERE, "../../s3mplay"))
    ap.add_argument("-j", type=int, default=4)
    a = ap.parse_args()
    a.build = os.path.abspath(a.build)
    ok = True
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(a.j) as pool:
        for level, song, same, text, notes in pool.map(lambda lv: run(a, lv, tmp), a.levels):
            print(f"level {level} (song {128 + song}): {'same' if same else 'DIFFERENT'}: {text} ({notes})")
            ok &= same
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
