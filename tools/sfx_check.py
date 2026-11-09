#!/usr/bin/env python3
"""Check the sound effects on the Next (JNext, headless) against what they should be.

The AY's: the computer against the computer from LEVEL (src/main.c g_start_level, g_autoplay),
the music silenced (g_mus_song cleared at each music_go: the engine plays silence then), its
sound recorded (--wav-record) and the effects' queue (src/sound_play.h) logged each frame at
line 240, as the interrupt takes it (at input_sample).  The
requests are played through a model of src/sfx_engine.c (the same voices, steps and periods) and
tools/sfx_ay.py's AY, for each side (AY 0 the left, AY 1 the right, AY 2 both), and the two
compared by their loudness a frame (the envelopes' correlation: JNext's AY and the model differ
in the waveform's detail, not in what is played when).  The left side should follow the left
player's effects only, the right the right's.

The samples (--pcm): the computer on both sides, the round ended by filling one board's middle
column (a JNext script),
kLoss if the left's (the left player losing), else kVictory; the DAC writes traced (--dac-trace)
must hold the sample's bytes, every one, in order, on all three DACs.

--inject chime,click,...: those effects asked for on the middle chip (AY 2, both sides), two
seconds apart, by the script: the game plays them seldom or not at all (PlayMono's are mostly
the menus').

Usage: tools/sfx_check.py [--build builddir60] [--hz 60] [--seconds 20] [--level 3]
                          [--inject NAME,...] [--keep DIR]
       tools/sfx_check.py --pcm loss|victory [--build builddir60]"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sfx_ay  # noqa: E402

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"
LOAD = 1500
SHIFT = int(os.environ.get("SFX_SHIFT", "0"))
SKIP = 120  # (frames from LOAD not compared: the effects begun before it are not in the log)


def ranks(v):
    """v's ranks (ties averaged): Spearman's correlation is Pearson's of the ranks, so that a
    difference in the AY's volume curve (JNext's against the model's) does not count"""
    order = np.argsort(v, kind="stable")
    r = np.empty(len(v))
    r[order] = np.arange(len(v))
    vs = v[order]
    i = 0
    while i < len(v):
        j = i
        while j + 1 < len(v) and vs[j + 1] == vs[i]:
            j += 1
        r[order[i:j + 1]] = (i + j) / 2
        i = j + 1
    return r


def rcorr(a, b):
    return np.corrcoef(ranks(np.round(a, 4)), ranks(np.round(b, 4)))[0, 1]


