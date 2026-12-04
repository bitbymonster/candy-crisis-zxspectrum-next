#!/usr/bin/env python3
"""Convert Candy Crisis's resources (a checkout's CandyCrisisResources/) for the Next.

Writes, into the output directory:
  pack.bin     the data pack, appended to the .nex after the game's banks (tools/nex_link.py)
               and read from the open file at run time (src/pack.h); the host build reads it
               as a file
  assets.h     each asset's offset in the pack, and the screen layout (notes/design.md)
  sfx_data.h   the sound effects for the AY (tools/sfx_ay.py), for src/sfx_engine.c
  loading.scr  the .nex's loading screen (a 512-byte palette, then 256x192 pixels by rows: the
               centre of the title picture; tools/nex_link.py)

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
import glob
import os
import shutil
import subprocess
import sys
import tempfile
import zlib

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import next_image  # noqa: E402
import mod2s3m  # noqa: E402
import s3m_prep  # noqa: E402
import sfx_ay  # noqa: E402

LZSA_CANDIDATES = ["lzsa", os.path.expanduser("~/Developer/specnext/rockfall/dependencies/lzsa/lzsa")]

# ---- The screen layout (notes/design.md): 320x256; the tilemap scrolled so that tile row r
# is at line 8r + 4.  Rectangles are (x, y, w, h). ----
TILE_Y0 = 4
BOARD = [(8, 44, 96, 192), (216, 44, 96, 192)]   # 6x12 cells of 16
GRAY = [(8, 20, 96, 16), (216, 20, 96, 16)]      # the gray monitors, above the boards
SCORE = [(112, 20, 96, 16), (112, 220, 96, 16)]  # in the middle column: the left's at the top, the right's at the bottom
NEXT = [(128, 44, 24, 48), (168, 44, 24, 48)]     # (level with the boards' tops: the sprites' clip window's)
OPPONENT = (136, 132, 48, 48)
STAGE = (136, 196, 48, 16)
# The one-player layout (the original's level.c InitGame: the board in the middle, its next
# window, the opponent and the stage to its left): the gray monitor above the board, the score
# at the left, level with the board's foot
BOARD_1P = (112, 44, 96, 192)
GRAY_1P = (112, 20, 96, 16)
SCORE_1P = (8, 220, 96, 16)
NEXT_1P = (44, 44, 24, 48)
OPPONENT_1P = (32, 132, 48, 48)
STAGE_1P = (32, 196, 48, 16)
# Each layout's places for (board, strip at the gray monitor, strip at the score, next window)
# a player, and the opponent's (src/layout.h has the same, for the code)
LAYOUTS = [
    {"players": [(BOARD[p], GRAY[p], SCORE[p], NEXT[p]) for p in range(2)], "opp": OPPONENT, "stage": STAGE},
    {"players": [(BOARD_1P, GRAY_1P, SCORE_1P, NEXT_1P)], "opp": OPPONENT_1P, "stage": STAGE_1P},
]

# the levels' pictures: backgroundID 1000, 1100 ... (level.c: picBoard + backgroundID)
# The pack's base: the part in the .nex, which GetIt must be able to download (about 1.7MB; the
# code and loader are the other 270K or so, so a base of 1.4MB makes a .nex of about 1.66MB).
# Always in it: the shared pictures, the title's song (13), the tutorial's screen (12) and song
# (0, level 1's too); then levels 1, 2, ... while they fit.  The rest, and the ending, is candy.dat.
DEMO_LIMIT = 1_405_000
DATA_HEADER = 16
DATA_VERSION = 1  # (candy.dat's format: bump when the code reads it differently)
BASE_ALWAYS = {"TILES", "PALETTES", "SPRITES", "BLAST", "BALLOON", "SCREEN_MENU", "SCREEN_GAMEOVER",
               "SFX_AY", "SFX_PCM", "SONG_13", "SONG_0", "SCREEN_12", "SCREEN_QR"}
SONGS = 15  # (the original's music.c k_songs + 1: ChooseMusic(0-14))
LEVEL_IDS = [1000 + 100 * i for i in range(12)] + [2300]
OPP_FRAMES = 15         # the opponent's faces: kOppFrames (5) for each of 3 moods (opponent.c)
OPP_PIECE = 3           # frames to a compressed piece (and to an 8K page on the Next)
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


def quantise_classes(rgb, cls, sizes):
    """As quantise, each class k of pixels (cls == k) in a palette range of its own, sizes[k]
    colours, the ranges one after another: (indices, palette of sum(sizes))"""
    lab = next_image.to_lab(rgb.astype(float))
    idx = np.zeros(cls.shape, np.int64)
    pal, base = [], 0
    for k, n in enumerate(sizes):
        if not n:
            continue
        sel = cls == k
        if not sel.any():
            pal += [0] * n
            base += n
            continue
        n512 = np.unique(next_image.nearest512(rgb[sel].reshape(-1, 3)))
        cand = sorted({(r + dr) << 6 | (g + dg) << 3 | (b + db)
                       for c in n512 for r, g, b in [(c >> 6, (c >> 3) & 7, c & 7)]
                       for dr in (-1, 0, 1) for dg in (-1, 0, 1) for db in (-1, 0, 1)
                       if 0 <= r + dr < 8 and 0 <= g + dg < 8 and 0 <= b + db < 8})
        cand = np.array([c for c in cand if (c >> 1) != TRANSPARENT])
        out, _ = next_image.dither(lab, cand, 0.25, True)
        if len(cand) > n:
            u, cnt = np.unique(out[sel], return_counts=True)
            cand = np.sort(cand[u[np.argsort(-cnt)[:n]]])
            out, _ = next_image.dither(lab, cand, 0.25, True)
        idx[sel] = out[sel] + base
        pal += list(cand) + [0] * (n - len(cand))
        base += n
    return idx.astype(np.uint8), pal


def opponent_frames(res, lid):
    """The level's opponent (PICT_5000 + its type: opponent.c LoadOpponent), each of its faces
    cut out by its outline (PICT_5100's first row: the original draws them as a square of its
    own backdrop) and shrunk to OPPONENT's size, over the screen's patch: a list of OPP_FRAMES
    (colour, coverage, glows: each glow's area, PICT_5100's next rows, as booleans).  And how
    many glows it has (each row with an area in any face)."""
    n = (lid - 1000) // 100
    face, mask = load(res, f"PICT_{5000 + n}"), Image.open(os.path.join(res, f"PICT_{5100 + n}.png"))
    _, _, w, h = OPPONENT
    rgb = np.asarray(face).astype(float)
    m = np.asarray(mask)
    a = (m[:64] == 1).astype(float)
    glows = [(m[64 * (g + 1):64 * (g + 2)] == 1).astype(float) for g in range(2)]
    nglows = sum(1 for g in glows if g.any())
    frames = []
    for f in range(OPP_FRAMES):
        fa = a[:, f * 64:f * 64 + 64]
        fc = rgb[:, f * 64:f * 64 + 64] * fa[..., None]
        cov = np.asarray(Image.fromarray(fa.astype(np.float32)).resize((w, h), Image.BOX)).astype(float)
        col = np.stack([np.asarray(Image.fromarray(fc[..., k].astype(np.float32)).resize((w, h), Image.LANCZOS))
                        for k in range(3)], 2)
        areas = [np.asarray(Image.fromarray(g[:, f * 64:f * 64 + 64].astype(np.float32)).resize((w, h), Image.BOX)) > 0.5
                 for g in glows[:nglows]]
        frames.append((np.clip(col / np.maximum(cov, 1e-6)[..., None], 0, 255), np.clip(cov, 0, 1), areas))
    return frames, nglows


def select_board(res, lid):
    """The board's picture while the players choose their difficulty (level.c InitDifficulty:
    picSelectDifficulty + backgroundID, the same for both boards), with the digits 1-4 the
    original then draws on it (DrawCharacter, score.c's font PICT_203 through its mask PICT_204,
    each 16x32 in the rect of cell (count, 5) less 4 at each side and plus 4 above and below: in
    the picture, row 0 of the grid not on it, 24 * count + 4, 92), at the board's size; None if
    the level has no such picture (2300)"""
    pic = load(res, f"PICT_{lid + 4}")
    if pic is None:
        return None
    a = np.asarray(pic).astype(float).copy()
    digits = np.asarray(load(res, "PICT_203")).astype(float)
    dm = Image.open(os.path.join(res, "PICT_204.png"))
    black = 0 if sum(dm.getpalette()[:3]) == 0 else 1
    mask = (np.asarray(dm) == black)[..., None]
    for count in range(1, 5):
        i = SELECT_DIGIT0 + count - 1
        x, y = 24 * count + 4, 92
        a[y:y + 32, x:x + 16] = np.where(mask[:, i * 16:i * 16 + 16], digits[:, i * 16:i * 16 + 16], a[y:y + 32, x:x + 16])
    _, _, w, h = BOARD[0]
    return np.asarray(scaled(Image.fromarray(a.astype(np.uint8)), w, h)).astype(float)


SELECT_DIGIT0 = 28  # (score.c characterList: '1')
SELECT_PIECE = 32   # (the select board's columns to a compressed piece: 32 x 192 bytes)


def level_parts(res, lid):
    """A level's pictures at the Next's size, as RGB arrays: the backdrop as a screen (320x256,
    black bands of 8 lines above and below), each board's picture (the original's: the left one's
    for the right board where there is no right one), each board's strip (the gray monitor's and
    the score's panel: the board's top, as the original draws them) and the next window's"""
    back = Image.new("RGB", (320, 256))
    back.paste(scaled(load(res, f"PICT_{lid + 1}"), 320, 240), (0, 8))
    boards = [load(res, f"PICT_{lid}"), load(res, f"PICT_{lid + 5}") or load(res, f"PICT_{lid}")]
    _, _, w, h = BOARD[0]
    board = [np.asarray(scaled(b, w, h)).astype(float) for b in boards]
    strip = [np.asarray(scaled(b.crop((0, 0, 144, 24)), 96, 16)).astype(float) for b in boards]
    _, _, w, h = NEXT[0]
    nxt = np.asarray(scaled(load(res, f"PICT_{lid + 2}"), w, h)).astype(float)
    return np.asarray(back).astype(float), board, strip, nxt


def put(scr, a, rect):
    x, y = rect[:2]
    scr[y:y + a.shape[0], x:x + a.shape[1]] = a


