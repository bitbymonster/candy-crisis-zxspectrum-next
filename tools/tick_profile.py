#!/usr/bin/env python3
"""Where a game tick's time goes on the Next (JNext, headless): the computer against the computer
from LEVEL (src/main.c g_start_level, g_autoplay) at a fixed seed, every tick of SECONDS timed by
markers (`on execute` at functions' entries, logged with JNext's cycle count):

  tick     GameTick to video_frame (the game's work for the tick, and DrawSprites)
  p0, p1   each player's part of HandlePlayers (from its UpdateScore to the next player's, or to
           UpdateOpponent)
  draw     DrawSprites (to video_frame)
  isr      the music's interrupt (music_isr to isr_done; nested ones once), taken out of the
           others and counted apart

Each tick is put in the group of the role each player had at its start (src/game/players.h:
kZapBlobs, kKillBlobs, kDropGrays...), and for each group printed: the ticks, and a player's
part's median, 90th percentile and most, in thousands of cycles and in frames (a frame: the
cycles between two frames' line interrupts, measured).  --fns NAME,... also times those
functions, entry to the next marker of any kind (so a function's time includes what it calls
until the next function timed: name functions that follow one another).

--incl NAME,... times those functions' calls whole, from entry to return (hooks after each call
to them, found in the binaries), the music's interrupt taken out, grouped by the role of the
player whose part of the tick they were in.

Usage: tools/tick_profile.py [--build builddir60] [--level 10] [--seconds 60] [--seed 0x1a1b]
                             [--human] [--fill N] [--over K] [--fns NAME,...]
                             [--incl NAME,...]"""
import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile

from game_load import fill_script

JNEXT = "/Applications/jnext.app/Contents/MacOS/jnext"
LOAD = 1500
ROLES = ["Falling", "Retrieve", "Place", "Jiggle", "FastJiggle", "Lockdown", "DropBlobs", "Zap",
         "Kill", "DropGrays", "Losing", "Winning", "Choose", "Waiting", "Idle", "WaitRetrieval"]
# where code is, so that a marker fires only for its own: (MMU slot's next register, page) for the
# banks the music's interrupt maps over (src/next_mem.h)
BANKS = {"BANK_20": (0x50, 40), "BANK_21": (None, None), "code_compiler": (None, None)}


def symbols(mapfile):
    out = {}
    for line in open(mapfile):
        m = re.match(r"(\S+)\s+= \$([0-9A-F]+) ; addr, \w+, \w*, (\S+), (\S+),", line)
        if m:
            out[m.group(1)] = (int(m.group(2), 16), m.group(4))
    return out


ORG = {"CODE": 0x8000, "BANK_20": 0x0000, "BANK_21": 0x4000, "BANK_22": 0xc000, "BANK_23": 0xc000}


def call_sites(build, syms, sym):
    """The return addresses of the calls to sym (CALL nn: 0xCD), in main memory and the banks
    that can reach it (all, for main memory's code and banks 20-21; its own, for 22-23)"""
    target, sect = syms[sym]
    out = []
    for region, org in ORG.items():
        if sect in ("BANK_22", "BANK_23") and region != sect:
            continue  # (the switchable banks' functions are called from their own bank, else by stub)
        path = os.path.join(build, f"cc_next_{region}.bin")
        if not os.path.exists(path):
            continue
        b = open(path, "rb").read()
        pat = bytes([0xCD, target & 0xff, target >> 8])
        i = b.find(pat)
        while i >= 0:
            out.append((org + i + 3, region))
            i = b.find(pat, i + 1)
    return out


def guard_at(addr, section):
    return guard(None, {None: (addr, section)})


