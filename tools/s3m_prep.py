#!/usr/bin/env python3
"""An S3M prepared for the game's loader (src/s3m/s3m_load.c): what the loader did to each byte
of a sample as it read it, and its scan of the patterns, done here, once.

The loader's far memory holds each sample 8-bit unsigned, the data after a loop's end dropped,
then SAMPLE_PAD bytes (the loop repeated, or a fade to silence); and song.used, the sample
channels with notes.  Here each sample is written as the loader would keep it (16-bit: its high
bytes; signed: flipped to unsigned; cut at its loop's end), its header's length, loop and flags as
the loader's checks leave them (its 16-bit flag cleared), its pointer to the new data, after the
rest of the file; and the header's two reserved bytes 0x36-0x37 "CC", the next two (0x38)
song.used.  The loader then reads each sample as it is and adds its pad (cheap, and 1K a sample
more to read if stored), and scans no pattern.

The song plays the same: tools/music_check.py compares the Next's playing with s3mplay_host's
of the original file.

And checked: the game's loader, compiled for the host (tools/s3m_load_dump.c), loads each song
and its prepared file to the same song_t and far memory, byte for byte.

Usage: tools/s3m_prep.py [--check] FILE.s3m|FILE.mod ... (the sizes; --check: and that)"""
import os
import struct
import sys

PCM_CHANNELS = 16
MAGIC = b"CC"


def _u16(d, o):
    return struct.unpack_from("<H", d, o)[0]


def _u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def _used(d, channel, start, data_len):
    """s3m_load.c s_scan_pattern over one pattern's data (and the 0 the loader puts after it)"""
    p, end, rows, skip, used = start, start + data_len, 0, 0, 0
    while rows < 64:
        dat = d[p] if p < end else 0
        if p > end:
            raise ValueError("a pattern of fewer than 64 rows: the loader reads past it")
        p += 1
        if skip:
            skip -= 1
            continue
        if not dat:
            rows += 1
            continue
        ch = channel[dat & 0x1f]
        if dat & 0x20 and ch < PCM_CHANNELS:
            used |= 1 << ch
        skip = (2 if dat & 0x20 else 0) + (1 if dat & 0x40 else 0) + (2 if dat & 0x80 else 0)
    return used


def prepare(data):
    d = bytearray(data)
    if d[0x2c:0x30] != b"SCRM":
        raise ValueError("not an S3M")
    ordnum, insnum, patnum = _u16(d, 0x20), _u16(d, 0x22), _u16(d, 0x24)
    ffv = _u16(d, 0x2a)
    channel = d[0x40:0x60]
    o = 0x60 + ordnum
    insoff = [_u16(d, o + 2 * i) << 4 for i in range(insnum)]
    o += 2 * insnum
    patoff = [_u16(d, o + 2 * i) << 4 for i in range(patnum)]
    o += 2 * patnum
    if d[0x35] == 252:
        o += 32
    keep = o  # (the end of what is not samples: the header, the instruments', the patterns)
    file_size = len(data)

    used = 0
    for off in patoff:
        if not off:
            continue
        n = _u16(d, off)
        keep = max(keep, off + max(n, 2))
        if n < 2:
            continue
        used |= _used(d, channel, off + 2, n - 2)

    images = []  # (the instrument's header's offset, its image)
    for off in insoff:
        keep = max(keep, off + 0x50)
        if d[off] != 1:
            continue
        memseg = ((d[off + 13] << 16) | _u16(d, off + 14)) << 4
        length, lbeg, lend = _u32(d, off + 16), _u32(d, off + 20), _u32(d, off + 24)
        flags = d[off + 31]
        # (s3m_load.c: st3play's checkins)
        if length == 0:
            flags &= 0xfe
        if length > 64000:
            length = 64000
        if lend == lbeg:
            flags &= 0xfe
        if lend < lbeg:
            lend = lbeg + 1
        if lbeg > length:
            lbeg = length
        if lend > length:
            lend = length
        if lend == lbeg:
            flags &= 0xfe
        if not memseg:  # (no data: not read, not played)
            struct.pack_into("<III", d, off + 16, length, lbeg, lend)
            d[off + 31] = flags
            continue
        # (s_read_sample: a length running past the end of the file clamped)
        bits16 = 1 if flags & 4 else 0
        nbytes = length << bits16
        if memseg + nbytes > file_size:
            nbytes = file_size - memseg if memseg < file_size else 0
            length = nbytes >> bits16
            lbeg, lend = min(lbeg, length), min(lend, length)
            if lend <= lbeg:
                flags &= 0xfe
        if bits16:
            s = bytearray(data[memseg + 1:memseg + 2 * length:2])
        else:
            s = bytearray(data[memseg:memseg + length])
        assert len(s) == length
        if ffv == 1:
            s = bytearray(b ^ 0x80 for b in s)
        img = s[:lend] if flags & 1 else s  # (the loader's pad after it)
        struct.pack_into("<III", d, off + 16, length, lbeg, lend)
        d[off + 31] = flags & ~4
        images.append((off, img))

    out = d[:keep]
    for off, img in images:
        out += bytes(-len(out) % 16)
        seg = len(out) >> 4
        out[off + 13] = seg >> 16
        struct.pack_into("<H", out, off + 14, seg & 0xffff)
        out += img
    out[0x36:0x38] = MAGIC
    struct.pack_into("<H", out, 0x38, used)
    return bytes(out)


if __name__ == "__main__":
    import subprocess
    import tempfile
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, here)
    import mod2s3m
    args = sys.argv[1:]
    check = "--check" in args
    args = [x for x in args if x != "--check"]
    tmp = tempfile.mkdtemp()
    if check:
        dump = os.path.join(tmp, "dump")
        src = os.path.join(here, "..", "src")
        subprocess.run(["cc", "-O1", "-w", "-I", os.path.join(src, "s3m"), "-I", src, "-o", dump,
                        os.path.join(here, "s3m_load_dump.c")], check=True)
    bad = 0
    for path in args:
        raw = open(path, "rb").read()
        if path.lower().endswith(".mod"):
            raw = mod2s3m.convert(raw)
        prep = prepare(raw)
        line = f"{os.path.basename(path)}: {len(raw)} -> {len(prep)} bytes, used {_u16(prep, 0x38):04x}"
        if check:
            imgs = []
            for tag, data in (("orig", raw), ("prep", prep)):
                f = os.path.join(tmp, tag)
                open(f, "wb").write(data)
                subprocess.run([dump, f, f + ".img"], check=True)
                imgs.append(open(f + ".img", "rb").read())
            same = imgs[0] == imgs[1]
            bad += not same
            line += ", loaded the same" if same else ", LOADED DIFFERENTLY"
        print(line)
    sys.exit(1 if bad else 0)