def compose_screen(res, lid):
    """A level's screens, both layouts (LAYOUTS), as RGB, one above the other (each 320x256),
    then below them the opponent's faces over each screen's patch there, 6 to a row (OPP_FRAMES x
    OPPONENT's size, one layout's then the other's), then its select board (select_board), if any,
    at the left: all in one, so that they have one palette.  Also returns the backdrop alone."""
    back, board, strip, nxt = level_parts(res, lid)
    _, _, w, h = OPPONENT
    rows = (OPP_FRAMES + 5) // 6
    sel = select_board(res, lid)
    out = np.zeros((512 + 2 * rows * h + (0 if sel is None else BOARD[0][3]), 320, 3))
    cls = np.zeros(out.shape[:2], np.uint8)  # (FACE_CLASSES: 0 the rest, 1 the face, 2 + g glow g)
    frames, nglows = opponent_frames(res, lid)
    for one, lay in enumerate(LAYOUTS):
        scr = back.copy()
        for p, (b, g, s, n) in enumerate(lay["players"]):
            put(scr, board[p], b)
            put(scr, strip[p], g)
            put(scr, strip[p], s)
            put(scr, nxt, n)
        x, y = lay["opp"][:2]
        under = scr[y:y + h, x:x + w].copy()
        top = 512 + one * rows * h
        for f, (col, cov, areas) in enumerate(frames):
            face = col * cov[..., None] + under * (1 - cov[..., None])
            c = np.where(cov > FACE_COVER, 1, 0).astype(np.uint8)
            for g, area in enumerate(areas):
                c[area & (c == 1)] = 2 + g
            out[top + f // 6 * h:top + f // 6 * h + h, f % 6 * w:f % 6 * w + w] = face
            cls[top + f // 6 * h:top + f // 6 * h + h, f % 6 * w:f % 6 * w + w] = c
            if f == 0:
                scr[y:y + h, x:x + w] = face  # (the screen shows the first)
                cls[one * 256 + y:one * 256 + y + h, x:x + w] = c
        out[one * 256:one * 256 + 256] = scr
    if sel is not None:
        out[512 + 2 * rows * h:, :BOARD[0][2]] = sel
    return (np.clip(out + 0.5, 0, 255).astype(np.uint8), np.clip(back + 0.5, 0, 255).astype(np.uint8),
            cls, nglows)


# The opponent's glows and its panic (the original's opponent.c UpdateOpponent: areas of the face
# tinted towards a colour, pulsing; the whole face towards yellow): the face's pixels in palette
# entries of their own, from FACE_PAL0 (src/glow.c recolours them), in ranges: the face, then each
# glow's area - FACE_SIZES[the glows].  The rest of the screen has the entries before.
FACE_PAL0 = 192
FACE_SIZES = {0: (64,), 1: (44, 20), 2: (36, 14, 14)}
FACE_COVER = 0.25  # (a face's pixel: more of it the face's than this)


SCREEN_VERSION = 6  # (bump when the screens' conversion changes: the cache below is keyed by it)

def cached(cache, key, make):
    """make()'s bytes, kept in the directory cache under key (a digest), made again when the key
    changes"""
    import hashlib
    import pickle
    os.makedirs(cache, exist_ok=True)
    path = os.path.join(cache, hashlib.sha1(key).hexdigest())
    if os.path.exists(path):
        return pickle.load(open(path, "rb"))
    value = make()
    pickle.dump(value, open(path, "wb"))
    return value


def screen_key(res, lid):
    """What a level's screen is made from: its pictures and SCREEN_VERSION (and the tutorial's,
    the balloon's greys)"""
    key = f"{SCREEN_VERSION} {lid}".encode() + (repr(BALLOON_GREYS).encode() if lid == TUTORIAL_ID else b"")
    opp = (lid - 1000) // 100
    for n in (lid, lid + 1, lid + 2, lid + 4, lid + 5, 5000 + opp, 5100 + opp, 203, 204):
        for ext in (".png", ".jpg"):
            path = os.path.join(res, f"PICT_{n}{ext}")
            if os.path.exists(path):
                key += open(path, "rb").read()
    return key


# A level's screen, from its parts (src/video_load_next.c video_load_screen): the palette (512
# bytes); the parts' offsets from the asset's start (PARTS, 4 bytes each: the boards', the strips',
# the next window's, then the opponent's faces for each layout); the backdrop, Layer 2's ten 8K
# pages, each compressed (a length, 2 bytes, then the LZSA2 data), by columns (x * 256 + y); then
# the parts, each by columns in pieces of so many columns (BOARD_PIECE, STRIP_PIECE, NEXT_PIECE),
# each compressed (a length, then the LZSA2 data, under 8K); the faces OPP_PIECE to a compressed
# piece, each by columns.  The palette is chosen for both layouts' screens as shown (with their
# faces, and the select board), and each part cut from them: the dither is a 4x4 pattern by
# position, and every part is at a multiple of 4 in both, so it is the same wherever it is.  The
# backdrop is dithered with that palette (all of it, though some is never seen).
PARTS = 7  # (board 0, board 1, strip 0, strip 1, next, faces 2P, faces 1P)
BOARD_PIECE = 32
STRIP_PIECE = 96
NEXT_PIECE = 24


# The tutorial's balloon (src/balloon.c, src/game/tutorial.c): the original's balloon font
# (PICT_253, font.c's letter map) at two thirds (half was hard to read), its ink levels 0-3
# (paper to ink: blended with the balloon's white), drawn into the tutorial's screen, whose
# palette has the four greys exactly (quantised with grey_swatch).  The asset: the four greys'
# palette indices; each code 0-127's width in the original's pixels (0: not in the font, as the
# original's); each one's offset in the data after the table; then each glyph by columns, (2w +
# 2) / 3 of them, of BALLOON_ROWS rows, 2 bits a pixel (the first row the top two bits of a
# column's first byte), 4 bytes a column.
TUTORIAL_ID = 2300           # (LEVEL_IDS: the tutorial level's, kTutorialLevel's picture)
BALLOON_GREYS = (7, 5, 2, 0)  # (each component's 3-bit level: paper, then ink by thirds)
BALLOON_ROWS = 16             # (the original's 24 at two thirds: its 25th, the last, the letters' marks)
BALLOON_INK = 1.6             # (the strokes thin when shrunk: darkened)
BALLOON_LETTERS = ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()-=_+;:,./<>? "
                   "\x01\x02'\"")
BALLOON_RIGHT, BALLOON_BOTTOM = 110, 128  # (Layer 2: its right and its tail's bottom, left of the
                                          # board in the one-player layout, above the opponent)


def grey_swatch():
    rgb = next_image.NEXT_RGB[[(v << 6) | (v << 3) | v for v in BALLOON_GREYS]]
    return np.repeat(np.repeat(rgb[:, None, :], 16, 0), 320, 1).astype(np.uint8)


def balloon_asset(res, pal):
    im = np.asarray(Image.open(os.path.join(res, "PICT_253.png")).convert("L")).astype(int)
    h, w = im.shape
    last = im[h - 1]
    a = 0
    while last[a] == 255:
        a += 1
    skip, glyphs = a, {}
    for c in BALLOON_LETTERS:  # (font.c LoadFont)
        while last[a] != 255:
            a += 1
        start = a
        across = a + skip // 2
        while a < w and last[a] == 255:
            a += 1
        glyphs[ord(c)] = (across, a - start - skip)
    greys = []
    for v in BALLOON_GREYS:
        c = (v << 6) | (v << 3) | v
        assert c in pal, f"the tutorial's palette lacks grey {v}"
        greys.append(pal.index(c))
    ink = (255 - im[:2 * BALLOON_ROWS]) / 255.0
    widths, offsets, data = bytearray(128), bytearray(), bytearray()
    for code in range(128):
        offsets += len(data).to_bytes(2, "little")
        if code not in glyphs:
            continue
        x, wd = glyphs[code]
        widths[code] = wd
        cols = (2 * wd + 2) // 3  # (balloon.c's)
        g = Image.fromarray(ink[:, x:x + wd].astype(np.float32)).resize((cols, BALLOON_ROWS), Image.BOX)
        q = np.round(np.clip(np.asarray(g) * BALLOON_INK, 0, 1) * 3).astype(int)
        for col in q.T:
            bits = 0
            for v in col:
                bits = bits << 2 | int(v)
            data += bits.to_bytes(4, "big")
    return bytes(greys) + bytes(widths) + bytes(offsets) + bytes(data)


def part_bytes(a, k, lzsa):
    cols = a.T.copy()  # by columns
    out = bytearray()
    for c in range(0, cols.shape[0], k):
        piece = lzsa2(cols[c:c + k].tobytes(), lzsa)
        assert len(piece) < 0x2000
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out)


def cut(a, rect):
    x, y, w, h = rect
    return a[y:y + h, x:x + w]