def jnext(build, script, extra, seconds):
    return subprocess.run(["perl", "-e", f"alarm {seconds * 3 + 200}; exec @ARGV", JNEXT, "--headless",
                           "--load", os.path.join(build, "cc_next.nex"),
                           "--map", os.path.join(build, "cc_next.map"), "--script", script] + extra,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout


class Model:
    """src/sfx_engine.c, step for step"""

    def __init__(self, hz60=True):
        self.tables, self.first = [], []
        for parts in sfx_ay.effects():
            self.first.append((len(self.tables), len(parts)))
            self.tables += parts
        self.v = [[None] * 3 for _ in range(3)]
        self.step = 256 if hz60 else 307

    def take(self, which, chip, freq):
        if which >= len(self.first) or chip > 2 or not self.first[which][1]:
            return
        t0, n = self.first[which]
        f = 16 + min(freq, 239)
        step, scale = (self.step * f) >> 4, 4096 // f
        v = self.v[chip]
        used = set()
        for p in range(n):
            t, use = t0 + p, None
            for k in range(3):
                if k not in used and v[k] and v[k]["which"] == t:
                    use = k
            if use is None:
                for k in range(3):
                    if k not in used and not v[k]:
                        use = k
            if use is None and p == 0:
                use = 0
                for k in (1, 2):
                    if (v[k]["pos"] >> 8) * 4 // v[k]["len"] > (v[use]["pos"] >> 8) * 4 // v[use]["len"]:
                        use = k
            if use is None:
                break
            used.add(use)
            v[use] = dict(which=t, len=len(self.tables[t]), pos=0, step=step, scale=scale)

    @staticmethod
    def scaled(p, scale):
        if scale == 256:
            return p
        return ((p >> 8) * scale + (((p & 0xff) * scale) >> 8)) & 0xffff

    def frame(self):
        """[(tones[3], vols[3], noise period, mixer)] for the three chips"""
        out = []
        for c in range(3):
            tones, vols, noise, mix, loudest = [0] * 3, [0] * 3, 0, 0x3f, 0
            for k in range(3):
                v = self.v[c][k]
                if not v:
                    continue
                f = v["pos"] >> 8
                if f >= v["len"]:
                    self.v[c][k] = None
                    continue
                vol, tone, n = self.tables[v["which"]][f]
                vols[k] = vol
                if tone:
                    tones[k] = self.scaled(tone, v["scale"]) or 1
                    mix &= ~(1 << k)
                if n:
                    mix &= ~(8 << k)
                    if vol >= loudest:
                        loudest = vol
                        noise = self.scaled(n, v["scale"]) or 1
                v["pos"] = (v["pos"] + v["step"]) & 0xffff
            out.append((tones, vols, noise, mix))
        return out


def render_chip(frames, hz, rate):
    """One chip's frames ([(tones, vols, noise, mix)]) through the AY model, at rate"""
    n = int(len(frames) * rate / hz) + 1
    out = np.zeros(n)
    tick = sfx_ay.AY_CLOCK / 16 / rate
    tp, to, npz, lfsr, no = [0.0] * 3, [1] * 3, 0.0, 1, 1
    for i, (tones, vols, noise, mix) in enumerate(frames):
        a, b = int(i * rate / hz), min(int((i + 1) * rate / hz), n)
        if not any(vols):
            continue
        for s in range(a, b):
            for k in range(3):
                if tones[k]:
                    tp[k] += tick
                    while tp[k] >= tones[k]:
                        tp[k] -= tones[k]
                        to[k] ^= 1
            if noise:
                npz += tick
                while npz >= noise * 2:
                    npz -= noise * 2
                    lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 3)) & 1) << 16)
                    no = lfsr & 1
            x = 0.0
            for k in range(3):
                t = to[k] if not mix & (1 << k) else 1
                m = no if not mix & (8 << k) else 1
                x += sfx_ay.AY_VOL[vols[k]] * (t & m)
            out[s] = x
    return out


def envelope(x, rate, hz):
    """Loudness a frame: the RMS of x less its local mean (the AY's DC)"""
    w = int(rate / hz)
    k = np.ones(w) / w
    x = x - np.convolve(x, np.ones(64) / 64, "same")
    return np.sqrt(np.convolve(x * x, k, "same")[::w])


