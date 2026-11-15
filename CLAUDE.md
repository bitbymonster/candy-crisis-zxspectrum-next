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

## The game's logic (src/game) and its checks

* `src/game/` is the original's code, changed only where it must be, each change marked
  "(port: ...)".  Keep it so: a change to the rules is a change from the original, and the
  checks below will say so.  `tools/port/edit.py` has the helpers used to make the changes.
* **Every random number matters**: one generator serves the pieces' order, the computer player,
  the opponent's face, the bored blobs' blinks and the next window's jiggles.  A call left out
  (a "drawing" function that also restarts an animation with RandomBefore: `RefreshAll` ->
  `RefreshNext`) puts everything after it out of step.
* `tools/logic_check.sh [LEVELS] [SEEDS] [MONKEYS]`: the port (host build) against the original
  (`tools/reference/build.py`, from the checkout, with trace hooks), tick by tick, CPU against
  CPU and a key-pressing "monkey" against the CPU.  Run after any change to `src/game`.
  `tools/trace_compare.py REF PORT` shows the first difference.
* The computer player's search is spread over ticks (`control.c`, "the search spread"): a
  change from the original's timing, so the checks build with `-DPORT_AI_EXACT` (the whole
  search at once).  The spread one is checked by `$CC_CHECK_AI` in the host build (each decision
  against the whole search; `=all` shows each), with `$CC_LEVEL` and `$CC_AUTOPLAY`.
  On the Next it tries as many placements a tick as there is time for (`g_ai_tries` 0), so
  its decisions' ticks depend on timing: tests that compare with the host set `g_ai_tries` to 3.
* The checks run solitaire (`CC_TRACE_SOLO`, a fourth argument) and the tutorial to its end
  (`CC_TRACE_TUTORIAL`, a fifth); the port's side is built with `-DPORT_ORIGINAL_TEXT` (the
  tutorial's message about BREAK in the original's words, typed in as many ticks).
* `tools/z80_check.sh` (after logic_check.sh, which leaves the reference traces): the same with
  the port compiled by sdcc and run in z88dk's Z80 simulator: 16-bit int, sdcc's code.  About 2
  minutes a game.  It is what finds values passing 32767.  All of it is more than the simulator's
  64K: the tutorial's binary links control.c without the computer's decisions and hiscore.c
  without the high scores (`PORT_TRACE_NO_AI`, `PORT_TRACE_NO_HISCORE`), the others tutorial.c
  without the tutorial (`PORT_TRACE_NO_TUTORIAL`); a binary over 64K is reported.
* The simulator: `z88dk-ticks -mz80n` (the Z80N library multiplies with `mul`: as a plain Z80 it
  computes garbage), `-counter` large (it stops after 100M cycles, printing that number), and
  the test target's classic library: `fprintf` to stdout and `%02x` do not work, and a printf
  of many arguments goes wrong (`trace.c` prints a field at a time).

## Testing on the Next (JNext): from rainbowislands

* `tools/screen_check.py`: the host build's picture against JNext's screenshot of the `.nex`,
  pixel for pixel.  Run it after any change to the video on either side; it must say 0.  It
  holds the game between ticks to take it (`video_next.c g_vf_hold`): with the music the game is
  mid-tick at most frames.
* JNext scripts can set memory (`set mem[@_x] = 1`): `g_start_level`, `g_autoplay` (main.c)
  start a game anywhere, the computer on both sides.  `on frame once when ...` (not `when ...
  once`).  `press "key" for 1` is released before any code runs: `for 2` is about a frame.
* A directly loaded `.nex` (`--load`) can read itself through esxDOS: JNext answers the stub's
  `F_READ` and the game's `F_SEEK` / `F_READ` on the handle the loader left open.

* `jnext --headless --silent --load X.nex --script S.jds --delayed-screenshot F.png
  --delayed-screenshot-frames N`, under a timeout (`perl -e 'alarm 120; exec @ARGV'`): JNext
  never exits by itself unless the script says `exit 0`.
