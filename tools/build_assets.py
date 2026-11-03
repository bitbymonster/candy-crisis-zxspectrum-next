#!/usr/bin/env python3
"""Convert Candy Crisis's resources (a checkout's CandyCrisisResources/) for the Next.

Writes, into the output directory:
  pack.bin     the data pack, appended to the .nex after the game's banks (tools/nex_link.py)
               and read from the open file at run time (src/pack.h); the host build reads it
               as a file
  assets.h     each asset's offset in the pack, and the screen layout (notes/design.md)
  loading.scr  the loading screen for the .nex's own loader (a 512-byte palette, then 320x256
               pixels by columns)

Assets so far:
  * a level's screen: the backdrop at 320x240 (black bands of 8 lines above and below), with
    the boards', gray monitors', scores' and next windows' panels drawn in, in 256 of the
    Next's colours.  Stored as its Layer 2 palette (512 bytes: RRRGGGBB, 0000000B), then ten
    LZSA2 pieces, one per 8K page of 320x256 Layer 2 (32 columns of 256 bytes), each a 16-bit
    length then its bytes.
  * the blobs: one set of shapes (the red blob's, PICT_200's fourth row) for every colour,
    each frame 16x16 as four 4-bit tiles (32 bytes each); and a 16-colour palette for each of
    the seven colours, its shades matched by brightness to that colour's own art.

Usage: build_assets.py -o OUTDIR --res CandyCrisisResources [--lzsa PATH]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import next_image  # noqa: E402

LZSA_CANDIDATES = ["lzsa", os.path.expanduser("~/Developer/specnext/rockfall/dependencies/lzsa/lzsa")]

# ---- The screen layout (notes/design.md): 320x256; the tilemap scrolled so that tile row r
# is at line 8r + 4.  Rectangles are (x, y, w, h). ----
TILE_Y0 = 4
BOARD = [(8, 44, 96, 192), (216, 44, 96, 192)]   # 6x12 cells of 16
GRAY = [(8, 20, 96, 16), (216, 20, 96, 16)]      # the gray monitors, above the boards
SCORE = [(112, 20, 96, 16), (112, 44, 96, 16)]   # in the middle column
NEXT = [(128, 68, 24, 48), (168, 68, 24, 48)]
OPPONENT = (136, 132, 48, 48)
STAGE = (136, 196, 48, 16)

# the levels' pictures: backgroundID 1000, 1100 ... (level.c: picBoard + backgroundID)
LEVEL_IDS = [1000 + 100 * i for i in range(12)] + [2300]
BLOB_FRAMES = 28        # kNoSuction .. kFlashBrightBlob (main.h)
BLOB_COLOURS = 7        # kBlob .. kBlob7: the sheet's first seven rows
MASTER_ROW = 3          # the red blob's shapes, for every colour
TRANSPARENT = 0xE3      # Layer 2's transparent colour (NR 0x14): kept off


def lzsa2(data, lzsa):
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = os.path.join(tmp, "in"), os.path.join(tmp, "out")
        open(src, "wb").write(data)
        subprocess.run([lzsa, "-f2", "-r", "-c", src, dst], check=True, stdout=subprocess.DEVNULL)
        return open(dst, "rb").read()


def find_lzsa(given):
    for c in ([given] if given else LZSA_CANDIDATES):
        p = shutil.which(c) or (c if os.path.isfile(c) else None)
        if p:
            return p
    raise SystemExit("lzsa not found (https://github.com/emmanuel-marty/lzsa): give its path with --lzsa")


def load(res, name):
    for ext in (".png", ".jpg"):
        p = os.path.join(res, name + ext)
        if os.path.exists(p):
            return Image.open(p).convert("RGB")
    return None


def scaled(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def nine_pairs(pal):
    """512 colour indices (r << 6 | g << 3 | b) -> the Next's 2-byte palette entries."""
    out = bytearray()
    for c in pal:
        r, g, b = c >> 6, (c >> 3) & 7, c & 7
        out += bytes([(r << 5) | (g << 2) | (b >> 1), b & 1])
    return bytes(out)


