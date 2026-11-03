#!/usr/bin/env python3
"""Make an image showable on the Spectrum Next: the same size, at most 256 colours, all from
the Next's 512 (3 bits a component).

The 256 are chosen from the 512 to keep (a) the worst pixel's colour difference small and (b)
the pixels that can't have their own colour few: every pixel's colour is first taken to the
nearest of the 512; if no more than 256 are used, they are all kept (an exact result).
Otherwise a greedy choice, then swaps, minimises a cost over those colours, weighted by their
pixels: a colour not in the palette costs a lot (b) and its distance to what replaces it -
the nearest palette colour, or an even mix of two - more (a, growing steeply with the
distance).

Colours not in the palette are dithered, not just rounded: each is drawn as a mix of the two
palette colours whose mix comes nearest (with a penalty for mixing very different colours,
whose pattern shows), the proportion in 17 steps, through a 4x4 Bayer pattern (ordered
dithering, after Joel Yliluoma's: flat areas stay flat and nothing crawls as it scrolls).
Distances are in CIELAB.

Writes an indexed PNG (its palette the Next's colours as the hardware expands 3 bits to 8) and,
with --pal, the palette as the Next's 9-bit pairs (RRRGGGBB, 0000000B: NEXTREG 0x44's two
writes), 2 bytes a colour.  Prints how many pixels are exact and the largest difference.

Usage: tools/next_image.py IN OUT.png [--pal OUT.pal] [--colours N] [--mix-penalty P]
       [--no-dither]
"""
import argparse

import numpy as np
from PIL import Image

BAYER4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])
STEPS = 16  # a mix's proportion: 0-16 sixteenths (the 4x4 pattern's levels)


def expand3(v):
    """3-bit component -> 8 bits, as the Next's video does."""
    return (v << 5) | (v << 2) | (v >> 1)


# the 512 colours: index r << 6 | g << 3 | b
NEXT_RGB = np.array([[expand3(i >> 6), expand3((i >> 3) & 7), expand3(i & 7)] for i in range(512)], float)


def to_lab(rgb):
    """sRGB (0-255, ... x 3) -> CIELAB (D65)."""
    c = rgb / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    m = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ m.T / np.array([0.95047, 1.0, 1.08883])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


NEXT_LAB = to_lab(NEXT_RGB)


def nearest512(rgb):
    """Each colour's nearest of the 512 (in CIELAB): its index."""
    lab = to_lab(rgb.astype(float))
    out = np.empty(len(lab), int)
    for i in range(0, len(lab), 4096):
        d = ((lab[i:i + 4096, None, :] - NEXT_LAB[None]) ** 2).sum(-1)
        out[i:i + 4096] = d.argmin(1)
    return out


def choose(used, weight, colours):
    """The palette: up to 'colours' of the 512, chosen for the colours 'used' (indices into the
    512) with their pixel counts 'weight'.  The cost of a choice, over the colours used, by
    their pixels: 4 for each not in it (b), and (d/10)^2 + (d/10)^4 for its distance d to the
    nearest in it (a), plus the largest distance's (d/10)^2."""
    if len(used) <= colours:
        return list(used)
    d = np.sqrt(((NEXT_LAB[used][:, None] - NEXT_LAB[used][None]) ** 2).sum(-1))  # used x used
    w = weight / weight.sum()

    def costs(best):  # best: (used, n) distances - each column a choice's
        return (w[:, None] * ((best > 0.5) * 4.0 + (best / 10) ** 2 + (best / 10) ** 4)).sum(0) + \
            (best.max(0) / 10) ** 2

    # greedy, from the most used: add the colour that lowers the cost most
    sel = [int(np.argmax(weight))]
    best = d[:, sel[0]].copy()
    while len(sel) < colours:
        c = costs(np.minimum(best[:, None], d))
        c[sel] = np.inf
        k = int(np.argmin(c))
        sel.append(k)
        best = np.minimum(best, d[:, k])
    # swaps: one chosen for one left out, while the cost goes down
    for _ in range(20):
        ds = d[:, sel]
        order = np.argsort(ds, 1)
        d1 = ds[np.arange(len(d)), order[:, 0]]
        d2 = ds[np.arange(len(d)), order[:, 1]]
        now = costs(d1[:, None])[0]
        without = np.where(order[:, 0][:, None] == np.arange(len(sel))[None], d2[:, None], d1[:, None])
        best_swap = (now, None, None)
        out = set(sel)
        for c in [k for k in np.argsort(-(w * (d1 > 0.5))) if k not in out][:48]:
            t = costs(np.minimum(without, d[:, c][:, None]))
            j = int(np.argmin(t))
            if t[j] < best_swap[0]:
                best_swap = (t[j], j, int(c))
        if best_swap[1] is None:
            break
        sel[best_swap[1]] = best_swap[2]
    return [int(used[k]) for k in sel]