* The `.nex` takes ~500 frames to load: screenshots before that show nothing.
* `--delayed-screenshot-frames N` does not count the same frames as a script's `FRAME`: to see
  the state a script logs, take the picture in the script (`screenshot "/abs/path.png"`), and
  `exit 0` some frames later (exiting in the same frame leaves no file, or last run's).
* JNext keeps the last run's refresh rate (`~/.jnext/warm-start`), and follows only the
  program's own write to NR 0x05: a test must set the rate it wants (a build's `force_hz`), or,
  for the release build, the "machine's" rate in its script before the game reads it: `on
  execute @_main once do set nextreg[0x05] = 95 end` (60Hz; 91 50Hz.  A read straight after
  gives the old value).
* `--esxdos-stub-root DIR` serves a host folder to the `.nex`'s esxDOS calls (the settings
  file, `candy.ini`; and the `.nex` itself when it reads its own songs), read-only: add
  `--esxdos-stub-writable` for the game to write it (the settings menu's `config_save`).
* `--map builddir/X.map` lets a script use `@_symbol`; `on execute`, `log` with the `C:` cycle
  count for timing; `--dac-trace` for the sound.
* Script files with `${...}` are best written with the Write tool, not a shell heredoc.
* `press "key" for N`: one key at a time (of several pressed in the same frame only the first is
  held), and the Next's extended keys (the cursor keys, NR 0xB0) cannot be pressed at all: to
  test player 2's controls, copy player 1's codes into `g_keys[1]`.
* A script's conditions join with `and`, not `&&`.  `on execute @_f` is by logical address:
  for code in a page mapped over another's (the music's, at 0x6000), add `and nextreg[0x53] ==
  48`.
* `--wav-record` works headless, but starts some seconds in, and runs about 3% slow against
  `FRAME` (`tools/sfx_check.py` fits both).
* The game's seed is the raster line at the start, so any change to the loading changes the
  game played: compare speeds with `tools/game_load.py --seed` fixed (the default).

## z88dk / sdcc: from rainbowislands and s3mplay

* An apostrophe in an `__asm` block's comment, or `ex af,af'` in a `.c` file, breaks the
  preprocessor further down: reword, or put the code in `.asm`.
* Calling a `_banked` function without a declaration gives "error 101: too many parameters".
* Compile with -SO2: -SO3 miscompiled `players.c` (the blobs' joins all 0).
* sdcc has miscompiled simple C (signed 8-bit loops among others).  If something impossible
  happens, read the generated code (`zcc ... -S`).
* `int` is 16 bits: watch every intermediate value.  `uint32_t` arithmetic is library calls.
* A banked file's statics and constants are still in main memory (only code moves with
  `#pragma codeseg`).
* A library function a banked file calls (`strstr`, `memmove`...) is linked into main memory:
  write the loop in the file instead when main memory is short.
* Each function of a switchable bank has an 8-byte stub in main memory (`tools/far_stubs.py`).
  Bank 19's files call each other directly (`--group 38`), and a file's comment `far_local: NAME
  ...` lists functions only its bank calls, which get no stub.
* `-pragma-define:CLIB_MALLOC_HEAP_SIZE=0` when the stack is below the code.
* zsh does not split `$VAR` into words: `${=VAR}`.
* sdcc has no `#pragma once` (use guards), refuses a typedef repeated (C11 allows it), and gets
  designated initialisers in an array of structs wrong (`{ .picture=-1 }`: use positional ones).
  A large `const` table local to a function is copied onto the stack at each call: make it
  `static const`.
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

## The music (src/s3m, src/music_*): from s3mplay

* `src/s3m/` is s3mplay's replayer, mixer and loader (its commit 4950a91), changed only where
  the game needs it, each change marked "(candycrisis: ...)".  A fix there belongs in s3mplay too.