def screen_asset(rgb, back, cls, nglows, lzsa, extra=None):
    """Returns (the bytes, the select board's bytes (b"" if none), both screens' indices, the
    palette, the face's ranges' sizes).  extra: rows quantised with the screens, for colours
    the palette must have (the tutorial's balloon's: BALLOON_GREYS), then dropped"""
    sizes = (FACE_PAL0,) + FACE_SIZES[nglows]
    if extra is not None:
        rgb2, cls2 = np.concatenate([rgb, extra]), np.concatenate([cls, np.zeros(extra.shape[:2], np.uint8)])
    else:
        rgb2, cls2 = rgb, cls
    idx, pal = quantise_classes(rgb2, cls2, sizes)
    idx = idx[:rgb.shape[0]]
    pal = pal + [0] * (256 - len(pal))
    # (the backdrop alone: in the rest's entries only, none of the face's)
    bidx, _ = next_image.dither(next_image.to_lab(back.astype(float)), np.array(pal[:FACE_PAL0]), 0.25, True)
    bidx = bidx.astype(np.uint8)
    two, one = idx[:256], idx[256:512]
    # (each part the same in each of its places)
    for p in range(2):
        assert (cut(two, GRAY[p]) == cut(two, SCORE[p])).all()
    assert (cut(two, BOARD[0]) == cut(one, BOARD_1P)).all() and (cut(two, GRAY[0]) == cut(one, GRAY_1P)).all()
    assert (cut(two, NEXT[0]) == cut(two, NEXT[1])).all() and (cut(two, NEXT[0]) == cut(one, NEXT_1P)).all()
    parts = [part_bytes(cut(two, BOARD[0]), BOARD_PIECE, lzsa)]
    b1 = cut(two, BOARD[1])
    parts.append(None if (b1 == cut(two, BOARD[0])).all() else part_bytes(b1, BOARD_PIECE, lzsa))
    parts.append(part_bytes(cut(two, GRAY[0]), STRIP_PIECE, lzsa))
    s1 = cut(two, GRAY[1])
    parts.append(None if (s1 == cut(two, GRAY[0])).all() else part_bytes(s1, STRIP_PIECE, lzsa))
    parts.append(part_bytes(cut(two, NEXT[0]), NEXT_PIECE, lzsa))
    _, _, w, h = OPPONENT
    rows = (OPP_FRAMES + 5) // 6
    for one_ in range(2):
        top = 512 + one_ * rows * h
        faces = [idx[top + f // 6 * h:top + f // 6 * h + h, f % 6 * w:f % 6 * w + w].T.tobytes()
                 for f in range(OPP_FRAMES)]
        data = bytearray()
        for f in range(0, OPP_FRAMES, OPP_PIECE):
            piece = lzsa2(b"".join(faces[f:f + OPP_PIECE]), lzsa)
            data += len(piece).to_bytes(2, "little") + piece
        parts.append(bytes(data))
    body = bytearray()
    flat = bidx.T.copy().reshape(-1).tobytes()
    for page in range(10):
        piece = lzsa2(flat[page * 8192:(page + 1) * 8192], lzsa)
        body += len(piece).to_bytes(2, "little") + piece
    at = 512 + 4 * PARTS
    offsets = []
    for i, part in enumerate(parts):
        if part is None:  # (the same as the one before: board 1 as board 0, strip 1 as strip 0)
            offsets.append(offsets[-1])
            continue
        offsets.append(at + len(body))
        body += part
    out = nine_pairs(pal) + b"".join(o.to_bytes(4, "little") for o in offsets) + bytes(body)
    sel = b""
    if idx.shape[0] > 512 + 2 * rows * h:
        sel = part_bytes(idx[512 + 2 * rows * h:512 + 2 * rows * h + BOARD[0][3], :BOARD[0][2]], SELECT_PIECE, lzsa)
    return out, sel, idx[:512], pal, FACE_SIZES[nglows]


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


def pupils(frame):
    """The pupils in an original 24x24 frame (RGB): small dark spots (luma under 80, at most 12
    pixels) whose surroundings are mostly the eye's white (bright and grey) - at two thirds' size
    an eye is a few pixels and its pupil blurs into them.  Returns [(y, x)] each one's centre at
    two thirds' size, the pixel to draw it in"""
    lum = luma(frame)
    sat = frame.max(2) - frame.min(2)
    dark = lum < 80
    white = (lum > 180) & (sat < 60)
    seen = np.zeros(dark.shape, bool)
    out = []
    h, w = dark.shape
    for y0 in range(h):
        for x0 in range(w):
            if not dark[y0, x0] or seen[y0, x0]:
                continue
            comp, stack = [], [(y0, x0)]
            seen[y0, x0] = True
            while stack:
                y, x = stack.pop()
                comp.append((y, x))
                for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < h and 0 <= xx < w and dark[yy, xx] and not seen[yy, xx]:
                        seen[yy, xx] = True
                        stack.append((yy, xx))
            if len(comp) > 12:
                continue
            cs = set(comp)
            rim = {(y + dy, x + dx) for y, x in comp for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                   if (y + dy, x + dx) not in cs and 0 <= y + dy < h and 0 <= x + dx < w}
            if not rim or sum(white[p] for p in rim) < 0.6 * len(rim):
                continue
            cy = np.mean([p[0] for p in comp])
            cx = np.mean([p[1] for p in comp])
            out.append((int(round((cy + 0.5) * 2 / 3 - 0.5)), int(round((cx + 0.5) * 2 / 3 - 0.5))))
    return out


def mark_pupils(q, img, row, frames, pen, dark_pens):
    """In the scaled frames q (a list of 16x16 arrays, or one array of them side by side), each
    original frame's pupils (pupils()) drawn in pen where the pixel there is not dark already
    (dark_pens) and is part of the blob"""
    for f in range(frames):
        fr = q[f] if isinstance(q, list) else q[:, f * 16:f * 16 + 16]
        for y, x in pupils(img[row * 24:row * 24 + 24, f * 24:f * 24 + 24]):
            if 0 <= y < 16 and 0 <= x < 16 and fr[y, x] and fr[y, x] not in dark_pens:
                fr[y, x] = pen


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
    # (each pupil at least a pixel of the darkest shade: the eyes are a few pixels across here)
    mark_pupils(q, np.asarray(load(res, "PICT_200")).astype(float), MASTER_ROW, BLOB_FRAMES, 1, (1, 2))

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
    frames = [q[:, f * 16:f * 16 + 16] for f in range(BLOB_FRAMES)]
    # a check picture: every frame in every colour, as the Next will show them
    check = np.zeros((16 * BLOB_COLOURS, BLOB_FRAMES * 16, 3), np.uint8)
    for c, p in enumerate(pals):
        rgb_p = next_image.NEXT_RGB[np.array(p)].astype(np.uint8)
        check[c * 16:c * 16 + 16] = np.where(q[..., None] > 0, rgb_p[q], 255)
    return bytes(tiles), pals, frames, check


GRAY_ROW, LIGHT_ROW = 9, 10            # (kGray - 1, kLight - 1: the grays, and their alpha)
BOMB_TOP_ROW, BOMB_BOTTOM_ROW = 7, 8   # (kBombTop - 1, kBombBottom - 1)
GRAY_FRAMES = 28
WORD_FRAMES = (25, 26, 27)             # (kEasyGray, kHardGray, kStageGray: words)
BOMB_FRAMES = 6                        # (kBombFuse1-3, kBlinkBomb1-3)
GRAY_BEHIND = np.array([70, 64, 56])   # (what the grays' see-through parts are shown over)
CHARRED = 0.55                         # (a charred blob's colours, darker by this)
DIGITS = 41                            # (score.c characterList: A-Z . 0-9 ! " # $)
EXTRA_CHARS = "/,:-"                   # (art/font_extra.png: more glyphs, after those, tools/make_font_extra.py)
EXTRA_PNG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "art", "font_extra.png")


def quantised(frames, n=15):
    """RGB pixels (a list of (rgb, opaque) arrays) -> (their shade arrays, 1-n, 0 transparent;
    the n colours as 512-colour indices, darkest first)."""
    px = np.concatenate([rgb[op] for rgb, op in frames])
    c, _ = kmeans(px, n)
    c = c[np.argsort(luma(c))]
    out = []
    for rgb, op in frames:
        q = np.zeros(op.shape, np.uint8)
        if op.any():
            q[op] = ((rgb[op][:, None] - c[None]) ** 2).sum(2).argmin(1) + 1
        out.append(q)
    return out, [int(i) for i in next_image.nearest512(c)]


