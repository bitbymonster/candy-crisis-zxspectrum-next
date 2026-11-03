#!/usr/bin/env python3
"""Convert a Protracker MOD (4 channels, "M.K.") to an S3M, so that one replayer - s3mplay's,
which plays as ST3 - plays all of Candy Crisis's music.

What changes between the two, and how it is kept:
  * Notes: Protracker's periods to ST3's notes, Protracker's C-2 (period 428) being ST3's C-4;
    each sample's finetune as its C2Spd, as the original game's replayer (ibxm) plays MODs: at
    a PAL Amiga's 8287Hz (ST3's convention is an NTSC one's 8363Hz: 0.9% higher), with each step
    of finetune an eighth of a semitone exactly (ST3's own table rounds them; checked:
    tools/ibxm_compare.c).
  * Channels: Protracker's L R R L, as ST3's left 1, right 1, right 2, left 2.
  * Samples: copied as they are (signed: the header says so, ffi 1); loops from their words.
  * Effects, to ST3's letters, played as ibxm plays the MOD (which is not quite as Protracker
    does).  Its MOD loader drops 0xx, 1xx, 2xx and Axy with a zero parameter, as Protracker does
    nothing for them, makes 500 and 600 a tone portamento and a vibrato alone, and drops 8xx (in a
    4-channel MOD).  The rest keep a memory each (as FastTracker 2's) - 3xx, 4xy's speed and depth
    each, the volume slide (A, 5 and 6 share it), 7xy's speed and depth, 9xx, E1x, E2x, EAx, EBx -
    recalled by a zero parameter; ST3 shares one memory between most of its effects.  So every
    effect is written with its value, the remembered one for a zero, and left out when there is
    none yet.  ibxm's volume slide applies both halves (up less down) unless one is F (a fine
    slide, in a MOD too), and its portamentos' parameters from E0 are extra fine and fine (in a
    MOD too): both as ST3's.  5xy and 6xy go as L and K, or as G and H when there is no slide.
    Cxx goes in the volume column.  Fxx below 0x20 is the speed (A), from 0x20 the tempo (T).
    E3x-EEx as the corresponding S commands; E0x and EFx are left out (the Amiga's filter; invert
    loop).  (Checked with tools/ibxm_compare.c: ibxm plays each MOD and its S3M alike, tick by
    tick, but for a few portamentos within 0.6%, slid in period units which differ a little
    between the two.)
  * The header: speed 6, tempo 125, global volume 64, master volume 0xB8 (stereo, at 56: in
    s3mplay the five MODs are then as loud, against ibxm's playing them, as the game's own S3Ms
    are against ibxm's playing those - at 0xB0, most of the S3Ms' master volume, 1.4dB quieter), the Amiga limits flag (Protracker's note range), and saved as by ST3.01:
    st3play (so s3mplay) takes a file claiming ST3.20 with no GUS positions in its samples for
    another tracker's, and plays it as on a GUS, where the game's own S3Ms play as on an SB Pro.

Usage: mod2s3m.py IN.mod OUT.s3m"""
import math
import struct
import sys

# Protracker's periods at finetune 0, C-1 to B-3
PT_PERIODS = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
              428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
              214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]
# finetune 0-15 (0-7, then -8 to -1) as C2Spd, as ibxm plays them
FINETUNE_C2SPD = [round(8287 * 2 ** ((f - 16 if f > 7 else f) / 96)) for f in range(16)]
CHANNELS = [0, 8, 9, 1]  # (ST3: 0-7 left, 8-15 right)