def dither(img_lab, pal, mix_penalty, do_dither):
    """Each pixel's palette index: a colour of its own, or the Bayer pattern between the best
    pair."""
    pal_lab = NEXT_LAB[pal]
    h, w, _ = img_lab.shape
    flat = img_lab.reshape(-1, 3)
    keys, inverse = np.unique(np.round(flat, 2), axis=0, return_inverse=True)
    inverse = inverse.reshape(-1)
    plan = np.empty((len(keys), 4))  # c1, c2, the threshold (sixteenths of c2), the mix's error
    ratios = np.arange(STEPS + 1) / STEPS
    for k, t in enumerate(keys):
        d = np.sqrt(((pal_lab - t) ** 2).sum(-1))
        if d.min() < 0.5 or not do_dither:
            plan[k] = (d.argmin(), d.argmin(), 0, d.min())
            continue
        near = np.argsort(d)[:12]  # (pairs among the 12 nearest)
        a = pal_lab[near][:, None, None, :]
        b = pal_lab[near][None, :, None, :]
        mix = a * (1 - ratios)[None, None, :, None] + b * ratios[None, None, :, None]
        err = np.sqrt(((mix - t) ** 2).sum(-1))
        spread = np.sqrt(((a - b) ** 2).sum(-1))[..., 0]
        cost = err ** 2 + mix_penalty * (spread ** 2)[:, :, None] * (ratios * (1 - ratios))[None, None, :]
        i, j, r = np.unravel_index(np.argmin(cost), cost.shape)
        plan[k] = (near[i], near[j], r, err[i, j, r])
    c1, c2, r = plan[inverse, 0].astype(int), plan[inverse, 1].astype(int), plan[inverse, 2]
    yy, xx = np.mgrid[0:h, 0:w]
    threshold = BAYER4[yy % 4, xx % 4].reshape(-1)
    return np.where(threshold < r, c2, c1).reshape(h, w), plan[inverse, 3]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("input")
    ap.add_argument("output", help="an indexed PNG")
    ap.add_argument("--pal", help="also the palette as the Next's 9-bit pairs, 2 bytes a colour")
    ap.add_argument("--colours", type=int, default=256, help="at most this many (default 256)")
    ap.add_argument("--mix-penalty", type=float, default=0.25,
                    help="how much mixing distant colours is avoided (default 0.25)")
    ap.add_argument("--no-dither", action="store_true", help="the nearest palette colour only")
    args = ap.parse_args()

    img = np.asarray(Image.open(args.input).convert("RGB"))
    h, w, _ = img.shape
    pix = img.reshape(-1, 3)
    n512 = nearest512(pix)
    used, count = np.unique(n512, return_counts=True)
    pal = choose(used, count.astype(float), args.colours)
    want = to_lab(pix.astype(float))
    if len(used) <= args.colours:  # every pixel's nearest of the 512 is in the palette
        lookup = {c: i for i, c in enumerate(pal)}
        out = np.array([lookup[c] for c in n512]).reshape(h, w)
        diff = np.sqrt(((NEXT_LAB[n512] - want) ** 2).sum(-1))
    else:
        out, diff = dither(to_lab(img.astype(float)), np.array(pal), args.mix_penalty, not args.no_dither)
    solid = (n512 == np.array(pal)[out].reshape(-1)).mean()
    # (a dithered pixel's difference: its mix's, what the eye sees)
    print(f"{w}x{h}: {len(used)} of the 512 used, {len(pal)} in the palette; "
          f"{solid * 100:.1f}% of pixels their nearest Next colour; "
          f"difference (CIELAB, from the colour asked for) mean {diff.mean():.1f}, largest {diff.max():.1f}")

    result = Image.fromarray(out.astype(np.uint8), "P")
    flat = NEXT_RGB[np.array(pal)].astype(np.uint8).reshape(-1).tolist()
    result.putpalette(flat + [0] * (768 - len(flat)))
    result.save(args.output)
    if args.pal:
        with open(args.pal, "wb") as f:
            for c in pal:
                r, g, b = c >> 6, (c >> 3) & 7, c & 7
                f.write(bytes([(r << 5) | (g << 2) | (b >> 1), b & 1]))


if __name__ == "__main__":
    main()
