#!/usr/bin/env python3
"""Link the game's .nex (the zcc command after --), then make the file NextZXOS loads: a V1.2
.nex with a Layer 2 loading screen (SCREEN: a 512-byte palette and 256x192 pixels by rows,
tools/build_assets.py) and one 16K bank, 87, holding its own loader (tools/nex_stub.asm,
assembled here), which the loader maps at 0xc000 and starts with the file left open (the
handle in C).  After that bank: the game's banks as zcc made them, which the stub reads in
itself, showing the picture meanwhile, before starting the game as NextZXOS would have.
Then the data pack (PACK: tools/build_assets.py's pack.bin), which the game reads from the
file, left open (src/pack.h): its offset in the file goes into the stub (offsets 4-7).
Everything is in the one file.  (From rainbowislands' tools/nex_link.py.)
Usage: nex_link.py OUT.nex SCREEN PACK Z80ASM -- zcc ..."""
import os
import subprocess
import sys
import tempfile

STUB_BANK = 87  # (pages 174-175: none of the game's)
BANK = 0x4000

out, screen, packf, z80asm = sys.argv[1:5]
assert sys.argv[5] == "--"
subprocess.run(sys.argv[6:], check=True)

game = open(out, "rb").read()
assert game[:4] == b"Next" and game[10] == 0, f"{out}: not a plain .nex"
present = [b for b in range(112) if game[18 + b]]
order = [b for b in (5, 2, 0) if b in present] + [b for b in present if b not in (5, 2, 0)]
assert len(game) == 512 + BANK * len(order), f"{out}: {len(game)} bytes, not as its header says"
assert STUB_BANK not in present, f"{out}: uses bank {STUB_BANK}, the stub's"
pic = open(screen, "rb").read()
assert len(pic) == 512 + 256 * 192, f"{screen}: not a 256x192 screen with its palette"

with tempfile.TemporaryDirectory() as tmp:
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "nex_stub.asm")
    binf = os.path.join(tmp, "nex_stub.bin")
    subprocess.run([z80asm, "-mz80n", "-b", "-O=" + tmp, "-o=" + binf, src], check=True, cwd=tmp)
    stub = bytearray(open(binf, "rb").read())
assert len(stub) <= BANK
# The picture's black, for round it: a pixel of its corner (the title picture's is black)
black = pic[512]
assert pic[2 * black] == 0 and pic[2 * black + 1] == 0, f"{screen}: its corner is not black"
pack_offset = 512 + len(pic) + BANK + BANK * len(order)
stub[4:8] = pack_offset.to_bytes(4, "little")
stub[8:10] = game[12:14]  # game_sp
stub[10:12] = game[14:16]  # game_pc
stub[12] = len(order)
stub[13:13 + len(order)] = bytes(order)
stub[125] = black
stub[128:640] = pic[:512]
stub += bytes(BANK - len(stub))

h = bytearray(512)
h[0:8] = b"NextV1.2"
h[8] = game[8]           # the RAM it needs
h[9] = 1                 # one bank: the stub's
h[10] = 1                # a Layer 2 loading screen, with its palette
h[11] = 0                # a black border, round the loading screen
h[12:14] = (0xc000 + BANK - 2).to_bytes(2, "little")  # (the stub sets its own)
h[14:16] = (0xc000).to_bytes(2, "little")
h[18 + STUB_BANK] = 1
h[135:138] = game[135:138]  # the core version it needs
h[139] = STUB_BANK       # mapped at 0xc000 at the start
h[140:142] = (1).to_bytes(2, "little")  # the file left open, its handle in C
data = bytes(h) + pic + stub + game[512:]
assert len(data) == pack_offset
open(out, "wb").write(data + open(packf, "rb").read())
