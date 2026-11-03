# Progress

## 2026-11-03

* Repository started: GPLv2 `LICENSE`, `README.md`, `CLAUDE.md`, and the plan in
  `notes/design.md` (from a survey of the original's source and resources, and of what
  rainbowislands and s3mplay already do on the Next).

## 2026-11-03: the first milestone, a level's screen

* `meson.build`: the asset converter, the host build (SDL3) and the Next build (z88dk), as
  rainbowislands' (`tools/next_cc.sh`, `next_image.py`, `check_next_map.py`, the `.nex`'s own
  loader).
* `tools/build_assets.py` reads `CandyCrisisResources/` and makes the data pack: each of the 13
  levels' screens (the backdrop letterboxed and the panels drawn in, ordered-dithered to 256 of
  the Next's colours, ten LZSA2 pieces) and the blobs (the red blob's 28 frames at 16×16, four
  4-bit tiles each, and a palette for each of the seven colours).  About 70 seconds.
* **The data pack is in the `.nex` and read from it while the game runs.**  `tools/nex_link.py`
  appends it after the game's banks; the loader (`tools/nex_stub.asm`) no longer closes the file,
  and leaves its handle and the pack's offset at the start of its page (174); the game reads them
  there (`pack_next.c`) and seeks and reads with esxDOS `F_SEEK` / `F_READ` (the ROM in and DivMMC
  automapping on for each call, as rainbowislands' `config.c`).  So the songs can be read the same
  way.
* `main.c` shows level 2's screen with a made-up arrangement of blobs on both boards, each
  joined to its neighbours of the same colour.
* Checked: `tools/screen_check.py` compares the host build's picture with JNext's screenshot of
  the `.nex` (headless, frame 900): all 81,920 pixels the same.  So the host's model of the layers
  (the tilemap's scroll, palette offsets, transparency; Layer 2 by columns) is the hardware's.