def check_ay(a, tmp):
    script = os.path.join(tmp, "ay.jds")
    q = " ".join(f"${{mem[@_g_sfx_q+{i}]}}" for i in range(16))
    end = LOAD + a.seconds * a.hz
    with open(script, "w") as f:
        f.write(f"on execute @_GameInit once do\n  set mem[@_g_start_level] = {a.level}\n"
                "  set mem[@_g_autoplay] = 1\nend\n"
                "on execute @_music_go do\n  set mem[@_g_mus_song] = 0\nend\n"
                f'on execute @_input_sample when FRAME >= {LOAD} do\n  log "Q ${{mem[@_g_sfx_head]}} {q}"\nend\n'
                f"on frame when FRAME == {end} do\n  exit 0\nend\n")
        # (--inject: effects asked for on the middle chip, every 2 seconds from SKIP on: every
        # slot of the queue set to the request, then one more counted)
        for n, name in enumerate(a.inject.split(",") if a.inject else []):
            req = sfx_ay.NAMES.index(name) | 2 << 5
            fill = "".join(f"  set mem[@_g_sfx_q+{2 * e}] = {req}\n  set mem[@_g_sfx_q+{2 * e + 1}] = 0\n"
                           for e in range(8))
            f.write(f"on frame when FRAME == {LOAD + SKIP + 30 + 120 * n} do\n{fill}"
                    "  set mem[@_g_sfx_head] = mem[@_g_sfx_head] + 1\nend\n")
    wav = os.path.join(a.keep or tmp, "sfx_ay.wav")
    out = jnext(a.build, script, ["--wav-record", wav], a.seconds + 30)
    # the requests: each new head's entries, at the frame first seen
    reqs, head = [], None
    for m in re.finditer(r"F:(\d+) C:\d+\] Q (\d+) ([\d ]+?) \[client", out):
        fr, h, qb = int(m.group(1)), int(m.group(2)), list(map(int, m.group(3).split()))
        if head is None:
            head = h
        while head != h:
            e = head & 7
            reqs.append((fr, qb[2 * e] & 31, qb[2 * e] >> 5, qb[2 * e + 1]))
            head = (head + 1) & 0xff
    if not reqs:
        print("no requests seen")
        return False
    with wave.open(wav) as w:
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float).reshape(-1, 2) / 32768
    # the model, frame by frame from LOAD
    model = Model(a.hz == 60)
    chips = [[], [], []]
    byf = {}
    for fr, which, chip, freq in reqs:  # (logged at line 240, as the interrupt takes them)
        byf.setdefault(fr - SHIFT, []).append((which, chip, freq))
    for fr in range(LOAD, end):
        for r in byf.get(fr, []):
            model.take(*r)
        for c, st in enumerate(model.frame()):
            chips[c].append(st)
    hz = a.hz
    ch = [render_chip(chips[c], hz, rate) for c in range(3)]
    want = [ch[0] + ch[2], ch[1] + ch[2]]
    # the recording: JNext's starts some frames after its count does (its warm start), and its
    # frames are not quite 1/60s of it: it is mapped onto the game's frames by the speed and the
    # offset that fit the model best (the left and right together)
    ok = True
    names = ["left", "right"]
    ew = [envelope(want[side], rate, hz) for side in range(2)]
    eo = [envelope(ch[1 - side], rate, hz) for side in range(2)]
    n = len(ew[0])

    # the recording, high-passed and squared once (its envelopes are sums over windows of it)
    hp = [x[:, side] - np.convolve(x[:, side], np.ones(64) / 64, "same") for side in range(2)]
    cum = [np.concatenate([[0], np.cumsum(h * h)]) for h in hp]

    def recorded(k, lag):
        """The recording's envelopes, a game frame at a time from LOAD, if a game frame is k of
        the recording's 60ths and LOAD is lag of them in (fractions too: the AY changes at line
        240, not at a frame's start)"""
        w = rate / hz * k
        edges = (lag * rate / hz + np.arange(n + 1) * w).astype(int)
        if edges[-1] >= len(x):
            return [None, None]
        return [np.sqrt(np.maximum(np.diff(c[edges]) / w, 0)) for c in cum]

    def score(k, lag):
        g = recorded(k, lag)
        if g[0] is None:
            return -2
        return sum(np.corrcoef(g[s_][SKIP:], ew[s_][SKIP:])[0, 1] for s_ in range(2))

    total = len(x) / rate * hz
    best = (-3, 1.0, 0)
    for k in np.arange(0.95, 1.06, 0.005):
        for lag in range(0, int(total - n * k), 4):
            sc = score(k, lag)
            if sc > best[0]:
                best = (sc, k, lag)
    _, k0, l0 = best
    for k in np.arange(k0 - 0.005, k0 + 0.0051, 0.0005):
        for lag in np.arange(max(0, l0 - 6), l0 + 6, 0.25):
            sc = score(k, lag)
            if sc > best[0]:
                best = (sc, k, lag)
    _, k, lag = best
    eg = recorded(k, lag)
    print(f"(the recording: the game's frame {LOAD} at its {lag / hz:.3f}s, a game frame {k:.4f} of its {hz}ths of a second)")
    if os.environ.get("SFX_DUMP"):
        for i in range(n):
            print(i + LOAD, " ".join(f"{eg[s_][i]:.4f}/{ew[s_][i]:.3f}" for s_ in range(2)),
                  [r_[1:] for r_ in reqs if r_[0] == i + LOAD])
    for side in range(2):
        r = rcorr(eg[side][SKIP:], ew[side][SKIP:])
        r_other = rcorr(eg[side][SKIP:], eo[side][SKIP:])
        mine = sum(1 for r_ in reqs if r_[2] == side)
        print(f"{names[side]}: {mine} effects (and {sum(1 for r_ in reqs if r_[2] == 2)} both sides), loudness a frame against the model's: r = {r:.3f}; "
              f"against the other side's: r = {r_other:.3f}")
        ok &= r > 0.9 and r_other < 0.5
    kinds = {}
    for _, which, chip, _ in reqs:
        kinds[sfx_ay.NAMES[which]] = kinds.get(sfx_ay.NAMES[which], 0) + 1
    print("requests:", ", ".join(f"{k} {v}" for k, v in sorted(kinds.items())))
    return ok


