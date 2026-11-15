#!/usr/bin/env python3
"""Fail the Next build if the program leaves too little room for the stack.

The stack starts at 0xffe0 (REGISTER_SP), below the IM 2 vector table, and grows down towards
the end of BSS; z88dk checks neither, and an overlap shows up only as a crash at run time.
(From rainbowislands' tools/check_next_map.py.)
Usage: check_next_map.py <map file> <stamp file to write> [min stack bytes]
"""
import re
import sys

STACK_MIN = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x300

syms = {}
for line in open(sys.argv[1]):
    m = re.match(r"(\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
    if m:
        syms[m.group(1)] = int(m.group(2), 16)
end = syms["__BSS_END_tail"]
room = 0xbfe0 - end  # (main memory is 0x8000-0xbfff: src/next_mem.h)
print(f"{sys.argv[1]}: main memory's code {syms['__code_compiler_size']:#x} bytes, BSS ends "
      f"{end:#06x}, {room} bytes left for the stack")
for bank, org in ((3, 0xc000), (18, 0xc000), (19, 0xc000), (20, 0x0000), (21, 0x4000), (22, 0xc000), (23, 0xc000)):
    tail = syms.get(f"__BANK_{bank}_tail", org)
    print(f"  bank {bank} (at {org:#06x}): {tail - org} bytes, {org + 0x4000 - tail} free")
    if tail > org + 0x4000:
        sys.exit(f"error: bank {bank} ends at {tail:#x}, past {org + 0x4000:#x}")
# the music's (src/next_mem.h)
for name, org, size in (("PAGE_48", 0x6000, 0x2000), ("PAGE_49", 0x6000, 0x2000), ("BANK_25", 0x0000, 0x4000)):
    tail = syms.get(f"__{name}_tail", org)
    print(f"  {name} (at {org:#06x}): {tail - org} bytes, {org + size - tail} free")
    if tail > org + size:
        sys.exit(f"error: {name} ends at {tail:#x}, past {org + size:#x}")
# code that maps bank 5 over 0x4000-0x5fff to write the tilemap must not be there itself
for name in ("_draw_column_tiles", "_draw_falling_grays_end"):
    if name in syms and 0x4000 <= syms[name] < 0x6000:
        sys.exit(f"error: {name} at {syms[name]:#x}, within 0x4000-0x5fff (src/draw_column_asm.asm)")
if room < STACK_MIN:
    sys.exit(f"error: only {room} bytes left for the stack (need {STACK_MIN})")
open(sys.argv[2], "w").write(f"{room}\n")
