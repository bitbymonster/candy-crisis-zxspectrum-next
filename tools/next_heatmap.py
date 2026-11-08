#!/usr/bin/env python3
"""Per-function T-state heatmap from a JNext --profile file, banks included.

JNext's tools/get-function-heatmap.pl joins on logical addresses, so code in different banks
at 0x4000 gets mixed up; this uses the physical page to pick the bank's symbols.

(From rainbowislands' tools/next_heatmap.py, for this game's banks: src/next_mem.h.)

Usage: tools/next_heatmap.py builddir/cc_next.map profile.dat [frames] [top] [--minus earlier.dat]
(record with: jnext --headless --load cc_next.nex --profile --profile-output profile.dat
 --benchmark N.  --minus: less a profile of the same run ended earlier - only the frames between
 the two, frames being their difference: play alone, without the loading and the title)
"""
import bisect
import collections
import re
import sys

args = sys.argv[1:]
minus = None
if "--minus" in args:
    i = args.index("--minus")
    minus = args[i + 1]
    del args[i:i + 2]
mapfile, prof = args[0], args[1]
frames = int(args[2]) if len(args) > 2 else 1
top = int(args[3]) if len(args) > 3 else 40
BANK_PAGES = {20: (40, 41), 21: (42, 43), 22: (44, 45), 23: (46, 47), 25: (50, 51),  # (src/next_mem.h)
              1048: (48,), 1049: (49,)}  # (the music's pages: PAGE_n as region 1000 + n)

syms = collections.defaultdict(list)  # region -> [(addr, name)]
for line in open(mapfile):
    m = re.match(r"(\w+)\s+=\s+\$([0-9A-Fa-f]+)\s*;\s*addr,\s*\w+,\s*\w*,\s*(\w+),\s*(\w+)", line)
    if not m:
        continue
    name, addr, module, section = m.group(1), int(m.group(2), 16), m.group(3), m.group(4)
    if name.startswith(("l_", "i_", ".")) or not (section.startswith(("code", "BANK_", "PAGE_"))):
        continue
    region = (int(section[5:]) if section.startswith("BANK_") else
              1000 + int(section[5:]) if section.startswith("PAGE_") else 0)
    syms[region].append((addr, name))
for r in syms:
    syms[r].sort()
page_region = {p: b for b, ps in BANK_PAGES.items() for p in ps}

t = collections.Counter()
total = 0
for path, sign in ((prof, 1), (minus, -1)):
    if not path:
        continue
    for line in open(path):
        f = line.split()
        if len(f) < 3:
            continue
        phys, logical, ts = int(f[0], 16), int(f[1], 16), sign * int(f[2])
        total += ts
        region = page_region.get(phys >> 13, 0)  # (banks at 0x0000, 0x4000 and 0xc000)
        lst = syms[region]
        i = bisect.bisect_right(lst, (logical, "￿")) - 1
        name = lst[i][1] if i >= 0 else "?"
        t[(region, name)] += ts
print("total %d T-states, %d per frame over %d frames" % (total, total // frames, frames))
for (region, name), ts in t.most_common(top):
    where = "page %d" % (region - 1000) if region > 1000 else "bank %d" % region if region else "main"
    print("  %-34s %-8s %8d per frame  %5.1f%%" % (name, where, ts // frames, 100.0 * ts / total))
