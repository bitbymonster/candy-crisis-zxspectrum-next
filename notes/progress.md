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

## 2026-11-03: the second milestone, the music measured, the MODs converted

* `tools/mod2s3m.py` converts the five MODs to S3M, to play as the original's replayer (ibxm)
  plays the MODs: PAL pitch, exact finetunes, ibxm's effect memories and its loader's rules.
  Checked with `tools/ibxm_compare.c` (ibxm, from the checkout, playing the MOD and its S3M side
  by side, every channel compared every tick, 100,000 ticks each): no difference in instrument
  or volume; pitch the same but during some portamentos, within 0.6%.  Song lengths the same to
  0.1s.  Their master volume set so that s3mplay plays them as loud, against ibxm, as the S3Ms
  (`tools/ibxm_render.c` renders the original's playing to a WAV).
* `tools/music_load.py` measures s3mplay's mixing time for each song to its end in JNext: 36-81%
  of a frame on average, a couple of frames at a time over 100% (absorbed by the ring: never
  late).  Table in `notes/design.md`.

## 2026-11-03: the third milestone, the game's logic, tick for tick

* `src/game/`: the original's game files, kept close to it (changes marked "(port: ...)"): the
  rules, the computer player, the falling, the grays, the chains, the scores, the opponent's
  moods, the next windows' animation, the win and loss sequences.  The drawing goes through
  `draw.h` (stubbed for now); `port.h` stands in for SDL.  Changed for the Z80: floating-point
  tables as constants (printed by the original's own expressions: `tweak.c`, `zap.c`,
  `opponent.c`), floating-point motion in whole numbers (`victory.c`, `grays.c`, `zap.c`), `long`
  where a score passes 32767, the seeds `uint32_t`, the computer player's board scores `int32_t`
  (wrapping as the original's 32-bit int), the character table `static const` without
  designated initialisers (sdcc gets them wrong).
* **The reference** (`tools/reference/`): the original, built from the checkout with hooks: the
  tick counter a count of passes of its main loop, fixed seeds, a game started at a level with
  the computer on both sides, or a "monkey" pressing keys at random against it, and a line of
  state written every tick (`trace.c`: both grids, suction, charring, death and glow, the
  pieces, the scores, the grays, the timers, the random seed).
* **Checked** (`tools/logic_check.sh`): the port, built for the host, against the original,
  every tick: all 12 levels, CPU against CPU with 3 seeds and the monkey against the CPU with 2:
  60 games, about 450,000 ticks, all the same.
* **Checked on the Z80** (`tools/z80_check.sh`): the same games with the port as sdcc compiles
  it (16-bit int), run by z88dk's Z80 simulator.  This found the computer player's scores
  overflowing 16 bits (it chose garbage after 3,083 ticks of level 1), and the character table.
  All 60 games then the same, every tick (about 2 minutes a game in the simulator).
* **The cost on the Z80** (simulator, drawing stubbed): level 1's whole game about 109,000
  cycles a tick for two computer players, but the computer player's decision when a new piece
  comes is the problem: on a level-11 mid-game board, which tries all 24 placements, 16-27
  million cycles (half a second or more at 28MHz).  One placement on such a board: the chain
  simulation (`TestTemporaryGrid`) 765,000 cycles, the scoring (`ScoreTemporaryGrid`) 223,000;
  most of it sdcc's frames for the recursive flood fill (each cluster walked twice from each of
  its cells), 16-bit indices and 2D indexing, and the scoring table copied to the stack at each
  call.

## 2026-11-03: the computer player's search, faster with the same results

The user: tick-for-tick identity is not required (best effort is enough), but speed-ups with
the same results are welcome.  So far all are exact (`tools/logic_check.sh`, and the Z80 check on
the hard levels, which try all 24 placements):

| Step (control.c, control_asm.asm) | Level-11 decision, mid-game board |
|---|---|
| as the original | 16-27 million cycles |
| a padded board (sentinel border, 8-bit indices); each cluster found once a pass | 4.6-5.7 million |
| the scoring in assembly | 2.6-3.6 million |
| the chain test in assembly (the board's pages aligned, a cell = page and index) | 1.8-2.2 million |
| the board copied straight into the padded copy, once a placement | 1.3-1.8 million |
| no chain test when the pair cannot make anything pop (the board's clusters found once a decision) | 1.0-1.5 million |

A placement is now mostly the scoring (about 32,000 cycles).  A decision still takes 2-3 frames
at 28MHz: next, either the scoring done incrementally (only the cells near the pair change), or
the decision spread over a few ticks (allowed: best effort), measured in the real game with its
music.
