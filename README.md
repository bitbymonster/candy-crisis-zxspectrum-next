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
* The artwork and music are copyright their respective owners, and are **not** in this
  repository.  They are converted at build time from a Candy Crisis checkout's
  `CandyCrisisResources/` directory (below).
* The S3M replayer (from the `s3mplay` project) is derived from 8bitbubsy's st3play, under the
  BSD 3-clause licence, which is compatible with the GPL; its notice will be kept in `NOTICE`.

### Credits

* Original game: John Stiles
* Original artwork: Kate Davis, Leanne Stiles, Arnauld de la Grandiere, Bob Frasure, Ryan Bliss
* Music: Leanne Stiles, Lizardking, Armadon/Explizit, Leviathan/Nemesis, Jester/Pygmy, Siren,
  Sirrus, Scaven/FC, Spring, Timewalker, Jason/Silents, Chromatic Dragon, Ng Pei Sin
* Source port: Iliyas Jorio

## Requirements

* a Candy Crisis checkout, for its `CandyCrisisResources/` (by default
  `~/Developer/opensource/CandyCrisis`)
* Python 3 with `pillow` (`python3 -m venv .venv && .venv/bin/pip install pillow`)
* meson + ninja, SDL3 (the host build)
* lzsa (<https://github.com/emmanuel-marty/lzsa>) on the PATH, for the compressed pictures
* z88dk 2.4 at `/Users/ascii/Developer/specnext/z88dk-2.4` (the Next build)
* JNext, to test the Next build

The game will need a 2MB Next: the largest song alone is over half a megabyte.

## Building

Not yet: the build is the first milestone in `notes/design.md`.
