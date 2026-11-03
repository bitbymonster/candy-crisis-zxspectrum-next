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
room = 0xffe0 - end
print(f"{sys.argv[1]}: code {syms['__code_compiler_size']:#x} bytes, BSS ends {end:#06x}, "
      f"{room} bytes left for the stack")
if room < STACK_MIN:
    sys.exit(f"error: only {room} bytes left for the stack (need {STACK_MIN})")
open(sys.argv[2], "w").write(f"{room}\n")