def quantise(rgb, colours=256):
    """An RGB array (h, w, 3) -> (indices, palette as 512-colour indices), ordered-dithered
    (next_image.py's dither) against the true colours.  The Next has only 8 levels a
    component, so a photographic texture's colours are near few of the 512 (17 for the sand
    backdrop), and showing each pixel as its nearest posterises it into flat bands.  So the
    palette offers each of those colours' neighbours too (a level up or down in each
    component), letting the dither mix within a hue; if that is more than 256, the 256 the
    dither uses most.  Layer 2's transparent colour is never offered."""
    n512 = np.unique(next_image.nearest512(rgb.reshape(-1, 3)))
    cand = sorted({(r + dr) << 6 | (g + dg) << 3 | (b + db)
                   for c in n512 for r, g, b in [(c >> 6, (c >> 3) & 7, c & 7)]
                   for dr in (-1, 0, 1) for dg in (-1, 0, 1) for db in (-1, 0, 1)
                   if 0 <= r + dr < 8 and 0 <= g + dg < 8 and 0 <= b + db < 8})
    cand = np.array([c for c in cand if (c >> 1) != TRANSPARENT])
    lab = next_image.to_lab(rgb.astype(float))
    out, _ = next_image.dither(lab, cand, 0.25, True)
    if len(cand) > colours:
        u, n = np.unique(out, return_counts=True)
        cand = np.sort(cand[u[np.argsort(-n)[:colours]]])
        out, _ = next_image.dither(lab, cand, 0.25, True)
    return out.astype(np.uint8), list(cand) + [0] * (256 - len(cand))


def compose_screen(res, lid):
    """A level's screen as 320x256 RGB."""
    scr = Image.new("RGB", (320, 256))
    scr.paste(scaled(load(res, f"PICT_{lid + 1}"), 320, 240), (0, 8))
    boards = [load(res, f"PICT_{lid}"), load(res, f"PICT_{lid + 5}") or load(res, f"PICT_{lid}")]
    for p in range(2):
        b = boards[p]
        x, y, w, h = BOARD[p]
        scr.paste(scaled(b, w, h), (x, y))
        strip = scaled(b.crop((0, 0, 144, 24)), 96, 16)  # (the original's monitor and score: the board's top)
        scr.paste(strip, GRAY[p][:2])
        scr.paste(strip, SCORE[p][:2])
        x, y, w, h = NEXT[p]
        scr.paste(scaled(load(res, f"PICT_{lid + 2}"), w, h), (x, y))
    return np.asarray(scr)


def screen_asset(rgb, lzsa):
    idx, pal = quantise(rgb)
    cols = idx.T.copy()  # by columns: x * 256 + y
    out = bytearray(nine_pairs(pal))
    flat = cols.reshape(-1).tobytes()
    for page in range(10):
        piece = lzsa2(flat[page * 8192:(page + 1) * 8192], lzsa)
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out), idx, pal