* The line interrupt mixes, with the music's pages mapped over the game's (`next_mem.h`), on its
  own stack, interrupts on.  **The Next's hardware IM 2 is a daisy chain**: an interrupt stays in
  service until a `RETI`, and can't come again before - so the interrupt does a `RETI` to itself
  before it mixes (`music_isr.asm isr_reti`), or the next half's waits and the copper plays a
  frame twice (not counted as late: only the DAC comparison shows it).
* `tools/music_check.py LEVEL...` (the Next's DAC writes in play against s3mplay_host's) after
  any change to the music or the interrupt (LEVEL 0: the menu's title song, at its own 15kHz);
  `tools/game_load.py` for the game's speed with it; `tools/menu_load.py` for the menu's (its
  time, and whether each frame shows a new tick: an average with time to spare can still miss
  frames).
* The game's clock (`g_mus_halves`) is counted at line 240 only, so ticks come due at the frame's
  start, with a whole frame before the sprites go up.
* The pack's songs are prepared (`tools/s3m_prep.py`): samples 8-bit unsigned, cut at their
  loops' ends, `song.used` in the header ("CC" at 0x36), so the loader only copies and pads them
  (s3mplay reads the original files).  `tools/s3m_prep.py --check SONGS...` after any change to
  it or to `s3m_load.c`: each prepared song must load to the same memory as its original.
* `tools/music_check.py 0` needs s3mplay's `MIX_HALF_MAX` 128 (its host build: a half of 127).
* Compiling the music's files: `next_cc.sh --fast` (speed, as s3mplay) and `--bss=SECTION`
  (their globals in their page: sdcc's `--dataseg` moves only initialised ones).
* The pack's reads make the music quiet (`pack_next.c`, `music_quiet`) until the next `video_frame`:
  the song is not mixed (its loader uses the post table) and the clock stops, but the interrupt
  runs on, playing the AY's effects and the samples.  The interrupts are off only inside each
  esxDOS call, as DivMMC is over the bottom 16K then, where the interrupt maps its pages.
* The sound effects (`src/sound_play.h`): AY tables made by `tools/sfx_ay.py`, played by the
  interrupt; kLoss and kVictory sampled, through the DACs.  `tools/sfx_check.py` after any change
  to them (the AY's against a model of the player, `--inject` for the middle chip's, which the
  game seldom plays; `--pcm loss|victory` the samples' bytes).

## Versions (as rainbowislands')

* A build's version is X.Y.Z, from git at build time (`tools/version.py`, through meson's
  `vcs_tag` into `version.h`, rewritten only when it changes; the menu shows it at its foot, on
  the left, for 2 seconds the first time it opens, `menu.c`):
  * on a branch `release_X_Y`: X and Y from its name, Z the commits since the tag `vX.Y.0`;
  * on `main` (or any other branch): 0.0.Z, Z the commits since the first; 0.0.0 without git.
* `tools/make_release.sh X Y` begins a release: the annotated tag `vX.Y.0` on main's last
  commit, and the branch `release_X_Y` from it, checked out (nothing pushed).  A release's
  fixes are commits on its branch: its Z counts them.
* Uncommitted changes don't show in the number: rebuild from a clean tree for a release.
* `CC_DEV` (`dev.h`, the same way: `version.py --dev`) is 1 in a 0.0 build and 0 on a release
  branch, from the branch name alone.  Test settings left out of releases go under `#if CC_DEV`
  (`config.c`: `level=N` starts the one-player games at level N; `ending=1` shows the end of
  the game's pictures at the start, before the menu).  They are not in `config.c`'s table, so
  `config_save` keeps their lines.  Include `dev.h` only where needed.

## Next hardware notes

* 320×256 Layer 2 is stored by columns (`x * 256 + y`), 32 columns per 8K page.  Its
  transparency is a colour value (NR 0x14), not an index.
* The tilemap's patterns can only be in bank 5 or bank 7's first 8K; at most 512 tiles.
* The sound: s3mplay drives the 8-bit DACs from a copper program (left B, right C, centre A+D).
