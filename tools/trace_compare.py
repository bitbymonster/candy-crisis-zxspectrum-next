#!/usr/bin/env python3
"""Compare two traces (tools/reference/trace.c's lines, one a tick): the original's and the
port's.  Prints the first tick where they differ, the fields that differ (a grid field as the
cells that differ, by x, y), and the line before; or that they are the same.

Usage: trace_compare.py REFERENCE PORT"""
import sys

GRID_FIELDS = 5  # (each player's grid, suction, charred, death, glow: 13 rows of 6)


def fields(line):
    out = {}
    player = "-"
    for part in line.split():
        if part == "|":
            continue
        if part.startswith("p") and part[1:].isdigit():
            player = part
            grids = 0
            continue
        if len(part) in (78, 156) and player != "-":
            out[f"{player}.grid{grids}"] = part
            grids += 1
            continue
        key = "".join(c for c in part if c.isalpha())
        out[f"{player}.{key}"] = part
    return out


def main():
    a = open(sys.argv[1], encoding="latin-1").read().split("\n")
    b = open(sys.argv[2], encoding="latin-1").read().split("\n")
    # (split at newlines only: splitlines() also splits at \x85 and \x1c-\x1e, which grid cells
    # can be; and the files end with a newline)
    a, b = [x for x in a if x], [x for x in b if x]
    for i, (x, y) in enumerate(zip(a, b)):
        if x == y:
            continue
        fx, fy = fields(x), fields(y)
        print(f"first difference at line {i} ({x.split()[0]})")
        names = ["grid", "suction", "charred", "death", "glow"]
        for k in fx:
            if fx.get(k) != fy.get(k):
                if ".grid" in k:
                    n = int(k[-1])
                    w = len(fx[k]) // 78  # (death: two hex digits a cell)
                    cells = [(j % 6, j // 6, fx[k][j * w:j * w + w], fy[k][j * w:j * w + w])
                             for j in range(78) if fx[k][j * w:j * w + w] != fy[k][j * w:j * w + w]]
                    print(f"  {k[:2]} {names[n]}: (x, y, original, port) {cells[:8]}")
                else:
                    print(f"  {k}: original {fx[k]}  port {fy.get(k)}")
        if i:
            print("previous line (the same in both):\n  " + a[i - 1][:300])
        sys.exit(1)
    if len(a) != len(b):
        print(f"the same for {min(len(a), len(b))} lines, then one ends: original {len(a)}, port {len(b)}")
        sys.exit(1)
    print(f"the same: {len(a)} ticks")


if __name__ == "__main__":
    main()