def tiles_of(q):
    """A frame of shades (16 high, 16 or 8 wide) -> its 8x8 4-bit tiles, left to right, then
    top to bottom"""
    out = bytearray()
    for ty in range(q.shape[0] // 8):
        for tx in range(q.shape[1] // 8):
            t = q[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8]
            for y in range(8):
                for x in range(0, 8, 2):
                    out.append(int(t[y, x]) << 4 | int(t[y, x + 1]))
    return bytes(out)


def sprite_of(q):
    """A 16x16 frame of shades -> a 4-bit sprite pattern (128 bytes, by rows)"""
    return bytes(int(q[y, x]) << 4 | int(q[y, x + 1]) for y in range(16) for x in range(0, 16, 2))


def extra_glyphs(h):
    """art/font_extra.png's glyphs (8 x 16 cells, one for each of EXTRA_CHARS, its ink the opaque
    pixels darker than mid grey) coloured as the font's own: row by row as the letter H's inside
    (h, its (rgb, opaque)), the edge of the ink as H's edge."""
    a = np.asarray(Image.open(EXTRA_PNG).convert("RGBA")).astype(float)
    assert a.shape[:2] == (16, 8 * len(EXTRA_CHARS)), f"{EXTRA_PNG}: {len(EXTRA_CHARS)} cells of 8 x 16"
    ink = (a[..., 3] >= 128) & (luma(a[..., :3]) < 128)
    rgb, _ = h
    out = []
    for i in range(len(EXTRA_CHARS)):
        m = ink[:, i * 8:i * 8 + 8]
        p = np.pad(m, 1)
        edge = m & ~(p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:])
        out.append((np.where(edge[..., None], rgb[:, 0:1], rgb[:, 1:2]), m))
    return out


def extras_asset(res):
    """The grays (row 9, made opaque by their alpha, row 10, over GRAY_BEHIND), the bombs (rows 7
    and 8) and the digits (PICT_203, its mask PICT_204, at half size).  Returns (gray frames, bomb
    top frames, bomb bottom frames, the grays' and bombs' palette, digit frames (16 high, 8 wide),
    the digits' palette)."""
    rgb, op = scale_blobs(res)
    img = np.asarray(load(res, "PICT_200")).astype(float)
    alpha = 1 - luma(img[LIGHT_ROW * 24:LIGHT_ROW * 24 + 24]) / 255.0  # (dark: opaque)
    h, w = alpha.shape
    up = np.repeat(np.repeat(alpha, 2, 0), 2, 1)
    alpha = up.reshape(h * 2 // 3, 3, w * 2 // 3, 3).mean((1, 3))  # (as scale_blobs shrinks)

    def cell(row, f):
        return rgb[row * 16:row * 16 + 16, f * 16:f * 16 + 16], op[row * 16:row * 16 + 16, f * 16:f * 16 + 16]

    # (the grays are drawn by their alpha alone, not the mask: SurfaceDrawAlpha; so their colour
    # is the sheet's own, unmasked, and they are opaque where the alpha shows)
    raw = np.repeat(np.repeat(img[GRAY_ROW * 24:GRAY_ROW * 24 + 24], 2, 0), 2, 1)
    raw = raw.reshape(16, 3, w * 2 // 3, 3, 3).mean((1, 3))
    grays = []
    for f in range(GRAY_FRAMES):
        a = alpha[:, f * 16:f * 16 + 16, None]
        c = raw[:, f * 16:f * 16 + 16]
        grays.append((c * a + GRAY_BEHIND * (1 - a), a[..., 0] >= 0.25))
    tops = [cell(BOMB_TOP_ROW, f) for f in range(BOMB_FRAMES)]
    bottoms = [cell(BOMB_BOTTOM_ROW, f) for f in range(BOMB_FRAMES)]
    q, gb_pal = quantised(grays + tops + bottoms)
    gq, tq, bq = q[:GRAY_FRAMES], q[GRAY_FRAMES:GRAY_FRAMES + BOMB_FRAMES], q[GRAY_FRAMES + BOMB_FRAMES:]
    # (the grays' pupils too, in their palette's darkest pen: found in the grays as shown, their
    # colour by their alpha over GRAY_BEHIND, at full size)
    a24 = 1 - luma(img[LIGHT_ROW * 24:LIGHT_ROW * 24 + 24]) / 255.0
    shown = img[GRAY_ROW * 24:GRAY_ROW * 24 + 24] * a24[..., None] + GRAY_BEHIND * (1 - a24[..., None])
    gl = luma(next_image.NEXT_RGB[np.array(gb_pal)].astype(float))
    order = list(np.argsort(gl) + 1)
    mark_pupils(gq, shown, 0, GRAY_FRAMES, order[0], tuple(order[:2]))
    # (the gray row's last frames are words, not grays: "Easy", "Hard", "Stage" (kEasyGray...),
    # drawn through the blobs' mask (level.c InitDifficulty's SurfaceDrawBlob at either end of
    # the difficulty's row), their alpha empty: in a palette of their own, PAL_WORDS)
    wq, w_pal = quantised([cell(GRAY_ROW, f) for f in WORD_FRAMES])
    for f, q in zip(WORD_FRAMES, wq):
        gq[f] = q

    dimg = np.asarray(load(res, "PICT_203")).astype(float)
    dm = Image.open(os.path.join(res, "PICT_204.png"))
    black = 0 if sum(dm.getpalette()[:3]) == 0 else 1  # (the mask's opaque index: its black)
    dmask = (np.asarray(dm) == black).astype(float)

    def half(a):
        h, w = a.shape[:2]
        return a.reshape(h // 2, 2, w // 2, 2, *a.shape[2:]).mean((1, 3))

    dcov = half(dmask)
    drgb = half(dimg * dmask[..., None]) / np.maximum(dcov, 1e-6)[..., None]
    digits = [(drgb[:, i * 8:i * 8 + 8], dcov[:, i * 8:i * 8 + 8] >= 0.5) for i in range(DIGITS)]
    # the 8's waist, 2 rows between its two holes, is the outline's blend (darker than the fill
    # either side of it) and reads as a 0's one hole: it is given the fill's colour, rows 7 and 8
    rgb8 = digits[8 + 27][0].copy()
    for y in (7, 8):
        rgb8[y, 3:5] = rgb8[y, 2]
    digits[8 + 27] = (rgb8, digits[8 + 27][1])
    digits += extra_glyphs(digits[7])  # (after the font's: menu.c s_text finds them by EXTRA_CHARS)
    # the score's label, "Score" (the font's '!' and '"', 32 x 32 here), 32 x 16 (four 8 x 16 glyphs after the extras, draw.c s_put) for a score of up to 8 digits, 24 x 16
    # (three more: the E is lost) up to 9, the font's own 16 x 16 above
    lab_rgb = np.concatenate([dimg[:, i * 16:i * 16 + 16] * dmask[:, i * 16:i * 16 + 16, None]
                                                           for i in (37, 38)], axis=1)
    lab_cov = np.concatenate([dmask[:, i * 16:i * 16 + 16] for i in (37, 38)], axis=1)

    ys, xs = np.nonzero(lab_cov > 0.5)  # (the ink's box only: the cell has blank rows)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    lab_rgb, lab_cov = lab_rgb[y0:y1, x0:x1], lab_cov[y0:y1, x0:x1]

    def label(w):  # (area average to w x 16: w / 8 glyphs)
        def box(a):
            return np.stack([np.asarray(Image.fromarray(a[..., c].astype(np.float32), "F").resize((w, 16), Image.BOX))
                             for c in range(a.shape[2])], axis=2)
        cov = box(lab_cov[..., None])[..., 0]
        lrgb = box(lab_rgb) / np.maximum(cov, 1e-6)[..., None]
        return [(lrgb[:, i * 8:i * 8 + 8], cov[:, i * 8:i * 8 + 8] >= 0.4) for i in range(w // 8)]

    digits += label(32) + label(24)  # (the 2-tile label is the font's own '!' '"')
    dq, d_pal = quantised(digits)
    return gq, tq, bq, gb_pal, dq, d_pal, w_pal


# ---- The texts drawn over the boards as sprites (src/draw.c): the chain score (the original's
# zap font, PICT_254, and its outline, PICT_255) and a round's "Clear Time:" and "Clear Bonus:"
# (the victory font, PICT_256), with the zap font's digits and its "seconds" and "points".  Each
# glyph at two thirds' size (10 lines), in the sprites' palette 15 (pens: TEXT_PENS) ----
TEXT_PENS = {"black": 1, "zap0": 2, "zap1": 3, "white": 4, "yellow": 5}
ZAP_CHARS = "0123456789*"


def font_glyphs(res, pict, letters):
    """A font's glyphs as the original's font.c LoadFont cuts them (the white runs on the
    picture's last line): {letter: (ink 0-1 array, the original's width)}"""
    a = 1 - np.asarray(load(res, f"PICT_{pict}").convert("L")).astype(float) / 255
    last = a[-1]
    white = lambda i: last[i] <= 0.02  # noqa: E731
    i, w = 0, len(last)
    while i < w and white(i):
        i += 1
    skip, out = i, {}
    for ch in letters:
        while i < w and not white(i):
            i += 1
        start = i
        while i < w and white(i):
            i += 1
        across, width = start + skip // 2, i - start - skip
        out[ch] = (a[:-1, across:across + width], width)  # (not the last line: the marks)
    return out


def glyph_mask(ink, th=140):
    """A glyph's ink at two thirds' size, as a mask: where it is at least th/255 (the digits
    165, so that 0, 6, 8 and 9 keep their holes; the words 140)"""
    h, w = ink.shape
    im = Image.fromarray((ink * 255).astype(np.uint8)).resize(
        (max(1, round(w * 2 / 3)), round(h * 2 / 3) or 1), Image.BOX)
    return np.asarray(im) >= th


def text_patterns(mask, fill, edge, outline):
    """A glyph's mask in 16x16 patterns, left to right: its pixels fill, and around them (an
    outline, 8 neighbours, the glyph moved one pixel in) or below and right of them (a shadow)
    edge"""
    h, w = mask.shape
    o = 1 if outline else 0
    W = w + 2 if outline else w + 1
    canvas = np.zeros((16, ((W + 15) // 16) * 16), np.uint8)
    m = np.zeros((16, canvas.shape[1]), bool)
    m[o:o + h, o:o + w] = mask
    if outline:
        grown = m.copy()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                grown |= np.roll(np.roll(m, dy, 0), dx, 1)
        rim = grown & ~m
    else:
        rim = np.roll(np.roll(m, 1, 0), 1, 1) & ~m
    canvas[rim] = edge
    canvas[m] = fill
    return [canvas[:, x:x + 16] for x in range(0, canvas.shape[1], 16)]


def text_asset(res):
    """The texts' sprite frames and their #defines: SPR_ZAP (two sets of ZAP_CHARS, one a
    player: each its own fill pen), SPR_WIN_DIGIT (0-9), SPR_WIN_S, SPR_WIN_P, SPR_WIN_A,
    SPR_WIN_B (and how many patterns each word takes), and the original's glyph widths"""
    zap = font_glyphs(res, 254, ZAP_CHARS + "PS")
    win = font_glyphs(res, 256, "AB")
    frames, defs, at = [], [], 0

    def put(name, pats):
        nonlocal at
        defs.append(f"#define {name} (SPR_TEXT + {at})")
        frames.extend(pats)
        at += len(pats)
        return len(pats)

    for p in range(2):
        pats = []
        for ch in ZAP_CHARS:
            pats += text_patterns(glyph_mask(zap[ch][0], 165), TEXT_PENS[f"zap{p}"], TEXT_PENS["black"], True)[:1]
        put(f"SPR_ZAP{p}", pats)
    put("SPR_WIN_DIGIT", [text_patterns(glyph_mask(zap[c][0], 165), TEXT_PENS["white"], TEXT_PENS["black"], False)[0]
                          for c in "0123456789"])
    for ch in "SP":
        n = put(f"SPR_WIN_{ch}", text_patterns(glyph_mask(zap[ch][0]), TEXT_PENS["white"], TEXT_PENS["black"], False))
        defs.append(f"#define SPR_WIN_{ch}_N {n}")
    for ch in "AB":
        n = put(f"SPR_WIN_{ch}", text_patterns(glyph_mask(win[ch][0]), TEXT_PENS["yellow"], TEXT_PENS["black"], False))
        defs.append(f"#define SPR_WIN_{ch}_N {n}")
    defs.append("#define ZAP_WIDTHS { " + ", ".join(str(zap[c][1]) for c in ZAP_CHARS) + " }")
    defs += [f"#define WIN_WIDTH_{c} {zap[c][1]}" for c in "SP"]
    defs += [f"#define PEN_{k.upper()} {v}" for k, v in TEXT_PENS.items()]
    defs.append("#define PAL_TEXT 15 /* (the sprites' palette 15: the tiles' digits' is the tilemap's) */")
    return frames, defs


# ---- The scorch on the blobs round a bomb's blast (the original's gworld.c SurfaceDrawBlob: the
# sheet's bomb rows from column 6, kChar11..kChar34 - a dark texture, row 7, put on the blob by
# the blast's streaks, row 8, at the charring's strength), as sprites over the blobs' tiles:
# each streak at two thirds' size, dithered (the sprites have no alpha), within the plain blob's
# shape, each pixel the blob's own shade there - shown in the sprites' palettes 7-13 (the tiles'
# are the charred colours, no longer used), each colour's shades towards the texture's colour
# (SCORCH_BURN of it), by the strength's steps (SCORCH_PALS) ----
SCORCH_TYPES = 9         # (kChar11 .. kChar34: the sheet's columns 6-14)
SCORCH_LEVELS = 3        # (the fade's steps: towards the burnt colours a third, two thirds, all)
SCORCH_BURN = 0.75       # (a burnt shade: this much the texture's colour, the rest the shade's)
BAYER4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])


def scorch_asset(res, frame0, pals):
    """The scorch's sprite frames (pens: the plain blob's, frame0) and #defines"""
    img = np.asarray(load(res, "PICT_200")).astype(float)

    def shrink(a):  # (as scale_blobs)
        h, w = a.shape[:2]
        up = np.repeat(np.repeat(a, 2, 0), 2, 1)
        return up.reshape(h * 2 // 3, 3, w * 2 // 3, 3).mean((1, 3))

    frames = []
    thresh = (BAYER4[np.arange(16)[:, None] % 4, np.arange(16)[None, :] % 4] + 0.5) / 16
    for t in range(SCORCH_TYPES):
        col = 6 + t
        alpha = shrink(luma(img[BOMB_BOTTOM_ROW * 24:BOMB_BOTTOM_ROW * 24 + 24, col * 24:col * 24 + 24]) / 255)
        on = (alpha > thresh) & (frame0 > 0)
        frames.append(np.where(on, frame0, 0).astype(np.uint8))
    # the palettes at each step: the colours from their own towards burnt
    rgb = next_image.NEXT_RGB.astype(float)
    texture = img[BOMB_TOP_ROW * 24:BOMB_TOP_ROW * 24 + 24, 6 * 24:(6 + SCORCH_TYPES) * 24].reshape(-1, 3).mean(0)
    levels = []
    for k in range(1, SCORCH_LEVELS + 1):
        f = k / SCORCH_LEVELS
        for c in range(BLOB_COLOURS):
            burnt = lambda s: s * (1 - SCORCH_BURN) + texture * SCORCH_BURN  # noqa: E731
            mix = [0] + [int(next_image.nearest512(np.array([rgb[pals[c][i]] * (1 - f) + burnt(rgb[pals[c][i]]) * f]))[0])
                         for i in range(1, 16)]
            levels.append(nine_pairs(mix))
    data = b"".join(levels)
    defs = [f"#define SCORCH_LEVELS {SCORCH_LEVELS}",
            "#define SCORCH_PALS { " + ", ".join(str(x) for x in data) + " } /* (levels x 7 x 16 pens, 2 bytes) */"]
    return frames, defs


# ---- The bomb's blast (the original's zap.c: PICT_205, its 14 frames of 72x72, and its mask,
# PICT_206, drawn on the board's sprite surface with alpha): as sprites, in the 4 sprite patterns
# left (SPR_BLAST), the frame's 4 copied there as it plays (src/blast.c, from BLAST: 14 frames of 4
# patterns).  Each frame at a third, 24x24, in a 32x32 square (4 patterns), shown at twice the
# size: 48x48 as the board's two thirds.  No alpha: each pixel shown where the mask is over
# BLAST_CUT (dithering looked noisy at twice the size), in blob colour BLAST_PAL's palette (the
# nearest to the blast's yellows and whites of the sprites' palettes; none is free).
BLAST_FRAMES = 14
BLAST_PAL = 4
BLAST_CUT = 0.45


def blast_asset(res, pals):
    img = np.asarray(load(res, "PICT_205").convert("RGB")).astype(float)
    alpha = 1 - np.asarray(Image.open(os.path.join(res, "PICT_206.jpg")).convert("L")).astype(float) / 255
    cols = next_image.NEXT_RGB.astype(float)[np.array(pals[BLAST_PAL][1:])]
    out = bytearray()
    for f in range(BLAST_FRAMES):
        fr, a = img[f * 72:(f + 1) * 72], alpha[f * 72:(f + 1) * 72]
        a24 = np.asarray(Image.fromarray(a.astype(np.float32)).resize((24, 24), Image.BOX))
        col = np.stack([np.asarray(Image.fromarray((fr[..., k] * a).astype(np.float32)).resize((24, 24), Image.BOX))
                        for k in range(3)], 2) / np.maximum(a24, 1e-6)[..., None]
        q = ((col[:, :, None, :] - cols[None, None]) ** 2).sum(3).argmin(2) + 1
        sq = np.zeros((32, 32), np.uint8)
        sq[4:28, 4:28] = np.where(a24 > BLAST_CUT, q, 0)
        for y, x in ((0, 0), (0, 16), (16, 0), (16, 16)):  # (top left, top right, bottom left, bottom right)
            out += sprite_of(sq[y:y + 16, x:x + 16])
    return bytes(out)


# The title menu (the original's level.c GameStartMenu, its first title): PICT_302, the items'
# names in it, each in a rect (k_titleItemDefs: top, left, bottom, right, of 640x480) that the
# original darkens unless chosen.  The port's items, in the order of src/menu.h's MENU_*: the
# original's but for the credits (a secret item, the logo's blob).
MENU_RECTS = [(155, 203, 207, 426), (225, 179, 281, 451), (297, 182, 352, 454), (358, 183, 428, 458),
              (429, 280, 478, 390), (430, 187, 479, 280), (433, 390, 477, 446)]
MENU_PENS = 16             # Layer 2's colours for each item, after the rest's

# The port's own logo (src/img: the author's), on the settings page only: in the menu's screen at
# the bottom right (LOGO_AT: x, y), in Layer 2's colours of its own after the items' - which the
# menu keeps black but on that page.  Its 59 colours are merged to LOGO_COLOURS (the closest
# pair at a time, by their pixels: so a small spot of its own colour keeps it), as the menu's
# picture needs the rest (with 85 left, CANDY's yellow Y was dithered green).
LOGO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../src/img/bitbymonster.png")
LOGO_AT = (224, 194)       # (88x46: 8 from the right, 16 lines from the foot)
LOGO_COLOURS = 24


def logo_pixels():
    """The logo: (its pixels as indices into its colours, its colours as 512-colour indices)"""
    rgb = np.asarray(Image.open(LOGO).convert("RGB"))
    cols, inv, counts = np.unique(rgb.reshape(-1, 3), axis=0, return_inverse=True, return_counts=True)
    inv = inv.reshape(-1)
    lab = list(next_image.to_lab(cols.astype(float)))
    n = [float(c) for c in counts]
    rgbs = [c.astype(float) for c in cols]
    group = list(range(len(cols)))  # (each colour's cluster)
    alive = list(range(len(cols)))
    while len(alive) > LOGO_COLOURS:
        # (Ward's: the pair whose merging adds least error)
        best = None
        for i in range(len(alive)):
            for j in range(i + 1, len(alive)):
                a, b = alive[i], alive[j]
                cost = ((lab[a] - lab[b]) ** 2).sum() * n[a] * n[b] / (n[a] + n[b])
                if best is None or cost < best[0]:
                    best = (cost, a, b)
        _, a, b = best
        t = n[a] + n[b]
        lab[a] = (lab[a] * n[a] + lab[b] * n[b]) / t
        rgbs[a] = (rgbs[a] * n[a] + rgbs[b] * n[b]) / t
        n[a] = t
        alive.remove(b)
        group = [a if g == b else g for g in group]
    near = next_image.nearest512(np.array([rgbs[a] for a in alive]))
    cols512, which = np.unique(near, return_inverse=True)
    slot = {a: int(which[k]) for k, a in enumerate(alive)}
    idx = np.array([slot[group[c]] for c in inv], np.uint8).reshape(rgb.shape[:2])
    assert not any((c >> 1) == TRANSPARENT for c in cols512), "the logo has Layer 2's transparent colour"
    return idx, [int(c) for c in cols512]


LOGO_PENS = len(logo_pixels()[1])
MENU_PAL0 = 256 - MENU_PENS * len(MENU_RECTS) - LOGO_PENS
LOGO_PAL0 = 256 - LOGO_PENS


def menu_rects():
    """MENU_RECTS on the Next's screen (half size, 8 lines down): x0, y0, x1, y1 (exclusive)"""
    return [(l // 2, t // 2 + 8, (r + 1) // 2, (b + 1) // 2 + 8) for t, l, b, r in MENU_RECTS]


# The bottom row's "Controls" relettered "Settings" (the port's page has the refresh rate too:
# src/menu.c s_settings), from the row's own letters at 640x480: each a band of columns (cut at
# the brightness's minima between letters), the band's rows; each by its brightness (against
# its own item's brightest, the glow behind left out) in Controls' blue.
SETTINGS_ROWS = (436, 470)
SETTINGS_LETTERS = [(330, 338), (364, 374), (234, 242), (234, 242), (301, 306), (224, 234), (306, 315),
                    (265, 273)]  # S e (Scores), t t (Controls), i (High), n (Controls), g (High), s (Controls)
SETTINGS_TEXT = (200, 278)       # where "Controls" is cleared (columns; the rows as above)
SETTINGS_BLUE = (66, 92, 229)    # Controls' brightest, where High Scores' is 255
SETTINGS_YELLOW = 280            # (columns from here: High Scores', recoloured)
SETTINGS_GLOW = 56               # (the items' glow, up to about this bright: left out, as the band's edges would show)


def settings_item(im):
    a = np.asarray(im).astype(np.int32)
    y0, y1 = SETTINGS_ROWS
    letters = []
    for x0, x1 in SETTINGS_LETTERS:
        g = a[y0:y1, x0:x1]
        peak = 255 if x0 >= SETTINGS_YELLOW else max(SETTINGS_BLUE)
        v = np.minimum(g.max(axis=2, keepdims=True) * 255 // peak, 255)
        v = np.clip((v - SETTINGS_GLOW) * 255 // (255 - SETTINGS_GLOW), 0, 255)  # (the glow left out)
        letters.append(v * np.array(SETTINGS_BLUE) // 255)
    out = a.copy()
    t0, t1 = SETTINGS_TEXT
    out[y0:y1, t0:t1] = np.median(a[y0 - 6:y0, t0:t1].reshape(-1, 3), axis=0).astype(np.int32)
    width = sum(g.shape[1] for g in letters)
    x = (204 + 273 - width + 1) // 2  # (centred where "Controls" was: columns 204-272)
    for g in letters:
        w = g.shape[1]
        out[y0:y1, x:x + w] = np.maximum(out[y0:y1, x:x + w], g)
        x += w
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))


def menu_screen(res):
    """The menu's screen: (320x256 indices, palette).  The picture but the items' rects in
    MENU_PAL0 colours; each item's rect in MENU_PENS of its own after them, so that the game can
    darken or light an item by its palette entries alone; then the logo in LOGO_PENS (LOGO_AT,
    on black: the picture's there)."""
    scr = Image.new("RGB", (320, 256))
    scr.paste(scaled(settings_item(load(res, "PICT_302")), 320, 240), (0, 8))
    rgb = np.asarray(scr).copy()
    rest = rgb.copy()
    for x0, y0, x1, y1 in menu_rects():
        rest[y0:y1, x0:x1] = 0
    lidx, lpal = logo_pixels()
    lx, ly = LOGO_AT
    lh, lw = lidx.shape
    assert rgb[ly:ly + lh, lx:lx + lw].max() == 0, "the logo is not on black"
    idx, pal = quantise(rest, MENU_PAL0)
    pal = pal[:MENU_PAL0]
    for i, (x0, y0, x1, y1) in enumerate(menu_rects()):
        q, p = quantise(rgb[y0:y1, x0:x1], MENU_PENS)
        idx[y0:y1, x0:x1] = q + MENU_PAL0 + MENU_PENS * i
        pal += p[:MENU_PENS]
    idx[ly:ly + lh, lx:lx + lw] = lidx + LOGO_PAL0
    pal += lpal
    return idx, pal


def menu_asset(res, lzsa):
    """The menu's screen as a level's (screen_asset), without the faces"""
    idx, pal = menu_screen(res)
    out = bytearray(nine_pairs(pal))
    flat = idx.T.copy().reshape(-1).tobytes()
    for page in range(10):
        piece = lzsa2(flat[page * 8192:(page + 1) * 8192], lzsa)
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out), idx, pal


def picture_asset(res, name, lzsa):
    """A picture of the original's (640x480) as a screen, a level's without its parts (the
    game over's): at 320x240 in the middle of the 256 lines, as the menu's"""
    scr = Image.new("RGB", (320, 256))
    scr.paste(scaled(load(res, name), 320, 240), (0, 8))
    idx, pal = quantise(np.asarray(scr))
    out = bytearray(nine_pairs(pal))
    flat = idx.T.copy().reshape(-1).tobytes()
    for page in range(10):
        piece = lzsa2(flat[page * 8192:(page + 1) * 8192], lzsa)
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out)


QR_TEXT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "art", "qr_candy.txt")
QR_SCALE = 6   # (pixels a module: a phone's camera reads a television's picture better the larger)
QR_QUIET = 4   # (modules of white round it)


def qr_asset(lzsa):
    """The WiFi page's QR code (art/qr_candy.txt, tools/make_qr.py) as a screen, as the game over's:
    black modules in a white square (with its quiet zone) in the middle of the 320x240, on a dark
    blue"""
    rows = [r for r in open(QR_TEXT).read().split() if r]
    n = len(rows)
    side = (n + 2 * QR_QUIET) * QR_SCALE
    scr = np.zeros((256, 320, 3), np.uint8)
    scr[:] = (36, 36, 109)
    x0, y0 = (320 - side) // 2, 8 + (240 - side) // 2
    scr[y0:y0 + side, x0:x0 + side] = 255
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c == "#":
                px, py = x0 + (x + QR_QUIET) * QR_SCALE, y0 + (y + QR_QUIET) * QR_SCALE
                scr[py:py + QR_SCALE, px:px + QR_SCALE] = 0
    idx, pal = quantise(scr)
    out = bytearray(nine_pairs(pal))
    flat = idx.T.copy().reshape(-1).tobytes()
    for page in range(10):
        piece = lzsa2(flat[page * 8192:(page + 1) * 8192], lzsa)
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out)


# ---- The end of the game (the original's level.c RegisteredVictory; src/ending.c): 7 pictures
# (PICT_304-310, 640x730), each scrolled 250 of its rows through the screen, a credits' bubble
# and two lines of message over it.  Here each picture at half, 320x365 (ENDING_ROWS), by rows,
# in its own palette, compressed in 8K pieces (the Next unpacks it into pages and copies its
# rows into Layer 2 as it scrolls); and each one's overlay - the bubble (PICT_257, white at up to
# half), the credits in it (the original's hiscore and tiny fonts, black), the message (white,
# with a shadow, here an outline) - as 8x8 tiles over it, shown in the Next's mixing of the tilemap with Layer 2
# (NR 0x15: Layer 2 + the tilemap - 5, each 3-bit component): a pen of 5 leaves the picture as
# it is, above it lightens it, below darkens it; so the bubble lightens, the text darkens, and
# each fades by its palette.  Tiles at their screen places (the original's halved, the picture's
# 480 rows in the middle of the 256 lines), duplicates shared.
ENDING_PICTURES = 7
ENDING_ROWS = 365
ENDING_TILE0 = 1     # (the overlay's tiles from here: the game's, put back after)
ENDING_TILES = 391   # (at most: below control.c's pages in bank 5, AI_PAGES)
ENDING_CREDITS = [["Programming", "John Stiles", "", "", "", ""],
                  ["Artwork", "Kate Davis", "Leanne Stiles", "Arnauld de la Grandiere", "Bob Frasure", "Ryan Bliss"],
                  ["Music", "Leanne Stiles", "Lizardking", "Armadon, Explizit", "Leviathan, Nemesis", ""],
                  ["Music", "Jester, Pygmy", "Siren", "Sirrus", "Skaven, FC", "Spring"],
                  ["Music", "Timewalker", "Jason, Silents", "Chromatic Dragon", "Ng Pei Sin", ""],
                  ["Source Port", "Iliyas Jorio", "github.com/jorio/candycrisis", "", "", ""],
                  ["Special Thanks", "Sam Lantinga", "Carey Lening", "modarchive.com", "digitalblasphemy.com", ""]]
ENDING_MESSAGES = [["Congratulations!", ""], ["You've managed to vaporize all", "of the rampaging candies!"],
                   ["Your quick thinking and sharp", "reflexes have saved the day."], ["", ""], ["", ""], ["", ""],
                   ["Thanks for playing Candy Crisis!", ""]]
ENDING_AT = [(230, 340), (230, 30), (230, 30), (30, 30), (30, 250), (230, 250), (230, 30)]  # (h, v)
ENDING_SPACING = [40, 19, 19, 19, 23, 19, 23]
# (port: a picture's second bubble; picture 4's higher, as the original's cut off its last lines)
ENDING_CREDITS2 = {5: (["Spectrum Next Port", "Bit By Monster", "github.com/bitbymonster", "", "", ""], (30, 30))}
TINY_SCALE = 1.4     # (port: the small text is larger, as the halved one is hard to read)
TINY_FIT = 236       # (widest a line, in the original's pixels: the bubble's 292 less its margins)
TITLE_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*().,/-=_+<>?|'\":; "
TINY_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789,.!`-=[];'/~_+{}:\"\\ "


def font_of(res, n, letters):
    """A font of the original's (font.c LoadFont): its ink (0-1) and each letter's (start, width)"""
    im = np.asarray(Image.open(os.path.join(res, f"PICT_{n}.png")).convert("L")).astype(float)
    h, w = im.shape
    last = im[h - 1]
    a = 0
    while last[a] == 255:
        a += 1
    skip, g = a, {}
    for c in letters:
        while last[a] != 255:
            a += 1
        start = a
        across = a + skip // 2
        while a < w and last[a] == 255:
            a += 1
        g[c] = (across, a - start - skip)
    return (255 - im[:h - 1]) / 255.0, g


def ending_picture(res, n, lzsa):
    """A picture: its palette, then its rows' bytes in 8K pieces, each a length (2 bytes) and its
    LZSA2 data"""
    idx, pal = quantise(np.asarray(load(res, f"PICT_{304 + n}").resize((320, ENDING_ROWS), Image.LANCZOS)))
    flat = idx.tobytes()
    out = bytearray(nine_pairs(pal))
    for at in range(0, len(flat), 8192):
        piece = lzsa2(flat[at:at + 8192], lzsa)
        out += len(piece).to_bytes(2, "little") + piece
    return bytes(out)


def ending_overlay(res, n, title, tiny):
    """A picture's overlay: the tiles' count (2 bytes), the tiles (32 bytes each); then the
    tilemap's: each block a column, a row (tile rows: TILE_Y0), columns, rows (a byte each), its
    palette (0 the bubble's, 1 the message's), then each tile (2 bytes, by rows; 0 none); a
    column of 0xff ends them"""
    def width(f, t):
        return sum(f[1][c][1] for c in t)

    def draw(canvas, f, t, x, y):
        ink, g = f
        hh = min(ink.shape[0], canvas.shape[0] - y)  # (clipped at the foot, as the original's)
        for c in t:
            ax, wd = g[c]
            if hh > 0:
                canvas[y:y + hh, x:x + wd] = np.maximum(canvas[y:y + hh, x:x + wd], ink[:hh, ax:ax + wd])
            x += wd
    H = 480 + 2 * 16  # (the original's screen, and 16 of its rows above and below: the Next's 256 lines)
    bub, txt, msg, sha = (np.zeros((H, 640)) for _ in range(4))
    ink, g = font_of(res, 257, "*")  # (the bubble: the original's bubble font's one letter)
    shape = ink[:, g["*"][0]:g["*"][0] + g["*"][1]]
    def scaled(f, t, k):  # (a line of the small font at k times: its ink, its width)
        w = width(f, t)
        canvas = np.zeros((f[0].shape[0], w))
        draw(canvas, f, t, 0, 0)
        im = Image.fromarray(canvas.astype(np.float32)).resize((max(1, round(w * k)), round(canvas.shape[0] * k)), Image.LANCZOS)
        return np.clip(np.asarray(im), 0, 1)

    def put(canvas, a, x, y):
        hh = min(a.shape[0], canvas.shape[0] - y)
        if hh > 0:
            canvas[y:y + hh, x:x + a.shape[1]] = np.maximum(canvas[y:y + hh, x:x + a.shape[1]], a[:hh])
    panels = [(ENDING_CREDITS[n], ENDING_AT[n])]
    if n in ENDING_CREDITS2:
        panels.append(ENDING_CREDITS2[n])
    for credits, (h, v) in panels:
        n_rows = min(shape.shape[0], H - 16 - v)  # (clipped at the screen's foot, as the original's)
        bub[16 + v:16 + v + n_rows, h:h + shape.shape[1]] = shape[:n_rows]
        lines = []
        for line in range(6):
            t = credits[line]
            if line == 0:
                k = min(1.0, TINY_FIT / width(title, t)) if t else 1
                a = scaled(title, t, k) if t else None
                lines.append((a, t, 0 if a is None else (shape.shape[1] - a.shape[1]) // 2, 45))
                continue
            k = min(TINY_SCALE, TINY_FIT / width(tiny, t)) if t else 1
            a = scaled(tiny, t, k) if t else None
            sp = max(ENDING_SPACING[n], 22) if n not in ENDING_CREDITS2 else 22
            lines.append((a, t, 0 if a is None else a.shape[1], 65 + sp * line))
        left = min((shape.shape[1] - w) // 2 for _, t, w, _ in lines[1:] if t) if any(t for _, t, _, _ in lines[1:]) else 0
        for line, (a, t, x, y) in enumerate(lines):  # (the names at the leftmost's left, as the original)
            if not t:
                continue
            if line == 0:
                put(txt, a, h + x, 16 + v + y)
            else:
                put(txt, a, h + left, 16 + v + y)
    for line in range(2):
        t = ENDING_MESSAGES[n][line]
        if t:
            y = 16 + (100 if v >= 130 else 300) + line * 30
            x = 320 - width(title, t) // 2
            for dx, dy in ((-2, 0), (2, 0), (0, -2), (0, 2), (2, 2)):  # (an outline: the original's shadow,
                draw(sha, title, t, x + dx, y + dy)                    # and more, as its white is fainter here)
            draw(msg, title, t, x, y)

    def half(a):
        return np.asarray(Image.fromarray(a.astype(np.float32)).resize((320, 256), Image.BOX))
    b, t, m, sh = half(bub), half(txt), half(msg), half(sha)
    bpen = np.where(t > 0.35, 2, np.where(b > 0.3, 1, 0))       # (the bubble's: 1 it, 2 the text)
    mpen = np.where(m > 0.35, 1, np.where(sh > 0.35, 2, 0))     # (the message's: 1 it, 2 its shadow)
    tiles, index = [bytes(32)], {bytes(32): 0}
    blocks = bytearray()
    for pal, pen in ((0, bpen), (1, mpen)):
        ys, xs = np.nonzero(pen)
        if not len(ys):
            continue
        r0, r1 = (ys.min() - TILE_Y0) // 8, (ys.max() - TILE_Y0) // 8 + 1
        c0, c1 = xs.min() // 8, xs.max() // 8 + 1
        blocks += bytes([c0, r0, c1 - c0, r1 - r0, pal])
        for r in range(r0, r1):
            for c in range(c0, c1):
                y = r * 8 + TILE_Y0
                tile = np.zeros((8, 8), np.uint8)
                part = pen[max(y, 0):y + 8, c * 8:c * 8 + 8]
                tile[max(0, -y):max(0, -y) + part.shape[0]] = part
                data = tiles_of(np.concatenate([tile, tile]))[:32]
                if data not in index:
                    index[data] = len(tiles)
                    tiles.append(data)
                blocks += index[data].to_bytes(2, "little")
    blocks += b"\xff"
    assert len(tiles) - 1 <= ENDING_TILES, f"ending overlay {n}: {len(tiles) - 1} tiles"
    return (len(tiles) - 1).to_bytes(2, "little") + b"".join(tiles[1:]) + bytes(blocks)


def loading_screen(res):
    scr = Image.new("RGB", (320, 256))
    scr.paste(scaled(load(res, "PICT_300"), 320, 240), (0, 8))
    idx, pal = quantise(np.asarray(scr))
    # The centre 256x192, a row at a time: the .nex format's own Layer 2 loading screen
    return nine_pairs(pal) + idx[32:224, 32:288].tobytes()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", dest="out", required=True)
    ap.add_argument("--res", required=True)
    ap.add_argument("--lzsa")
    ap.add_argument("--check", help="also write check pictures into this directory")
    ap.add_argument("--demo-limit", type=int, default=DEMO_LIMIT,
                    help="the base pack's size at most (the part in the .nex): the demo's levels are those that fit")
    a = ap.parse_args()
    lzsa = find_lzsa(a.lzsa)
    blobs = {}  # name -> data, in the order added
    defs = []   # (strings; an asset's offset is known once the base is chosen: a (name, size) pair)

    def add(name, data):
        defs.append((name, len(data)))
        blobs[name] = bytes(data)

    # the tiles: the blobs (4 a frame), the grays (4 a frame), the digits (2 a character, top and
    # bottom); the 16 palettes, for the tilemap and the sprites alike: the 7 colours, the 7
    # charred (but 8: the words, PAL_WORDS), the grays' and bombs', the digits'; the sprite patterns: blobs, grays, bomb tops,
    # bomb bottoms
    tiles, pals, frames, check = blobs_asset(a.res)
    gq, tq, bq, gb_pal, dq, d_pal, w_pal = extras_asset(a.res)
    tiles += b"".join(tiles_of(g) for g in gq) + b"".join(tiles_of(d) for d in dq)
    charred = [[0] + [int(next_image.nearest512(np.array([next_image.NEXT_RGB[c] * CHARRED]))[0])
                      for c in pal[1:]] for pal in pals]
    charred[1] = [0] + w_pal  # (palette 8: the charred colours are no longer the tiles')
    palettes = pals + charred + [[0] + gb_pal, [0] + d_pal]
    text_frames, text_defs = text_asset(a.res)
    scorch_frames, scorch_defs = scorch_asset(a.res, frames[0], pals)
    sprites = b"".join(sprite_of(f) for f in frames + gq + tq + bq + text_frames + scorch_frames)
    add("TILES", tiles)
    add("PALETTES", b"".join(nine_pairs(p) for p in palettes))
    add("SPRITES", sprites)
    assert len(sprites) // 128 + 4 <= 128, "no room for the blast's 4 patterns"
    blast = blast_asset(a.res, pals)
    add("BLAST", blast)
    defs += [f"#define SPR_BLAST {len(sprites) // 128}", f"#define BLAST_PAL {BLAST_PAL}",
             f"#define BLAST_FRAMES {BLAST_FRAMES}", f"#define BLAST_SIZE {len(blast)}"]
    defs += [f"#define TILES_SIZE {len(tiles)}", f"#define SPRITES_SIZE {len(sprites)}",
             f"#define TILE_GRAY (TILE_BLOB + {BLOB_FRAMES * 4})",
             f"#define TILE_DIGIT (TILE_GRAY + {GRAY_FRAMES * 4})",
             f"#define TILES_COUNT (TILE_DIGIT + {(DIGITS + len(EXTRA_CHARS) + 7) * 2})",
             f"#define FONT_SCORE {DIGITS + len(EXTRA_CHARS)} /* (the score's label: the 4-glyph label, then the 3-glyph one, after the extras) */",
             f'#define EXTRA_CHARS "{EXTRA_CHARS}"',
             "#define SPR_BLOB 0", f"#define SPR_GRAY {BLOB_FRAMES}", f"#define SPR_BOMB_TOP {BLOB_FRAMES + GRAY_FRAMES}",
             f"#define SPR_BOMB_BOTTOM {BLOB_FRAMES + GRAY_FRAMES + BOMB_FRAMES}",
             f"#define SPRITE_PATTERNS {len(sprites) // 128}",
             f"#define SPR_TEXT {len(frames) + len(gq) + len(tq) + len(bq)}",
             f"#define SPR_SCORCH {len(frames) + len(gq) + len(tq) + len(bq) + len(text_frames)}"] + text_defs + scorch_defs + [
             "#define PAL_CHARRED 7", "#define PAL_WORDS 8", "#define PAL_GRAYS 14", "#define PAL_DIGITS 15"]
    if a.check:  # every extra, as the Next will show them
        sheet = np.full((16 * 3 + 16, max(GRAY_FRAMES, DIGITS) * 16, 3), 255, np.uint8)
        gp = next_image.NEXT_RGB[np.array([0] + gb_pal)].astype(np.uint8)
        for i, g in enumerate(gq):
            sheet[0:16, i * 16:i * 16 + 16] = np.where(g[..., None] > 0, gp[g], 255)
        for i, g in enumerate(tq + bq):
            sheet[16:32, i * 16:i * 16 + 16] = np.where(g[..., None] > 0, gp[g], 255)
        dp = next_image.NEXT_RGB[np.array([0] + d_pal)].astype(np.uint8)
        for i, d in enumerate(dq):
            sheet[32:48, i * 8:i * 8 + 8] = np.where(d[..., None] > 0, dp[d], 255)
        Image.fromarray(sheet).resize((sheet.shape[1] * 3, sheet.shape[0] * 3), Image.NEAREST).save(
            os.path.join(a.check, "extras.png"))
    faces = []
    for i, lid in enumerate(LEVEL_IDS):
        data, sel, idx, pal, face = cached(os.path.join(a.out, "screen_cache"), screen_key(a.res, lid),
                                           lambda: screen_asset(*compose_screen(a.res, lid), lzsa,
                                                                grey_swatch() if lid == TUTORIAL_ID else None))
        faces.append("{ " + ", ".join(str(n) for n in (tuple(face) + (0, 0))[:3]) + " }")
        if lid == TUTORIAL_ID:
            balloon = balloon_asset(a.res, pal)
            add("BALLOON", balloon)
            defs.append(f"#define BALLOON_SIZE {len(balloon)}")
        add(f"SCREEN_{i}", data)
        if sel:
            add(f"SELECT_{i}", sel)
        else:
            defs.append(f"#define ASSET_SELECT_{i} 0UL /* (none) */")
        if a.check:
            im = Image.fromarray(idx, "P")
            im.putpalette(next_image.NEXT_RGB[np.array(pal)].astype(np.uint8).reshape(-1).tolist())
            im.save(os.path.join(a.check, f"screen_{i:02d}.png"))
    defs += [f"#define FACE_PAL0 {FACE_PAL0}",
             "#define FACE_RANGES { " + ", ".join(faces) + " } /* (each level's screen: the face's, each glow's) */"]
    defs += [f"#define BALLOON_ROWS {BALLOON_ROWS}", f"#define BALLOON_RIGHT {BALLOON_RIGHT}",
             f"#define BALLOON_BOTTOM {BALLOON_BOTTOM}"]
    defs += [f"#define SELECT_PIECE {SELECT_PIECE}", f"#define SCREEN_PARTS {PARTS}",
             f"#define BOARD_PIECE {BOARD_PIECE}", f"#define STRIP_PIECE {STRIP_PIECE}",
             f"#define NEXT_PIECE {NEXT_PIECE}"]
    menu_key = (f"{SCREEN_VERSION} menu {MENU_RECTS} {MENU_PENS} {SETTINGS_ROWS} {SETTINGS_LETTERS} "
                f"{SETTINGS_TEXT} {SETTINGS_BLUE} {SETTINGS_YELLOW} {SETTINGS_GLOW} {LOGO_AT} {LOGO_COLOURS}").encode() + open(os.path.join(a.res, "PICT_302.jpg"), "rb").read() + open(LOGO, "rb").read()
    data, idx, pal = cached(os.path.join(a.out, "screen_cache"), menu_key, lambda: menu_asset(a.res, lzsa))
    add("SCREEN_MENU", data)
    # (the end of the game's: its pictures, and their overlays)
    title, tiny = font_of(a.res, 251, TITLE_LETTERS), font_of(a.res, 258, TINY_LETTERS)
    ending = []  # (each picture's, then its overlay's: their sizes)
    for n in range(ENDING_PICTURES):
        pict = cached(os.path.join(a.out, "screen_cache"),
                      f"{SCREEN_VERSION} ending {n}".encode() + open(glob.glob(os.path.join(a.res, f"PICT_{304 + n}.*"))[0], "rb").read(),
                      lambda: ending_picture(a.res, n, lzsa))
        ovl = ending_overlay(a.res, n, title, tiny)
        add(f"ENDING_{n}", pict + ovl)
        ending.append((len(pict), len(ovl)))
    defs += [f"#define ENDING_PICTURES {ENDING_PICTURES}", f"#define ENDING_ROWS {ENDING_ROWS}",
             f"#define ENDING_TILE0 {ENDING_TILE0}",
             "#define ENDING_ASSETS { " + ", ".join(f"ASSET_ENDING_{n}" for n in range(ENDING_PICTURES)) + " }",
             "#define ENDING_SIZES { " + ", ".join(f"{{ {p}U, {o}U }}" for p, o in ending) + " } /* (its picture's, its overlay's) */"]
    add("SCREEN_QR", cached(os.path.join(a.out, "screen_cache"),
                            f"{SCREEN_VERSION} qr {QR_SCALE} {QR_QUIET}".encode() + open(QR_TEXT, "rb").read(),
                            lambda: qr_asset(lzsa)))
    add("SCREEN_GAMEOVER", cached(os.path.join(a.out, "screen_cache"),
                                  f"{SCREEN_VERSION} picture".encode() + open(os.path.join(a.res, "PICT_303.jpg"), "rb").read(),
                                  lambda: picture_asset(a.res, "PICT_303", lzsa)))
    defs += [f"#define MENU_PAL0 {MENU_PAL0}", f"#define MENU_PENS {MENU_PENS}",
             f"#define LOGO_PAL0 {LOGO_PAL0}", f"#define LOGO_PENS {LOGO_PENS}",
             f"#define MENU_ITEMS {len(MENU_RECTS)}"]
    if a.check:
        im = Image.fromarray(idx, "P")
        im.putpalette(next_image.NEXT_RGB[np.array(pal)].astype(np.uint8).reshape(-1).tolist())
        im.save(os.path.join(a.check, "menu.png"))
    if a.check:
        Image.fromarray(check).resize((check.shape[1] * 3, check.shape[0] * 3), Image.NEAREST).save(
            os.path.join(a.check, "blobs.png"))

    # the music: ChooseMusic(n)'s song, the original's mod_(128 + n): its S3Ms as they are, its
    # MODs converted (tools/mod2s3m.py), as the original's music.c looks for the .mod first
    songs = []
    for n in range(SONGS):
        mod = os.path.join(a.res, f"mod_{128 + n}.mod")
        if os.path.exists(mod):
            data = mod2s3m.convert(open(mod, "rb").read())
        else:
            data = open(os.path.join(a.res, f"mod_{128 + n}.s3m"), "rb").read()
        data = s3m_prep.prepare(data)  # (its samples as the loader keeps them: tools/s3m_prep.py)
        songs.append(f"{{ ASSET_SONG_{n}, {len(data)}UL }}")
        add(f"SONG_{n}", data)
    defs += [f"#define SONGS {SONGS}", "#define SONG_TABLE { " + ", ".join(songs) + " }"]

    # the sound effects: the AY's (one table a 60th of a second: src/sfx_engine.c), and the two
    # played as samples, one after the other, as far memory has them (next_mem.h SFX_PAGE)
    ay = sfx_ay.effects(a.res, 60)
    data, start, length, first = bytearray(), [], [], []
    for parts in ay:
        first.append(len(start))
        for frames in parts:
            start.append(len(data))
            length.append(len(frames))
            data += sfx_ay.encode(frames)
    add("SFX_AY", data)
    defs.append(f"#define SFX_AY_SIZE {len(data)}")
    with open(os.path.join(a.out, "sfx_data.h"), "w") as f:
        f.write("/* Made by tools/build_assets.py (tools/sfx_ay.py): the AY's sound effects (the pack's\n"
                " * SFX_AY), soundfx.h's order: each effect's first table and how many (its parts, a\n"
                " * channel each, started together); each table's start there and frames (a 60th of a\n"
                " * second each, 3 bytes: sfx_ay.py encode) */\n"
                f"#define SFX_COUNT {len(ay)}\n#define SFX_TABLES {len(start)}\n#define SFX_RATE 60\n"
                "#define SFX_FIRST { " + ", ".join(map(str, first)) + " }\n"
                "#define SFX_PARTS { " + ", ".join(str(len(p_)) for p_ in ay) + " }\n"
                "#define SFX_START { " + ", ".join(map(str, start)) + " }\n"
                "#define SFX_LEN { " + ", ".join(map(str, length)) + " }\n")
    pcm = [sfx_ay.pcm(k, a.res) for k in sorted(sfx_ay.SAMPLED)]
    add("SFX_PCM", b"".join(pcm))
    defs += [f"#define SFX_PCM_SIZE {sum(map(len, pcm))}UL",
             f"#define SFX_PCM_TABLE {{ {{ 0UL, {len(pcm[0])}UL }}, {{ {len(pcm[0])}UL, {len(pcm[1])}UL }} }}"]

    lay = ["/* The screen layout (tools/build_assets.py, notes/design.md): x, y, w, h */",
           f"#define TILE_Y0 {TILE_Y0} /* tile row r at line 8r + TILE_Y0 */"]
    for name, rects in (("BOARD", BOARD), ("GRAY", GRAY), ("SCORE", SCORE), ("NEXT", NEXT)):
        for p, (x, y, w, h) in enumerate(rects):
            lay.append(f"#define {name}{p}_X {x}\n#define {name}{p}_Y {y}")
    for name, (x, y, w, h) in (("OPPONENT", OPPONENT), ("STAGE", STAGE)):
        lay.append(f"#define {name}_X {x}\n#define {name}_Y {y}\n#define {name}_W {w}\n#define {name}_H {h}")
    lay.append(f"#define OPP_FRAMES {OPP_FRAMES}\n#define OPP_PIECE {OPP_PIECE}")
    # (src/layout.h's Layout, each layout's: only the x of what has the same y in both, and the
    # stage's panel's x, 24 left of the stage; a player the layout has not, placed where the
    # two-player layout's right board is, which no one sees)
    for one, lay_ in enumerate(LAYOUTS):
        ps = lay_["players"] + [(BOARD[1], GRAY[1], (216, 220), NEXT[1])] * (2 - len(lay_["players"]))
        assert all(b[1] == BOARD[0][1] and g[1] == GRAY[0][1] and n[1] == NEXT[0][1] for b, g, s, n in ps)
        assert lay_["opp"][1] == OPPONENT[1] and lay_["stage"][1] == STAGE[1]
        pair = lambda v: "{ %d, %d }" % tuple(v)  # (sdcc wants the arrays' braces)
        vals = [str(one), pair(b[0] for b, g, s, n in ps), pair(g[0] for b, g, s, n in ps),
                pair(s[0] for b, g, s, n in ps), pair(s[1] for b, g, s, n in ps),
                pair(n[0] for b, g, s, n in ps), str(lay_["opp"][0]), str(lay_["stage"][0] - 24)]
        lay.append(f"#define LAYOUT_{'1P' if one else '2P'} {{ {', '.join(vals)} }}")
    # The pack in two parts (src/pack.h): the base, in the .nex, and the rest, candy.dat.  The
    # base has the menu, the title's song and the tutorial's, and the levels from the first as
    # far as the limit allows (the .nex must fit GetIt's download: notes/design.md "Demo").
    base = [n for n in blobs if n in BASE_ALWAYS]
    size = sum(len(blobs[n]) for n in base)
    demo = 0
    for i in range(len(LEVEL_IDS) - 1):  # (level i + 1: its screen, board and song)
        more = [n for n in (f"SCREEN_{i}", f"SELECT_{i}", f"SONG_{i}") if n in blobs and n not in base]
        if size + sum(len(blobs[n]) for n in more) > a.demo_limit:
            break
        base += more
        size += sum(len(blobs[n]) for n in more)
        demo = i + 1
    extra = [n for n in blobs if n not in base]
    base = [n for n in blobs if n in base]  # (the order added)
    where, at = {}, 0
    for n in base + extra:
        where[n] = at
        at += len(blobs[n])
    pack = b"".join(blobs[n] for n in base + extra)
    base_size = sum(len(blobs[n]) for n in base)
    defs = [f"#define ASSET_{d[0]} {where[d[0]]}UL /* {d[1]} bytes{'' if d[0] in base else ', in candy.dat'} */"
            if isinstance(d, tuple) else d for d in defs]
    # candy.dat: the extra part, then a header (DATA_HEADER bytes: "CCDATA", DATA_VERSION, the
    # data's size and its checksum).  The .nex takes the one file it was built with, whatever else
    # changed since: the offsets are from the data's start, so the base may change size.  Bump
    # DATA_VERSION by hand when the code reads the data differently (a new screen format) without
    # the bytes changing.  The header is at the end, so that a download cut short has none; at pack
    # offset PACK_SIZE.
    data_crc = zlib.crc32(pack[base_size:])
    header = b"CCDATA" + DATA_VERSION.to_bytes(2, "little") + (len(pack) - base_size).to_bytes(4, "little") \
        + data_crc.to_bytes(4, "little")
    assert len(header) == DATA_HEADER
    defs += [f"#define PACK_BASE_SIZE {base_size}UL", f"#define PACK_DATA_HEADER {DATA_HEADER}",
             f"#define PACK_DATA_SIZE {len(pack) - base_size}UL", f"#define PACK_DATA_CRC 0x{data_crc:08x}UL",
             "#define PACK_DATA_HEADER_BYTES { " + ", ".join(str(b) for b in header) + " }",
             f"#define DEMO_LEVELS {demo} /* (the levels in the base: the rest are in candy.dat) */"]
    with open(os.path.join(a.out, "assets.h"), "w") as f:
        f.write("/* Made by tools/build_assets.py: offsets in pack.bin */\n#ifndef ASSETS_H\n#define ASSETS_H\n")
        f.write("\n".join(defs + [f"#define LEVEL_SCREENS {len(LEVEL_IDS)}",
                                  f"#define PACK_SIZE {len(pack)}UL"] + lay) + "\n#endif\n")
    open(os.path.join(a.out, "pack.bin"), "wb").write(pack)
    open(os.path.join(a.out, "pack_base.bin"), "wb").write(pack[:base_size])
    open(os.path.join(a.out, "candy.dat"), "wb").write(pack[base_size:] + header)
    open(os.path.join(a.out, "loading.scr"), "wb").write(loading_screen(a.res))
    print(f"pack.bin: {len(pack)} bytes; base {base_size} (levels 1-{demo} and the tutorial), candy.dat {len(pack) - base_size + DATA_HEADER}")


if __name__ == "__main__":
    main()
