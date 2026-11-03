#!/usr/bin/env python3
"""How much of the Z80's time s3mplay's mixer takes for each song, measured in JNext.

Each song is played through to its end (the host build's length, s3mplay_host's "seconds (the
end)") by s3mplay's own .nex at 50Hz and at 60Hz (its builddir50 and builddir60, which set the
rate), headless, served as SONG.S3M (the browser's only entry; ENTER at frame 640 plays it,
as s3mplay's tools/next_test.sh).  The cycle counter is logged at each mix_half call and at
s_measure, which follows it: each half frame's mixing time, the replayer's ticks included.

The mixer works ahead into a ring of four halves (two frames), so what the game will have
left is set by the mixing's average over a few halves, not by one half.  Printed per song and
rate, as % of the frame: the mean; the worst half; the worst 4 halves running (the ring) and
the worst 8; and the player's count of halves dropped as late.

Usage: tools/music_load.py [-j JOBS] [--rates 50,60] SONG.s3m ...
  (--s3mplay DIR: s3mplay's checkout, default ../s3mplay)"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"
LINE = re.compile(r"\[jds F:(\d+) C:(\d+)\] (M|E|late \d+)")

SCRIPT = """on frame when FRAME == 640 do
  press "enter" for 6
end
on execute @_mix_half do
  log "M"
end
on execute @_s_measure do
  log "E"
end
on frame when FRAME == {end} do
  log "late ${{mem[@_s_late]}}"
  exit 0
end
"""


def length(s3mplay, song):
    out = subprocess.run([os.path.join(s3mplay, "builddir", "s3mplay_host"), song, "-s", "900",
                          "-o", os.devnull], capture_output=True, text=True).stderr
    m = re.search(r"([\d.]+) seconds", out)
    return float(m.group(1)) if m else 300.0


def measure(s3mplay, song, hz, secs):
    build = os.path.join(s3mplay, f"builddir{hz}")
    with tempfile.TemporaryDirectory() as tmp:
        sd = os.path.join(tmp, "sd")
        os.mkdir(sd)
        shutil.copy(song, os.path.join(sd, "SONG.S3M"))  # (JNext does not follow a symlink)
        jds = os.path.join(tmp, "t.jds")
        end = 700 + int(secs * hz)
        open(jds, "w").write(SCRIPT.format(end=end))
        p = subprocess.run(["perl", "-e", f"alarm {int(secs * 2) + 300}; exec @ARGV", JNEXT,
                            "--headless", "--silent", "--load", os.path.join(build, "s3mplay.nex"),
                            "--map", os.path.join(build, "s3mplay.map"), "--esxdos-stub-root", sd,
                            "--script", jds], capture_output=True, text=True)
    m_at, costs, frames, late = None, [], [], None
    for f, c, what in LINE.findall(p.stdout + p.stderr):
        f, c = int(f), int(c)
        frames.append((f, c))
        if what == "M":
            m_at = c
        elif what == "E" and m_at is not None:
            costs.append(c - m_at)
            m_at = None
        elif what.startswith("late"):
            late = int(what.split()[1])
    if len(costs) < 100:
        return None
    (f0, c0), (f1, c1) = frames[0], frames[-1]
    frame = (c1 - c0) / (f1 - f0)
    costs = costs[8:]  # (the ring filled at the start: four halves back to back)
    pct = [100 * x / frame for x in costs]  # each half's mixing, as % of a whole frame

    def worst(n):  # the worst run of n halves, as % of the n/2 frames they fill
        s = sum(pct[:n])
        best = s
        for i in range(n, len(pct)):
            s += pct[i] - pct[i - n]
            best = max(best, s)
        return best * 2 / n

    return dict(mean=sum(pct) / len(pct) * 2, half=max(pct) * 2, w4=worst(4), w8=worst(8),
                late=late, frame=frame, secs=secs)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("songs", nargs="+")
    ap.add_argument("-j", type=int, default=6)
    ap.add_argument("--rates", default="50,60")
    ap.add_argument("--s3mplay", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                      "../../s3mplay"))
    a = ap.parse_args()
    rates = [int(r) for r in a.rates.split(",")]
    lengths = {s: length(a.s3mplay, s) for s in a.songs}
    jobs = [(s, hz) for s in a.songs for hz in rates]
    with ThreadPoolExecutor(a.j) as ex:
        results = list(ex.map(lambda j: measure(a.s3mplay, j[0], j[1], lengths[j[0]]), jobs))
    print(f"{'song':24} {'Hz':>3} {'secs':>5} {'mean':>5} {'half':>5} {'4 hv':>5} {'8 hv':>5} late")
    for (s, hz), r in zip(jobs, results):
        name = os.path.basename(s)
        if r is None:
            print(f"{name:24} {hz:3} (no measurement)")
            continue
        print(f"{name:24} {hz:3} {r['secs']:5.0f} {r['mean']:5.1f} {r['half']:5.1f} {r['w4']:5.1f} "
              f"{r['w8']:5.1f} {r['late']}")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