def note_of(period):
    """A period -> ST3's note byte (octave << 4 | semitone), C-1 being ST3's octave 3."""
    if period in PT_PERIODS:
        i = PT_PERIODS.index(period)
    else:
        i = round(12 * math.log2(856 / period))
    i += 36  # (C-1 is ST3's C-3)
    return (i // 12) << 4 | (i % 12)


def convert(mod):
    title = mod[:20].rstrip(b"\0")
    samples = []
    for i in range(31):
        o = 20 + i * 30
        name = mod[o:o + 22].rstrip(b"\0")
        length, finetune, volume, lstart, llen = struct.unpack_from(">HBBHH", mod, o + 22)
        samples.append(dict(name=name, length=length * 2, finetune=finetune & 15,
                            volume=min(volume, 64), lstart=lstart * 2, llen=llen * 2))
    songlen = mod[950]
    orders = list(mod[952:952 + 128])
    assert mod[1080:1084] in (b"M.K.", b"M!K!", b"4CHN", b"FLT4"), "not a 4-channel MOD"
    npat = max(orders) + 1
    pat_data = mod[1084:1084 + npat * 1024]
    data_at = 1084 + npat * 1024
    for s in samples:
        s["data"] = mod[data_at:data_at + s["length"]]
        data_at += s["length"]

    # the patterns, with each channel's effect memories
    mem = [dict(porta=0, vspd=0, vdep=0, tspd=0, tdep=0, offset=0, vslide=0,
                fup=0, fdown=0, fvup=0, fvdown=0) for _ in range(4)]
    patterns = []

    def remember(m, key, par):
        if par:
            m[key] = par
        return m[key]

    def vslide(v):
        """ibxm's volume slide parameter -> ST3's D info, or None"""
        up, down = v >> 4, v & 15
        if (down == 15 and up) or (up == 15 and down):
            return v  # (fine: the same in ST3)
        net = up - down
        return net << 4 if net > 0 else -net if net < 0 else None

    # (memories carried in the order the song plays the patterns; a pattern used twice is
    # converted on its first use, which is how the song meets it first)
    done = {}
    for p in orders[:songlen] + list(range(npat)):
        if p in done:
            continue
        rows = []
        for r in range(64):
            cells = []
            for c in range(4):
                b = pat_data[p * 1024 + r * 16 + c * 4:p * 1024 + r * 16 + c * 4 + 4]
                ins = (b[0] & 0xf0) | (b[2] >> 4)
                period = (b[0] & 0x0f) << 8 | b[1]
                eff, par = b[2] & 0x0f, b[3]
                note = note_of(period) if period else None
                vol = None
                cmd = None  # (letter number: A=1..., info)
                m = mem[c]
                x, y = par >> 4, par & 15

                def put(letter, info):
                    return (ord(letter) - 64, info) if info else None
                if eff == 0x0:
                    if par:
                        cmd = put("J", par)
                elif eff == 0x1:
                    cmd = put("F", par)
                elif eff == 0x2:
                    cmd = put("E", par)
                elif eff == 0x3:
                    cmd = put("G", remember(m, "porta", par))
                elif eff == 0x4:
                    if x:
                        m["vspd"] = x
                    if y:
                        m["vdep"] = y
                    cmd = put("H", m["vspd"] << 4 | m["vdep"])
                elif eff in (0x5, 0x6):
                    d = vslide(remember(m, "vslide", par)) if par else None
                    if d is not None:
                        cmd = (ord("L" if eff == 5 else "K") - 64, d)
                    else:  # (the portamento or vibrato alone)
                        cmd = put("G", m["porta"]) if eff == 5 else put("H", m["vspd"] << 4 | m["vdep"])
                elif eff == 0x7:
                    if x:
                        m["tspd"] = x
                    if y:
                        m["tdep"] = y
                    cmd = put("R", m["tspd"] << 4 | m["tdep"])
                elif eff == 0x8:
                    cmd = None  # (ibxm ignores it in a 4-channel MOD)
                elif eff == 0x9:
                    cmd = put("O", remember(m, "offset", par))
                elif eff == 0xa:
                    d = vslide(remember(m, "vslide", par)) if par else None
                    if d is not None:
                        cmd = (ord("D") - 64, d)
                elif eff == 0xb:
                    cmd = (ord("B") - 64, par)
                elif eff == 0xc:
                    vol = min(par, 64)
                elif eff == 0xd:
                    cmd = (ord("C") - 64, par)
                elif eff == 0xe:
                    if x == 1:
                        f = remember(m, "fup", y)
                        cmd = put("F", f and 0xf0 | f)
                    elif x == 2:
                        f = remember(m, "fdown", y)
                        cmd = put("E", f and 0xf0 | f)
                    elif x == 3:
                        cmd = (ord("S") - 64, 0x10 | y)
                    elif x == 4:
                        cmd = (ord("S") - 64, 0x30 | y)
                    elif x == 5:
                        cmd = (ord("S") - 64, 0x20 | y)
                    elif x == 6:
                        cmd = (ord("S") - 64, 0xb0 | y)
                    elif x == 7:
                        cmd = (ord("S") - 64, 0x40 | y)
                    elif x == 8:
                        cmd = (ord("S") - 64, 0x80 | y)
                    elif x == 9 and y:
                        cmd = (ord("Q") - 64, y)
                    elif x == 0xa:
                        f = remember(m, "fvup", y)
                        cmd = put("D", f and f << 4 | 0x0f)
                    elif x == 0xb:
                        f = remember(m, "fvdown", y)
                        cmd = put("D", f and 0xf0 | f)
                    elif x == 0xc:
                        cmd = (ord("S") - 64, 0xc0 | y)
                    elif x == 0xd:
                        cmd = (ord("S") - 64, 0xd0 | y)
                    elif x == 0xe:
                        cmd = (ord("S") - 64, 0xe0 | y)
                elif eff == 0xf:
                    if par == 0:
                        cmd = None
                    elif par < 0x20:
                        cmd = (ord("A") - 64, par)
                    else:
                        cmd = (ord("T") - 64, par)
                cells.append((note, ins, vol, cmd))
            rows.append(cells)
        done[p] = rows
    for p in range(npat):
        packed = bytearray()
        for cells in done[p]:
            for c, (note, ins, vol, cmd) in enumerate(cells):
                what = c
                body = bytearray()
                if note is not None or ins:
                    what |= 0x20
                    body += bytes([note if note is not None else 255, ins])
                if vol is not None:
                    what |= 0x40
                    body.append(vol)
                if cmd:
                    what |= 0x80
                    body += bytes(cmd)
                if what & 0xe0:
                    packed += bytes([what]) + body
            packed.append(0)
        patterns.append(bytes(struct.pack("<H", len(packed) + 2) + packed))

    # the file: header, orders, parapointers, instruments, patterns, samples (16-byte aligned)
    ords = [o for o in orders[:songlen]] + [255]
    if len(ords) % 2:
        ords.append(255)
    head = bytearray(0x60)
    head[0:len(title[:27])] = title[:27]
    head[0x1c] = 0x1a
    head[0x1d] = 16
    struct.pack_into("<HHHHHH", head, 0x20, len(ords), 31, npat, 0x10, 0x1301, 1)
    head[0x2c:0x30] = b"SCRM"
    head[0x30:0x36] = bytes([64, 6, 125, 0xb8, 0, 0])
    head[0x40:0x60] = bytes(CHANNELS + [255] * 28)
    out = bytearray(head) + bytes(ords)
    ins_ptr_at = len(out)
    out += bytes(31 * 2)
    pat_ptr_at = len(out)
    out += bytes(npat * 2)

    def align():
        while len(out) % 16:
            out.append(0)

    ins_at = []
    for s in samples:
        align()
        ins_at.append(len(out))
        out += bytes(80)
    pat_at = []
    for pt in patterns:
        align()
        pat_at.append(len(out))
        out += pt
    for i, s in enumerate(samples):
        align()
        o = ins_at[i]
        rec = bytearray(80)
        rec[0] = 1 if s["length"] else 0
        seg = len(out) >> 4
        rec[0x0d] = seg >> 16
        struct.pack_into("<H", rec, 0x0e, seg & 0xffff)
        loop = s["llen"] > 2
        lend = min(s["lstart"] + s["llen"], s["length"])
        struct.pack_into("<III", rec, 0x10, s["length"], s["lstart"] if loop else 0, lend if loop else 0)
        rec[0x1c] = s["volume"]
        rec[0x1f] = 1 if loop else 0
        struct.pack_into("<I", rec, 0x20, FINETUNE_C2SPD[s["finetune"]])  # (an empty one's too)
        rec[0x30:0x30 + len(s["name"][:27])] = s["name"][:27]
        rec[0x4c:0x50] = b"SCRS"
        out[o:o + 80] = rec
        out += s["data"]
    for i, a in enumerate(ins_at):
        struct.pack_into("<H", out, ins_ptr_at + i * 2, a >> 4)
    for i, a in enumerate(pat_at):
        struct.pack_into("<H", out, pat_ptr_at + i * 2, a >> 4)
    return bytes(out)


if __name__ == "__main__":
    open(sys.argv[2], "wb").write(convert(open(sys.argv[1], "rb").read()))