def scale_blobs(res):
    """PICT_200 (and its mask, PICT_201) at 2/3: 16x16 blobs.  Returns (rgb, opaque) arrays
    of the scaled sheet."""
    img = np.asarray(load(res, "PICT_200")).astype(float)
    mask = (np.asarray(Image.open(os.path.join(res, "PICT_201.png"))) == 1).astype(float)

    def shrink(a):  # 3x3 -> 2x2, by area
        h, w = a.shape[:2]
        up = np.repeat(np.repeat(a, 2, 0), 2, 1)
        return up.reshape(h * 2 // 3, 3, w * 2 // 3, 3, *a.shape[2:]).mean((1, 3))

    cov = shrink(mask)
    rgb = shrink(img * mask[..., None]) / np.maximum(cov, 1e-6)[..., None]
    return rgb, cov >= 0.5


def kmeans(v, k, seed=1, iters=40):
    rng = np.random.default_rng(seed)
    c = v[rng.choice(len(v), k, replace=False)].copy()
    for _ in range(iters):
        lab = ((v[:, None] - c[None]) ** 2).sum(2).argmin(1)
        for i in range(k):
            if (lab == i).any():
                c[i] = v[lab == i].mean(0)
    return c, lab


def luma(rgb):
    return rgb @ np.array([0.299, 0.587, 0.114])


def blobs_asset(res):
    """The blob tiles (4 per frame, from the master row) and the seven colours' palettes.
    Returns (tile bytes, palette bytes: 7 x 16 entries, the shade picture for a check)."""
    rgb, op = scale_blobs(res)
    row = slice(MASTER_ROW * 16, MASTER_ROW * 16 + 16)
    m_rgb, m_op = rgb[row, :BLOB_FRAMES * 16], op[row, :BLOB_FRAMES * 16]
    shades, lab = kmeans(m_rgb[m_op], 15)
    order = np.argsort(luma(shades))  # shade 1 darkest .. 15 brightest
    rank = np.empty(15, int)
    rank[order] = np.arange(15)
    shades = shades[order]
    q = np.zeros(m_op.shape, np.uint8)
    q[m_op] = rank[lab] + 1

    # each colour's palette: the eyes and outlines (colours without much colour) as the master's;
    # the coloured shades from the same brightness rank among that colour's own pixels
    sat = shades.max(1) - shades.min(1)
    neutral = (sat < 40) | (shades.max(1) < 40)
    m_lumas = np.sort(luma(m_rgb[m_op & (q > 0)][~neutral[q[m_op & (q > 0)] - 1]]))
    pals = []
    for c in range(BLOB_COLOURS):
        crow = slice(c * 16, c * 16 + 16)
        cpx = rgb[crow, :BLOB_FRAMES * 16][op[crow, :BLOB_FRAMES * 16]]
        cs = cpx.max(1) - cpx.min(1)
        cpx = cpx[(cs >= 40) & (cpx.max(1) >= 40)]
        cpx = cpx[np.argsort(luma(cpx))]
        pal = [0]  # (pen 0: transparent)
        for s in range(15):
            if neutral[s]:
                col = shades[s]
            else:
                p = np.searchsorted(m_lumas, luma(shades[s])) / max(1, len(m_lumas))  # its rank
                i = int(p * (len(cpx) - 1))
                lo, hi = max(0, i - len(cpx) // 60), min(len(cpx), i + len(cpx) // 60 + 1)
                col = cpx[lo:hi].mean(0)
            pal.append(int(next_image.nearest512(np.array([col]))[0]))
        pals.append(pal)

    tiles = bytearray()
    for f in range(BLOB_FRAMES):
        for ty in range(2):
            for tx in range(2):
                t = q[ty * 8:ty * 8 + 8, f * 16 + tx * 8:f * 16 + tx * 8 + 8]
                for y in range(8):
                    for x in range(0, 8, 2):
                        tiles.append(int(t[y, x]) << 4 | int(t[y, x + 1]))
    pal_bytes = b"".join(nine_pairs(p) for p in pals)
    # a check picture: every frame in every colour, as the Next will show them
    check = np.zeros((16 * BLOB_COLOURS, BLOB_FRAMES * 16, 3), np.uint8)
    for c, p in enumerate(pals):
        rgb_p = next_image.NEXT_RGB[np.array(p)].astype(np.uint8)
        check[c * 16:c * 16 + 16] = np.where(q[..., None] > 0, rgb_p[q], 255)
    return bytes(tiles), pal_bytes, check


def loading_screen(res):
    scr = Image.new("RGB", (320, 256))
    scr.paste(scaled(load(res, "PICT_300"), 320, 240), (0, 8))
    idx, pal = quantise(np.asarray(scr))
    return nine_pairs(pal) + idx.T.copy().tobytes()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", dest="out", required=True)
    ap.add_argument("--res", required=True)
    ap.add_argument("--lzsa")
    ap.add_argument("--check", help="also write check pictures into this directory")
    a = ap.parse_args()
    lzsa = find_lzsa(a.lzsa)
    pack = bytearray()
    defs = []

    def add(name, data):
        defs.append(f"#define ASSET_{name} {len(pack)}UL /* {len(data)} bytes */")
        pack.extend(data)

    tiles, pals, check = blobs_asset(a.res)
    add("BLOB_TILES", tiles)
    add("BLOB_PALETTES", pals)
    defs.append(f"#define BLOB_TILES_SIZE {len(tiles)}")
    for i, lid in enumerate(LEVEL_IDS):
        data, idx, pal = screen_asset(compose_screen(a.res, lid), lzsa)
        add(f"SCREEN_{i}", data)
        if a.check:
            im = Image.fromarray(idx, "P")
            im.putpalette(next_image.NEXT_RGB[np.array(pal)].astype(np.uint8).reshape(-1).tolist())
            im.save(os.path.join(a.check, f"screen_{i:02d}.png"))
    if a.check:
        Image.fromarray(check).resize((check.shape[1] * 3, check.shape[0] * 3), Image.NEAREST).save(
            os.path.join(a.check, "blobs.png"))

    lay = ["/* The screen layout (tools/build_assets.py, notes/design.md): x, y, w, h */",
           f"#define TILE_Y0 {TILE_Y0} /* tile row r at line 8r + TILE_Y0 */"]
    for name, rects in (("BOARD", BOARD), ("GRAY", GRAY), ("SCORE", SCORE), ("NEXT", NEXT)):
        for p, (x, y, w, h) in enumerate(rects):
            lay.append(f"#define {name}{p}_X {x}\n#define {name}{p}_Y {y}")
    for name, (x, y, w, h) in (("OPPONENT", OPPONENT), ("STAGE", STAGE)):
        lay.append(f"#define {name}_X {x}\n#define {name}_Y {y}")
    with open(os.path.join(a.out, "assets.h"), "w") as f:
        f.write("/* Made by tools/build_assets.py: offsets in pack.bin */\n#ifndef ASSETS_H\n#define ASSETS_H\n")
        f.write("\n".join(defs + [f"#define LEVEL_SCREENS {len(LEVEL_IDS)}",
                                  f"#define PACK_SIZE {len(pack)}UL"] + lay) + "\n#endif\n")
    open(os.path.join(a.out, "pack.bin"), "wb").write(pack)
    open(os.path.join(a.out, "loading.scr"), "wb").write(loading_screen(a.res))
    print(f"pack.bin: {len(pack)} bytes")


if __name__ == "__main__":
    main()