def check_pcm(a, tmp):
    k = {"loss": 8, "victory": 9}[a.pcm]
    want = np.frombuffer(sfx_ay.pcm(k), np.uint8)
    col = 2 if a.pcm == "loss" else 2 + 6  # (the left board's middle column, or the right's)
    script = os.path.join(tmp, "pcm.jds")
    fill = "\n".join(f"  set mem[@_grid+{col * 13 + y}] = {1 + y % 2}" for y in range(13))
    with open(script, "w") as f:
        f.write("on execute @_GameInit once do\n  set mem[@_g_start_level] = 1\n"
                "  set mem[@_g_autoplay] = 1\nend\n"
                f"on frame when FRAME == {LOAD} do\n{fill}\nend\n"
                f"on frame when FRAME == {LOAD + 900} do\n  exit 0\nend\n")
    trace = os.path.join(a.keep or tmp, "pcm.csv")
    jnext(a.build, script, ["--silent", "--dac-trace", trace], 40)
    # the trace: each DAC's values in order; the sample's run within each
    vals = {}
    for line in open(trace):
        p = line.strip().split(",")
        if len(p) < 3 or not p[-1].strip().lstrip("-").isdigit():
            continue
        vals.setdefault(p[-2].strip(), []).append(int(p[-1]))
    ok = bool(vals)
    for dac, v in sorted(vals.items()):
        v = np.array(v, np.uint8)
        # the sample's first 16 bytes after its silence, found; then all of it compared from
        # there (each place they are)
        a0 = int(np.argmax(want != 0x80))
        same, s, at = False, -1, 0
        while not same:
            at = bytes(v).find(bytes(want[a0:a0 + 16]), at)
            if at < 0:
                break
            s = at - a0
            same = s >= 0 and len(v) - s >= len(want) and np.array_equal(v[s:s + len(want)], want)
            at += 1
        print(f"DAC {dac}: {len(v)} writes; the {a.pcm} sample ({len(want)} bytes) "
              f"{'all there, in order' if same else 'NOT found whole'}"
              + (f" (from write {s})" if s >= 0 else ""))
        ok &= same
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="builddir60")
    ap.add_argument("--seconds", type=int, default=20)
    ap.add_argument("--level", type=int, default=3)
    ap.add_argument("--hz", type=int, default=60, help="the build's refresh rate (builddir50: 50)")
    ap.add_argument("--pcm", choices=["loss", "victory"])
    ap.add_argument("--inject", help="effects (sfx_ay.py NAMES, by commas) asked for on the middle chip, "
                                     "2 seconds apart, as the game seldom plays them")
    ap.add_argument("--keep")
    a = ap.parse_args()
    a.build = os.path.abspath(a.build)
    with tempfile.TemporaryDirectory() as tmp:
        ok = check_pcm(a, tmp) if a.pcm else check_ay(a, tmp)
    print("OK" if ok else "DIFFERENT")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
