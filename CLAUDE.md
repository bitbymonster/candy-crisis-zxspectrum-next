# Working on the Candy Crisis port

A port of Candy Crisis to the ZX Spectrum Next (z88dk/sdcc C plus Z80N asm), with an SDL3
build of the same code for debugging.  `README.md` has the requirements and the licences;
`notes/design.md` has the plan, the screen layout and the memory sketch; `notes/progress.md`
what is done and how each part was verified.  Read those before changing an area.

Two sister projects hold most of what is known about the Next and the tools:
`../rainbowislands` (its `CLAUDE.md`: JNext testing, memory, sdcc's costs, the `.nex` loader,
the settings file) and `../s3mplay` (the music player this game uses).  Reuse their tools and
code rather than writing new ones, and keep a note here of anything that differs.

## Licence and sources

* The code is GPLv2 (`LICENSE`).  Code taken from the original keeps its meaning, and comments
  name the original's file and function (`players.c HandlePlayer`), so it can be compared.
* The artwork and music are **not** committed: the build reads `CandyCrisisResources/` from
  the original's checkout (`~/Developer/opensource/CandyCrisis`).  Nothing derived from them
  goes into the repository either (`gen/`, `builddir*/` are ignored).
* s3mplay's replayer is from st3play (BSD 3-clause): its notice goes in `NOTICE`, and stays with
  the code and any binary.

## The aim, and how it is checked

* **The rules play as the original's, tick for tick**; the look is the Next's own.  The logic
  is ported closely; the drawing, input, sound and menus are new.
* **Verify against the original, not by eye**: its own build, patched (in `tools/`) for fixed
  seeds, a recorded input script and a state dump every tick, is the reference; the host build
  replays the same input and compares each tick.
* **Replays must be deterministic**: no keyboard while replaying or taking screenshots, fixed
  seeds, and the logic stepped at 60 a second whatever the refresh rate.
* Commit after each verified step, saying what changed and how it was checked; update
  `notes/progress.md` in the same commit.

## Testing on the Next (JNext): from rainbowislands

* `tools/screen_check.py`: the host build's picture against JNext's screenshot of the `.nex`,
  pixel for pixel.  Run it after any change to the video on either side; it must say 0.
* A directly loaded `.nex` (`--load`) can read itself through esxDOS: JNext answers the stub's
  `F_READ` and the game's `F_SEEK` / `F_READ` on the handle the loader left open.

* `jnext --headless --silent --load X.nex --script S.jds --delayed-screenshot F.png
  --delayed-screenshot-frames N`, under a timeout (`perl -e 'alarm 120; exec @ARGV'`): JNext
  never exits by itself unless the script says `exit 0`.
* The `.nex` takes ~500 frames to load: screenshots before that show nothing.
* JNext keeps the last run's refresh rate (`~/.jnext/warm-start`), and follows only the
  program's own write to NR 0x05: a test must set the rate it wants.
* `--esxdos-stub-root DIR` serves a host folder to the `.nex`'s esxDOS calls (the settings
  file; and the `.nex` itself when it reads its own songs).
* `--map builddir/X.map` lets a script use `@_symbol`; `on execute`, `log` with the `C:` cycle
  count for timing; `--dac-trace` for the sound.
* Script files with `${...}` are best written with the Write tool, not a shell heredoc.

## z88dk / sdcc: from rainbowislands and s3mplay

* An apostrophe in an `__asm` block's comment, or `ex af,af'` in a `.c` file, breaks the
  preprocessor further down: reword, or put the code in `.asm`.
* Calling a `_banked` function without a declaration gives "error 101: too many parameters".
* sdcc has miscompiled simple C (signed 8-bit loops among others).  If something impossible
  happens, read the generated code (`zcc ... -S`).
* `int` is 16 bits: watch every intermediate value.  `uint32_t` arithmetic is library calls.
* A banked file's statics and constants are still in main memory (only code moves with
  `#pragma codeseg`).
* `-pragma-define:CLIB_MALLOC_HEAP_SIZE=0` when the stack is below the code.
* zsh does not split `$VAR` into words: `${=VAR}`.
* `ZXN_NEXTREG(reg, value)` pastes tokens: the value must be a plain literal.  Anything
  computed, even from constants (`(256 - TILE_Y0) & 0xff`), goes through `ZXN_NEXTREGA`.
* `z80_outp` needs `<z80.h>`; without a declaration sdcc says "too many parameters".
* The Python environment: `/opt/homebrew/bin/python3.14 -m venv .venv` (the default `python3`
  has no SSL, so pip cannot fetch).

## Performance

The music's mixer takes a large, fixed share of every frame, so the game must be cheap.
rainbowislands' `CLAUDE.md` "Performance" holds what was learned: measure first (in JNext,
with the profile tools there), count late frames not the average, avoid small C helpers and
wrappers in hot paths (each costs a frame set-up), and put hot loops in asm.

## Next hardware notes

* 320×256 Layer 2 is stored by columns (`x * 256 + y`), 32 columns per 8K page.  Its
  transparency is a colour value (NR 0x14), not an index.
* The tilemap's patterns can only be in bank 5 or bank 7's first 8K; at most 512 tiles.
* The sound: s3mplay drives the 8-bit DACs from a copper program (left B, right C, centre A+D).
