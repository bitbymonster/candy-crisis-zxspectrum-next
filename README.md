# Candy Crisis for the ZX Spectrum Next

A port of John Stiles' *Candy Crisis*, a falling-blobs puzzle game for two players (or one
against the computer), to the ZX Spectrum Next, written in C (z88dk/sdcc) and Z80N asm.

It is a conversion, not a copy of every pixel: the original runs at 640×480 in millions of
colours, the Next shows 320×256 in 256 at a time, and the screen is laid out again to suit
the Next's layers (Layer 2, the tilemap and the hardware sprites).  The game's rules, the
computer opponents and the music are kept.  `notes/design.md` has the plan.

**Status:** just started (see `notes/progress.md`).

## Sources and licence

* The game's source code is licensed under the GNU GPL, version 2 (the
  [SourceForge project](https://sourceforge.net/projects/candycrisis/) lists it as GPLv2).
  This port works from Iliyas Jorio's source port
  (<https://github.com/jorio/CandyCrisis>, also GPLv2), and is itself released under the
  GNU GPL version 2: see `LICENSE`.
* The exceptions are `lib/zxnet` (the WiFi download library) and `tools/net_test` (its test
  client and server), written for this port without any of the game's code and released under the
  MIT licence: see the `LICENSE` in each folder, so they can be copied into other projects.
* The artwork and music are copyright their respective owners, and are **not** in this
  repository.  They are converted at build time from a Candy Crisis checkout's
  `CandyCrisisResources/` directory (below).
* The S3M replayer (from the `s3mplay` project) is derived from 8bitbubsy's st3play, under the
  BSD 3-clause licence, which is compatible with the GPL; its notice is in `NOTICE`.

### Credits

* Original game: John Stiles
* Original artwork: Kate Davis, Leanne Stiles, Arnauld de la Grandiere, Bob Frasure, Ryan Bliss
* Music: Leanne Stiles, Lizardking, Armadon/Explizit, Leviathan/Nemesis, Jester/Pygmy, Siren,
  Sirrus, Scaven/FC, Spring, Timewalker, Jason/Silents, Chromatic Dragon, Ng Pei Sin
* Source port: Iliyas Jorio

## Requirements

* a Candy Crisis checkout, for its `CandyCrisisResources/` (by default
  `~/Developer/opensource/CandyCrisis`)
* Python 3 with `pillow` and `numpy` (`python3 -m venv .venv && .venv/bin/pip install pillow
  numpy`; Homebrew's `python3.14` here, as the default `python3` lacks SSL for pip)
* meson + ninja, SDL3 (the host build)
* lzsa (<https://github.com/emmanuel-marty/lzsa>) on the PATH, or rockfall's copy
  (`~/Developer/specnext/rockfall/dependencies/lzsa/lzsa`), for the compressed pictures
* z88dk at `/Users/ascii/Developer/specnext/z88dk` (the Next build)
* JNext, to test the Next build

The game will need a 2MB Next: the largest song alone is over half a megabyte.

## Building

```sh
meson setup builddir           # -Dresources=PATH if CandyCrisisResources/ is elsewhere
ninja -C builddir
```

Makes `builddir/cc_next.nex` (the Next) and `builddir/candycrisis` (the host build, SDL3), and
`builddir/pack.bin`, the data both read.  Converting the pictures takes about a minute.

So far: a one-player game against the computer, with each level's music and the sound
effects (on the Next only: on the AY chips, each player's on its own side, made from the
original's samples by `tools/sfx_ay.py`), from level 1 (`notes/progress.md`).

* Run the Next build in JNext: `/Applications/jnext.app/Contents/MacOS/jnext builddir/cc_next.nex`
* The settings file, `candy.ini` beside the `.nex`: `keys=`, `keys2=`, `joystick=`, `joystick2=`
  (written by the title menu's Settings page), and `force_hz=60` or `force_hz=50` for the Next's
  refresh rate (without it the machine's is left as it is; Settings' REFRESH switches between
  that and 60Hz, at once).
* Run the host build from `builddir` (it reads `pack.bin` there, or `$CC_PACK`).
  `CC_SCREENSHOT=file.bmp CC_SCREENSHOT_FRAME=n` writes frame n's picture and ends.
* `tools/screen_check.py` checks that both show exactly the same picture.
* `tools/music_check.py LEVEL...` checks that the Next plays each level's song during the game
  exactly as s3mplay's host build mixes it; `tools/game_load.py` measures how the game keeps up
  with the music; `tools/sfx_check.py` checks the sound effects.  They want a build that sets
  the refresh rate (`meson setup builddir60 -Dforce_hz=60`, or 50: over `candy.ini`'s), as
  JNext keeps the last one it ran at.
* `tools/sfx_ay.py --preview DIR` writes each effect's original and its AY version, for
  listening.

### The .nex

As rainbowislands' `.nex`, it loads itself: NextZXOS shows the loading screen (the
title picture, the NEX format's own 256×192 Layer 2 screen, so that other programs can show it
too) and loads a small loader (`tools/nex_stub.asm`), which copies the picture to the game's
screen and reads the game's banks from the file.  Here it then leaves the file open, and the game reads the rest of
it, the data pack (pictures, tiles and the songs), as it needs them, with NextZXOS's
esxDOS calls (`src/pack_next.c`).  Everything is in the one file, which must stay where it was
loaded from while the game runs.