def guard(sym, syms):
    """The condition a marker at sym needs, for the page its code is in"""
    addr, section = syms[sym]
    if section == "BANK_20":
        return f" and nextreg[0x{0x50 + addr // 0x2000:x}] == {40 + addr // 0x2000}"
    if section == "BANK_21":
        return f" and nextreg[0x{0x50 + addr // 0x2000:x}] == {42 + (addr - 0x4000) // 0x2000}"
    if section in ("BANK_22", "BANK_23"):
        base = 44 if section == "BANK_22" else 46
        return f" and nextreg[0x{0x50 + addr // 0x2000:x}] == {base + (addr - 0xc000) // 0x2000}"
    return ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="builddir60")
    ap.add_argument("--level", type=int, default=10)
    ap.add_argument("--seconds", type=int, default=60)
    ap.add_argument("--seed", type=lambda v: int(v, 0), default=0x1a1b)
    ap.add_argument("--fns", default="")
    ap.add_argument("--human", action="store_true", help="the left player left alone")
    ap.add_argument("--fill", type=int, default=0, help="the right board's bottom N rows kept full (game_load.py)")
    ap.add_argument("--over", type=float, default=0,
                    help="the ticks over this many K cycles (the music taken out): counted by both players' roles")
    ap.add_argument("--incl", default="", help="functions timed whole: entry to return (by their call sites)")
    a = ap.parse_args()
    build = os.path.abspath(a.build)
    syms = symbols(os.path.join(build, "cc_next.map"))
    end = LOAD + a.seconds * 60
    marks = [("G", "_GameTick"), ("U", "_UpdateScore"), ("O", "_UpdateOpponent"), ("S", "_DrawSprites"),
             ("V", "_video_frame"), ("I", "_music_isr"), ("D", "isr_done")]
    fns = [f for f in a.fns.split(",") if f]
    for f in fns:
        marks.append(("F" + f, "_" + f))
    incl = [f for f in a.incl.split(",") if f]
    rets = []  # (tag, address, guard): after each call to an --incl function
    for f in incl:
        marks.append(("E" + f, "_" + f))
        for addr, sect in call_sites(build, syms, "_" + f):
            rets.append(("R" + f, addr, sect))
    with tempfile.TemporaryDirectory() as tmp:
        script = os.path.join(tmp, "p.jds")
        seeds = "".join(f"  set mem[@_g_port_seed+{i}] = {(a.seed >> 8 * i) & 0xff}\n" for i in range(4))
        with open(script, "w") as f:
            f.write(f"on execute @_GameInit once do\n  set mem[@_g_start_level] = {a.level}\n"
                    f"  set mem[@_g_autoplay] = {0 if a.human else 1}\n{seeds}end\n" + fill_script(a.fill))
            for tag, sym in marks:
                if sym not in syms:
                    sys.exit(f"no {sym} in the map")
                extra = ' ${mem[@_role]} ${mem[@_role+1]}' if tag == "G" else ""
                f.write(f"on execute @{sym} when FRAME >= {LOAD} and FRAME < {end}{guard(sym, syms)} do\n"
                        f'  log "M {tag}{extra}"\nend\n')
            for tag, addr, sect in rets:
                f.write(f"on execute 0x{addr:04x} when FRAME >= {LOAD} and FRAME < {end}{guard_at(addr, sect)} do\n"
                        f'  log "M {tag}"\nend\n')
            f.write(f"on frame when FRAME >= {LOAD} and FRAME <= {end} do\n  log \"M frame\"\nend\n"
                    f"on frame when FRAME == {end + 1} do\n  exit 0\nend\n")
        out = subprocess.run(["perl", "-e", f"alarm {a.seconds * 6 + 300}; exec @ARGV", JNEXT, "--headless",
                              "--silent", "--load", os.path.join(build, "cc_next.nex"),
                              "--map", os.path.join(build, "cc_next.map"), "--script", script],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    ev = [(int(m.group(1)), m.group(2).split()) for m in re.finditer(r"C:(\d+)\] M (.*?) \[client", out)]
    if not ev:
        sys.exit("nothing logged:\n" + out[-2000:])
    # the interrupt's intervals (outermost), and a frame's length
    isr, depth, t0 = [], 0, 0
    frames = [c for c, w in ev if w[0] == "frame"]
    frame = (frames[-1] - frames[0]) / max(1, len(frames) - 1)
    for c, w in ev:
        if w[0] == "I":
            if depth == 0:
                t0 = c
            depth += 1
        elif w[0] == "D" and depth:
            depth -= 1
            if depth == 0:
                isr.append((t0, c))
    starts = [s for s, _ in isr]

    def busy(a_, b_):
        """cycles from a_ to b_, the interrupt's taken out"""
        import bisect
        t = b_ - a_
        i = max(0, bisect.bisect_left(starts, a_) - 1)
        while i < len(isr) and isr[i][0] < b_:
            s, e = isr[i]
            t -= max(0, min(e, b_) - max(s, a_))
            i += 1
        return t

    # the ticks: G ... U (p0) ... U (p1) ... O ... S ... V
    marks_only = [(c, w) for c, w in ev if w[0] not in ("I", "D", "frame")]
    groups = collections.defaultdict(lambda: collections.defaultdict(list))
    ticks = []
    fn_time = collections.defaultdict(list)
    for i, (c, w) in enumerate(marks_only):
        if w[0].startswith("F") and i + 1 < len(marks_only):
            fn_time[w[0][1:]].append(busy(c, marks_only[i + 1][0]))
        if w[0] != "G":
            continue
        roles = (int(w[1]), int(w[2]))
        seq = {}
        for c2, w2 in marks_only[i + 1:]:
            if w2[0] == "G":
                break
            if w2[0] == "U":
                seq.setdefault("U0" if "U0" not in seq else "U1", c2)
            elif w2[0] in "OSV" and w2[0] not in seq:
                seq[w2[0]] = c2
        if not all(k in seq for k in ("U0", "U1", "O", "S", "V")):
            continue
        t = dict(tick=busy(c, seq["V"]), p0=busy(seq["U0"], seq["U1"]), p1=busy(seq["U1"], seq["O"]),
                 draw=busy(seq["S"], seq["V"]))
        ticks.append((roles, t))
        for p in (0, 1):
            groups[ROLES[roles[p]]]["p"].append(t[f"p{p}"])
        groups["(all)"]["tick"].append(t["tick"])
        groups["(all)"]["draw"].append(t["draw"])

    # the --incl functions' calls, whole: entry to return (the outermost of a recursion), each in
    # the group of its player's role (by the tick's start, and which player's part it was in)
    incl_t = collections.defaultdict(lambda: collections.defaultdict(list))
    if incl:
        tick_role, part = None, None
        open_ = {}
        depth = collections.Counter()
        for c, w in marks_only:
            tag = w[0]
            if tag == "G":
                tick_role, part = (int(w[1]), int(w[2])), None
            elif tag == "U":
                part = 0 if part is None else 1
            elif tag in "OSV":
                part = None
            elif tag[0] == "E":
                f = tag[1:]
                if depth[f] == 0:
                    open_[f] = (c, tick_role[part] if tick_role and part is not None else -1)
                depth[f] += 1
            elif tag[0] == "R":
                f = tag[1:]
                if depth[f]:
                    depth[f] -= 1
                    if depth[f] == 0:
                        c0, role = open_.pop(f)
                        incl_t[f][ROLES[role] if role >= 0 else "(other)"].append(busy(c0, c))

    def stats(v):
        v = sorted(v)
        return v[len(v) // 2], v[len(v) * 9 // 10], v[-1]

    isr_frame = sum(e - s for s, e in isr) / max(1, len(frames) - 1)
    print(f"level {a.level}, {len(ticks)} ticks; a frame {frame / 1000:.0f}K cycles; the music's interrupt "
          f"{isr_frame / 1000:.0f}K a frame ({100 * isr_frame / frame:.0f}%)")
    print(f"{'':16} {'n':>6} {'median':>14} {'90%':>14} {'most':>14}   (K cycles, frames)")

    def row(name, v):
        m, n9, mx = stats(v)
        print(f"{name:16} {len(v):6} " + " ".join(f"{x / 1000:6.1f} {x / frame:5.2f}f  " for x in (m, n9, mx)))

    row("tick (all)", groups["(all)"]["tick"])
    row("draw (all)", groups["(all)"]["draw"])
    print("a player's part, by its role at the tick's start:")
    for name in ROLES:
        if groups[name]["p"]:
            row("  " + name, groups[name]["p"])
    if a.over:
        over = [(r, t) for r, t in ticks if t["tick"] > a.over * 1000]
        print(f"ticks over {a.over:.0f}K: {len(over)} of {len(ticks)}, by the players' roles "
              "(their parts' median, K cycles):")
        by = collections.defaultdict(list)
        for r, t in over:
            by[(ROLES[r[0]], ROLES[r[1]])].append(t)
        for k, v in sorted(by.items(), key=lambda kv: -len(kv[1])):
            med = lambda f: sorted(x[f] for x in v)[len(v) // 2] / 1000  # noqa: E731
            print(f"  {k[0]:>13} {k[1]:<13} {len(v):6}   p0 {med('p0'):6.1f}  p1 {med('p1'):6.1f}  "
                  f"draw {med('draw'):5.1f}  tick {med('tick'):6.1f}")
    if fn_time:
        print("functions (entry to the next marker):")
        for f in fns:
            if fn_time[f]:
                v = fn_time[f]
                m, n9, mx = stats(v)
                print(f"  {f:14} {len(v):6} calls, median {m / 1000:.1f}K, 90% {n9 / 1000:.1f}K, most {mx / 1000:.1f}K, "
                      f"total {sum(v) / 1000:.0f}K")



    if incl:
        print("whole calls (entry to return), by the role of the player whose part they were in:")
        for f in incl:
            for role, v in sorted(incl_t[f].items(), key=lambda kv: -sum(kv[1])):
                m, n9, mx = stats(v)
                print(f"  {f:18} {role:13} {len(v):6} calls, median {m / 1000:6.1f}K, 90% {n9 / 1000:6.1f}K, "
                      f"most {mx / 1000:7.1f}K, total {sum(v) / 1000:7.0f}K")


if __name__ == "__main__":
    main()
