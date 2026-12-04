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

## 2026-11-03: the fourth milestone begun: the game plays on the Next

* `src/draw.c`, the display: the original's drawing functions on the Next's layers.  A board's
  surface is tiles (snapped to the 8-pixel grid, where half a cell is); its sprite surface a list
  of sprites, cleaned by the original's own CleanSpriteArea calls; what is drawn there within 2
  pixels of the grid goes to the tiles (a bounce's squash).  The falling pair and the next windows
  are sprites of their own; the scores and the stage the original's digits as tiles; the gray
  monitor tiles.  Not yet: the hint glow, shadows, the bomb's blast, the floating chain scores,
  the opponent, the texts of a round won.
* The panels' labels: the score's "Score" is the original's picture (its '!' and '"') cut to its ink and scaled to 32x16, four more font glyphs after the extras (`FONT_SCORE`), so a score of up to 8 digits; a 9-digit one gets a 3-glyph label (24x16, the E is lost) and a 10-digit one the font's own 2 (`s_panel`); the stage says "STAGE" in the font's letters.  (At 24 wide the E was lost.)  Checked: `screen_check.py` 0 (level 3, solitaire, two players).
* The font's 8: halved, its 2-row waist was the outline's blend, darker than the fill beside it, and it read as a 0; `extras_asset` gives it the fill's colour.
* Assets: the grays (made opaque from their alpha), the bombs, the original's digits at 8x16;
  16 palettes (the 7 colours, 7 charred, grays and bombs, digits) for the tiles and the sprites
  alike; 68 sprite patterns.  The screens are cached by their pictures' digest (a build ~5s).
* Sprites in the video layer, on the Next and in the host model (clipped to the boards' rows).
* Input: O/P or the cursor keys, Q, SPACE or up to rotate, A or down to drop; a Kempston
  joystick; the same and Z/X in the host build.
* `src/main.c`: a one-player game against the computer from level 1, a lost game continued as
  the original does on a yes; started again when it ends.
* The Next's memory: the game's code in banks 20 (at 0x0000), 21 (0x4000) and 22 (0xc000), all
  mapped for good; main memory 0x8000-0xbfff.  The banks' constants with their code
  (`--constseg`); the computer player's search pages in bank 5 past the tiles.  (Since: below.)
* Checked: screenshots of the host build and of the Next's in JNext (the computer's chain popping
  into chunks, scores, next windows); in JNext 597 game ticks in 600 frames (a few late frames,
  the computer's decisions, without music).  `tools/logic_check.sh` still all the same.

## 2026-11-04: the play on the Next put right (the user's first look)

* What was wrong, and why: the chunks of a pop left blobs behind on the tiles (the port's
  SDLU_AcquireSurface did not restore the surface acquired before, so a release drew later blobs
  into the wrong surface: now a stack, `DrawAcquire`/`DrawRelease`); blobs did not join sideways
  (sdcc's -SO3 miscompiled `players.c`: the suction all 0 - back to -SO2); the grays were opaque
  white squares (their alpha the wrong way round); a pop slowed the game to a crawl (each chunk
  sprite searched the lists to clean them; now the boards' sprite lists begin again each tick,
  as everything the original draws on the sprite surface it draws again each tick, and
  `CleanChunks` does nothing).
* Changes from the original, for the Z80: two chunks a popped blob, not six (zap.c: the time,
  and the sprites).  (The coordinates' two thirds as x 85 / 128: wrong, see below.)
* A bounce or a losing board, where the original draws the board's picture on the sprite surface
  and the column's blobs again over it: those blobs as tiles, snapped to the grid.
* The memory: -SO2 made the code bigger, so the code at 0xc000 is now switched: bank 22
  (`control.c`, `tweak.c`, `random.c`, `score.c`) and bank 23 (`level.c`, `victory.c`,
  `hiscore.c`), each function reached through a stub in main memory (`tools/far_stubs.py`,
  `src/far_call.asm`: maps the bank, calls, maps back what was there).
* The sprites' attributes uploaded by an `outi` loop; a tile written with bank 5 mapped in and
  bank 21 back directly.  A pop now costs at most ~410K cycles a frame (`tools/next_heatmap.py`).
* `tools/screen_check.py` now compares a game in play: the JNext script takes the screenshot and
  logs the tick and the seed; the host build (`$CC_SEED`) runs that seed to that tick.
* Checked: `tools/logic_check.sh` all the same; `tools/z80_check.sh` all the same (61 games);
  `tools/screen_check.py` 0 pixels different at ticks 19, 79, 259, 643, 647, 656, 955, 1413
  (the computer's chain popping), 1949 and 2807.

## 2026-11-04: the opponent's face

* Each level's screen asset now holds its opponent's 15 faces (`PICT_5000` + the type: 5 for
  each of 3 moods), cut out by their outline (`PICT_5100`'s first row: the original shows a square
  of its own backdrop), shrunk to 48x48 and laid over this screen's backdrop there, quantised
  with the screen (one palette).  On the Next they are unpacked with the screen into pages 30-34
  (3 to a page), and `video_opponent` copies a face into Layer 2 (48 columns of 48 bytes) when
  `DrawOpponent`'s frame changes.  Layer 2 rather than 8-bit sprites: the 16 palettes of the
  4-bit sprites fill the sprite palette, and a face over the backdrop costs no sprites at all.
* The glows (`PICT_5100`'s other rows, the panic's yellow): later, with the effects.
* Main memory was full: the video's set-up and loading (`src/video_load_next.c`) moved to the
  switchable bank 23; main memory has 1650 bytes for the stack.
* Checked: `tools/screen_check.py` 0 pixels different at ticks 156, 952, 1410; in JNext the face
  changes as the original's `UpdateOpponent` says (a glance, the blink's three frames 3 ticks
  apart).

## 2026-11-04: blobs shown by halves, put right

* On the Next (and, unnoticed, in the host build) a settled blob often showed only its top half.
  Not sdcc's code (`video_tile`, `s_frame_tiles`, `s_clear_tiles` read and right): the two
  thirds of the coordinates as x 85 / 128 is 1/384 short, so from the ninth cell down a rect's
  top was a pixel high, and clearing the tiles under a blob took the row above too - the bottom
  half of the blob just drawn there.
* Now floor(2v / 3) exactly, as the original: `src/draw_asm.asm` on the Next (the Z80N's `mul`,
  no division; checked against floor(2v / 3) for every v from -768 to 767), plain C on the host.
* `$CC_CHECK_TILES` in the host build: each frame, every blob's or gray's top half on the boards
  with its bottom half beneath it, else (for 60 frames) the frame and place are reported.
* Checked: before, every seed tried failed it at frame 703; after, seeds 1-12 run 20000 frames
  without a report; `tools/screen_check.py` 0 pixels different at ticks 653, 1410, 2800.


## 2026-11-08: the music in the game (milestone 5 begun)

* `src/s3m/`: s3mplay's replayer, mixer and loader (its commit 4950a91), changed where the game
  needs it ("candycrisis:"): the song at a fixed address, the replayer's code swapped in for its
  ticks, `FastMusic`'s tempo (x1.3), the loader reading the pack.  `NOTICE` has st3play's licence.
  The 15 songs are in the pack (`build_assets.py`: the MODs through `mod2s3m.py`); 4.9MB in all.
* **The music is played by the line interrupt** (`src/music_isr.asm`), whatever the game is
  doing: at line 240 it sends the copper the frame's first half and puts up the sprites the game
  has finished; at line 240 - lines/2 the second half; then it maps the music's pages over the
  game's (`next_mem.h`: volume tables, data page, mixer page; the samples at 0xc000), switches to
  its own stack in its data page, turns interrupts on and mixes the ring full, and maps the
  game's pages back.  Main memory keeps only the interrupt and the starting and stopping
  (`music_next.c`); the set-up and `ChooseMusic` are in bank 23 (`music_far.c`), the engine and
  the loader in pages of their own (`music_engine.c`, `music_load.c`).  A song is loaded when
  a level changes (as the original's `ChooseMusic`), unless it is the one loaded already; the
  pack's reads stop the music, and `video_frame` starts it again.
* **The game's clock is the interrupt's count of half frames**: a tick each 60th of a second at
  50Hz or 60Hz, at once if the game is behind, up to 5 ticks; more are let go
  (`video_frame`).  The sprites go up at line 240 from the last finished tick, so a slow tick
  never shows a half-made set.
* What went wrong on the way: the Next's hardware IM 2 keeps an interrupt in service until a
  `RETI`, so the next half's interrupt waited while a long mix ran past its line, and the copper
  played a frame twice, not counted as late.  Found by the DAC comparison (one frame behind
  s3mplay_host from 1.4s into level 3's song); fixed by a `RETI` before mixing.  Before that the
  stack: the mixing on the game's stack left 154 bytes; on its own, 232 (the game itself reaches
  590 bytes deep; main memory has ~850 for it).
* **Checked**: `tools/music_check.py` (new): the game's DAC writes in JNext, computer against
  computer, against s3mplay_host's mixing of the level's song: levels 1, 2, 3, 5, 6, 10, 11, 12 at
  60Hz and 1, 2, 3, 5, 10, 11 at 50Hz, 30 seconds each (380,000-465,000 samples): all the same,
  none late.  `tools/screen_check.py` 0 pixels different at 8 points at 50Hz and 60Hz (it now holds
  the game between two ticks for its picture: with the music the game is mid-tick at most frames).
  `tools/logic_check.sh` all the same.
* **The game's speed with its music** (`tools/game_load.py`, new: JNext at 60Hz, a minute from a
  second after each level's song starts; speed = ticks run against 60 a second; late = ticks begun
  after they were due; most = the most ticks due at once):

  | Level (song) | computer v computer: speed, late | the computer alone (left idle): speed, late |
  |---|---|---|
  | 1 (128, MOD) | 100%, 6% | 96%, 6% |
  | 2 (129) | 85%, 49% | 90%, 32% |
  | 3 (130) | 53%, 66% | 81%, 39% |
  | 4 (131, MOD) | 91%, 33% | 90%, 13% |
  | 5 (132) | 66%, 64% | 85%, 35% |
  | 6 (133) | 68%, 50% | 86%, 23% |
  | 7 (134) | 72%, 57% | 86%, 24% |
  | 8 (135) | 80%, 49% | 87%, 15% |
  | 9 (136) | 71%, 58% | 82%, 29% |
  | 10 (137) | 41%, 85% | 81%, 45% |
  | 11 (138) | 47%, 90% | 72%, 57% |
  | 12 (139, MOD) | 77%, 68% | 82%, 30% |

  "Most" reaches 12 ticks (the measure's cap) on most levels: single ticks of 8 frames and more.
* **Where the time goes** (JNext's profiler, 30 seconds of computer against computer):
  * level 10: the music 65% of the machine (mixing 64%, the interrupt and sprites 1%), the game
    34%, idle 0.6%.  The game's largest: `KillBlobs` 4.3%, `DropBlobs` 2.5%, sdcc's frame set-up
    (`__sdcc_enter_ix`) 2%, the tile drawing (`s_frame_tiles`, `s_clear_tiles`, `video_tile`)
    5%; the computer player's search under 2%.
  * level 3: the music 89% in that stretch (s3mplay measured song 130 at 81% on average), the
    game 11% (about 50,000 cycles a frame), idle nothing.
  So the game costs ~100,000-300,000 cycles a tick when things move (pops, falls, chains), and
  has 50,000-170,000 a frame.  Next: the user's call between making the music cheaper (s3mplay's
  fixed cost, the rate) and the game's ticks (the drawing of what moves; ticks run without
  drawing when behind; the chunks and falls drawn less often).

## 2026-11-08: the music mixed at 8kHz

* Every song is mixed at about 8kHz in the game (`music_engine.c s_set_rate`: 134 samples a frame
  at 60Hz, 8040Hz; 160 at 50Hz, 8000Hz), not s3mplay's 11kHz (9.6kHz past 12 channels): the
  mixing's time is the game's.  (The user: a coming Next core removes many wait states, about 30%
  faster, not yet in JNext.)
* Checked: `tools/music_check.py` (s3mplay_host at the same rate, `-r -n`): levels 1, 2, 3, 5,
  10, 11 at 60Hz and 1, 3, 10, 11 at 50Hz, all the same, none late.
* The game's speed (`tools/game_load.py`, as before; 11kHz's in brackets):

  | Level | computer v computer | the computer alone |
  |---|---|---|
  | 1 | 100% (100) | 96% (96) |
  | 2 | 91% (85) | 93% (90) |
  | 3 | 85% (53) | 94% (81) |
  | 4 | 93% (91) | 91% (90) |
  | 5 | 74% (66) | 88% (85) |
  | 6 | 73% (68) | 86% (86) |
  | 7 | 81% (72) | 87% (86) |
  | 8 | 85% (80) | 87% (87) |
  | 9 | 78% (71) | 85% (82) |
  | 10 | 50% (41) | 82% (81) |
  | 11 | 59% (47) | 80% (72) |
  | 12 | 82% (77) | 83% (82) |

## 2026-11-08: the computer's search spread over ticks; the controls sampled by the interrupt

* **The search** (`control.c`, "(port: the search spread over ticks)"): `ChooseAIDestination`
  sets up as the original (the shuffle's random numbers) and also draws the final pick's number
  then (no test draws any, so the random numbers keep the original's order); `AIControl` then
  tries 3 placements a tick (`AI_TRIES_A_TICK`: a count, so the host and the Next do the same)
  until all are done, picks as the original, and starts moving a tick later.  The pair's colours
  are kept from the start (a magic pair's change as it falls: found by the check below).  The
  search's state is bit masks: 34 bytes of main memory.  The checks against the original build
  with `-DPORT_AI_EXACT` (the whole search at once, as before).
* **The controls** (`input_next.c`): the interrupt samples them at line 240 each frame, and a
  control seen down counts as down at the next tick's `CheckKeys`: a tap between two slow ticks
  is no longer lost.  (Not the game's moves in the interrupt: they would race with the tick it
  interrupts.)
* Checked: `$CC_CHECK_AI` (host: each spread decision against the whole search on the same board
  and numbers): 36 games, levels 1-12, seeds 1-3, computer against computer, 20,000 frames each:
  4,309 decisions, all the same.  `tools/logic_check.sh` all the same; `tools/screen_check.py` 0
  pixels at 3 points at 60Hz and 1 at 50Hz.  One-frame taps of rotate in JNext (level 10, the
  left player's falling piece): 20 of 20 turned it, against 20 of 23 before.  The stack's deepest
  point (levels 5 and 11): 156 bytes above the data (773 for it).
* The game's speed (`tools/game_load.py`, computer against computer, 60Hz): levels 10 and 11 from
  50% and 59% to 57% and 61%; the rest within a few % (the search was under 2% of the time on
  average: it was its stalls that mattered).
* **What stalls now**: the tick lengths in level 10 (computer against computer, a minute): 57% a
  frame or less, 24% 1.5-2 frames, 19% longer, up to 10 frames.  The longest are all in
  `kZapBlobs` and `kKillBlobs` (a pop and its chunks flying): the next thing to make cheaper.

## 2026-11-08: Layer 2 double-buffered for a level's screen

* The user saw a new level's screen being unpacked over the old one, in the old palette.  Now
  Layer 2 has a second screen at pages 214-223 (banks 107-111, the loading screen's, free once the
  game has started; the songs' far memory now ends at page 213, still 158 pages): a level's
  screen and its faces are unpacked into the screen not shown, its palette into Layer 2's palette
  not in use, then at line 240 both are shown at once (NR 0x12 and NR 0x43 bit 2;
  `video_load_next.c video_load_screen`).  The opponent's faces go into the screen shown.  The
  song loader's test of the RAM's size (page 223 against 95) now puts its byte back: it was a
  pixel of the second screen.
* Checked: in JNext, the right player made to lose on level 1 (a JNext script fills its middle
  column), the left left alone, so that the game goes on to level 2: a screenshot each frame
  through the change, against level 1's last and level 2's first: frames 1431-1446 (the loading)
  all level 1's picture, frame 1447 on all level 2's, none between.  `tools/screen_check.py` 0
  pixels at 2 points at 60Hz and 1 at 50Hz.

## 2026-11-09: Sound effects: AY for most, samples for victory and defeat

* **The two samples**: kLoss and kVictory, which the original plays just after
  `ChooseMusic(-1)`.  Converted to 8kHz (`tools/sfx_ay.py pcm`: low-passed, at the original's
  gain 0.7) and kept in pages 207-213 (the songs' far memory now ends at 206), loaded once by
  `music_init`.  The music's engine plays them through the DACs when there is no song
  (`music_engine.c s_pcm_half`), so they cost less than a song does.
* **The other 15, on the AY chips**: made automatically by `tools/sfx_ay.py` from the WAVs.
  * For each 60th of a second it takes the loudness (the volume, about 3dB a step), the pitch
    by autocorrelation (the shortest strong repeat, to avoid octave errors) and how noisy it is
    (the noise generator and its period), in 3 bytes a frame.  `--preview DIR` renders them
    beside the originals, for listening.  The user listened and found them "good enough to
    start with".
  * The tables (1.2K) go in the ring's page after its slots (4K free there).
  * The player (`sfx_engine.c`, `sfx_frame.asm`, in page 48) runs at each line 240 with the
    mixing.  The left player's effects go on AY 0 (heard left), the right's on AY 1 (right),
    `PlayMono`'s on AY 2 (both): each chip mono, then panned by its selection.  The same effect
    again on a chip restarts it, as in the original; otherwise it takes a free channel, or the
    one furthest through.  `PlayStereoFrequency`'s pitch plays it faster and higher by 1 +
    freq/16, as the original's `CMVoice_SetPitch` does.
  * The game asks through a queue in main memory (`sound_play.h`; `sound_next.c`, in bank 21).
    `music_halt` silences the chips while the pack is read.
* **Its cost**:
  * In C, the player took about 15,000 cycles a frame, a third of it with nothing playing: the
    port writes are slow, and sdcc's code over nine voices was slower.  That cost the game 3-5
    points of speed.
  * Now the chip loop is asm (`sfx_frame.asm`, the periods scaled with `mul`), and only the
    registers that change are written: 5,100 cycles a frame (median), about 1%.
  * The game's speed against the last commit, with the same seed (`tools/game_load.py --seed`,
    new: the seed is the raster line at the start, so any change to the loading changes the
    game played): levels 3, 10 and 11 at 84.7%, 55.9% and 65.5%, against 85.5%, 56.4% and
    66.7%.  The music was never late.
* **Main memory**: there was 4 bytes over the stack's minimum, so `video_load_next.c`'s 512-byte
  palette buffer moved to the scratch pages (sprite patterns read through there too).  The
  stack now has 1,224 bytes.  Page 48 is at 7,487 of 8,192.
* **Checked** (`tools/sfx_check.py`, new):
  * The AY effects: computer against computer with the music silenced, JNext's sound recorded
    and the queue logged at line 240, against a model of the player rendered through
    `sfx_ay.py`'s AY.  Compared by each side's loudness a frame (rank correlation, as JNext's
    volume curve is flatter than the model's).
    * 60Hz, levels 3, 6, 8, 10 (20-60 seconds, 85-330 effects including squishes, whistles
      and bounces): 0.984-0.997 each side.
    * 50Hz, level 6: 0.971.
    * Against the other side's effects: under 0.09.
  * The samples: the round ended by a filled column; every byte of the sample, in order, in
    all four DACs' writes, kLoss and kVictory, at 60Hz and 50Hz.
  * `tools/music_check.py`: levels 1, 2, 3, 5, 10, 12 the same as s3mplay's host.  Level 6
    differs, as it did before this change (the checker's alignment on that song's start, by
    the look of it: to look at).
  * `tools/screen_check.py`: 0 pixels on all three builds.
* JNext's recording runs about 3% slow against its frame count at "60Hz" (a game frame is
  1.032 60ths of the WAV; 1.0125 at 50Hz), and starts some seconds in.  The checker fits both.

## 2026-11-09: Sound effects in up to three parts (a channel each)

* The user's idea: more than one tone for an effect.  `tools/sfx_ay.py partials`:
  * A frame whose spectrum is mostly its strongest few peaks (60% of the energy within their
    main lobes) is played as those peaks alone: a tone each, no noise, their volumes sharing
    the frame's loudness.  Any other frame keeps the one-part analysis as its first part, and
    the extra parts are the strongest peaks that aren't harmonics of its tone.
  * Each part follows the peak nearest its last frequency.
  * Measured by `spectral_distance`: the mean dB difference over 32 log-spaced bands,
    100Hz-8kHz, ignoring anything 35 dB below the loudest.  A part is kept if it brings the
    distance 8% nearer the original's than the version without it.
  * 10 of the 15 effects now have 2 parts, none 3 (the third never gained 8%).  The distances,
    one part against two: chime 8.6 / 7.9, batsu 10.4 / 7.5, rotate 12.4 / 9.1, shift 18.6 /
    10.4, levelup 8.6 / 7.7.  `--preview` plays each as the original, its one-part version and
    its parts together.
* The player (`sfx_engine.c s_take`) starts an effect's parts together on its chip:
  * a part already playing restarts where it is;
  * otherwise it takes a free channel;
  * only the first part may take over a channel in use (the one furthest through).  The others
    go without, so the extra tones never cut a player's other effects short.
* Tables 1,929 bytes (of 4K).  Page 48 at 7,518 bytes.
* Checked:
  * `tools/sfx_check.py`, with its model updated to the same channel rules: 0.978-0.997 at 60Hz
    (levels 3 and 8), 0.966-0.968 at 50Hz (level 6).
  * `--inject` (new: effects put in the queue by the script, as the game plays the middle
    chip's seldom): chime, levelup, batsu, click, pause, continue and whomp on AY 2, with the
    game's own: 0.988 and 0.994.
  * `tools/game_load.py` (same seed): 84.6%, 55.9%, 65.5% on levels 3, 10, 11, as before.

## 2026-11-09: Where the effects' time goes (measured, before optimising)

`tools/tick_profile.py` (new) times each tick in JNext: a player's part of it, grouped by the
role it had at the tick's start, the music's interrupt taken out; `--incl` times functions'
calls whole (entry to return, hooked after each call found in the binaries).  Computer against
computer, seed 0x1a1b, level 10, 30 seconds.

* **The music takes most of the CPU**: 74% of the frame on level 10's song (357K of 482K
  cycles), 41% on level 5's.  The game has the rest: about 125K cycles a frame on level 10.
* **A Kill tick** (each of a pop's 20 frames): about 245K cycles for the player popping.
  * `KillBlobs`'s own code: about 105K.  It scans all 78 cells twice, each access a
    three-dimensional index in sdcc's code, and its four tables are local `const` arrays,
    copied onto the stack at each call.
  * `SurfaceDrawBlob`: 19K for each dying blob, redrawn every tick even when its picture hasn't
    changed (it changes every 4 ticks).  Each call clears the tiles under the rect through the
    general rect arithmetic, then draws the blob's 4 tiles.
  * `DrawChunks`: 18K for each blob's two chunks.  It goes through a chain of small functions
    (`CalcBlobRect`, `GetZapStyle` with its tables copied at each call, `OffsetMRect`,
    `SurfaceDrawSprite`).
  * `DrawScore`: 141K when the score shown changes (28 of 117 Kill ticks).  `PortFormatInt`
    divides 32-bit numbers by 10, and `s_char` searches the character list for each digit.
* **A Zap tick** (finding the groups): about 710K cycles, about 6 frames of the game's time in
  one tick.  `SizeUp`, the recursive flood fill, starts from every blob of every group, so a
  group is counted again for each of its blobs: about 30 calls at 19K.  Then `SetupGrays` 57K,
  `CalculateGrays` 40K, `ZapScoreDisplay` 34K.
* `DropBlobs` (the blobs falling into the gaps): 73K a tick, up to 300K.
* The grays falling and landing (`DropGrays`, `Bounce`, the splats): only about 26K a tick.  The
  slowdown seen around them is the other player's Zap and Kill ticks just before.
* No floating point is left (the port's logic already uses whole numbers) and nothing is
  allocated.  The 32-bit arithmetic that costs is the score's conversion to digits.  Across the
  game, sdcc's frame set-ups (`___sdcc_enter_ix`) are 6% of its time.

## 2026-11-09: The effects made cheaper (1): the flood fill, KillBlobs's loops

* `ZapBlobs`: each group sized once (`zap.c s_group`), not again from each of its blobs.  A
  group's size is the same from any of its blobs, and the scan changes only the suction, never
  the grid.  The fill is a loop over a list of cells, leaving them negated as `GetChainSize`
  does, so the scan passes over them; the grid is put back after the scan, or at once for a
  group that pops (for `RemoveBlobs`).  A Zap tick on level 10: 708K cycles (median) to 169K.
* `KillBlobs`: its tables `static const` (sdcc copied them onto the stack at each call), and the
  cells through pointers stepped along the player's arrays.  Bank 21 is 500 bytes smaller.  A
  Kill tick: 244K to 205K; the rest is in what it calls (next).
* Checked: `tools/logic_check.sh`, all the same (levels 1-12, seeds 1-3, monkeys 1-2).
  Profiled with `tools/tick_profile.py --level 10 --seconds 30` (seed 0x1a1b).

## 2026-11-09: The effects made cheaper (2): a blob on its cell drawn as four tiles at once

* `draw.c s_on_cell`: a blob's rect on its own cell (most of the board's drawing) has its four
  tiles written at once (`video_tile4`: bank 5 mapped once).  Before, its tiles were cleared
  through the general rect arithmetic and then drawn one by one.  The tiles written are the
  same.  A blob redrawn: 19K cycles to 6.2K; a Kill tick on level 10: 205K to 148K.
* That cost 640 bytes of main memory, which had them only just.  So `hiscore.c`'s globals (its
  tables: 1.5K) now live in bank 23 with its code (`next_cc.sh --bss`), the one used elsewhere
  (`potentialCombo`) defined in `zap.c` instead.  The stack has 1,778 bytes.
* `$CC_FRAME_HASHES=file` (host build): a hash of each frame's picture, a line each, to compare
  two builds' runs frame by frame.
* Checked:
  * The host build against the last commit's, computer against computer, levels 3 and 10,
    seeds 0x1a1b and 7: every picture the same over 4,000 frames each.
  * `tools/screen_check.py`: 0 pixels at 10 points (60Hz), and at 50Hz.
  * `tools/logic_check.sh`: all the same.

## 2026-11-09: The effects made cheaper (3): KillBlobs visits only its cells; GetZapStyle's tables

* `KillBlobs` visits only the cells it draws (a blob in its death, a gray dying), in the same
  order: `zap_next_dying` finds the next.  Its C in `zap.c` is the specification the host runs;
  the Next has it in asm (`src/game/zap_asm.asm`).  `GetZapStyle`'s tables are `static const`.
  A Kill tick on level 10: 148K to 115K (`KillBlobs` whole); a blob's two chunks 18.3K to 14.2K.
* Checked: `tools/logic_check.sh` and `tools/z80_check.sh` (levels 5 and 10, seed 1: 22,470
  ticks) all the same; the host's pictures the same as before these changes, frame by frame
  (levels 3 and 10, two seeds, 4,000 frames each).

## 2026-11-09: The effects made cheaper (4): the score drawn from BCD

* The scores stay binary in the game (the user asked whether BCD would pay: they are only added
  to and compared; only their drawing divided, and there the conversion was a third of the
  cost, the drawing of all 12 characters each time the rest).
* `src/game/bcd_asm.asm`: a 32-bit number to ten BCD digits, a shift and a `DAA` a bit (about
  6000 cycles; sdcc's ten 32-bit divisions by 10 took 50000).  The C in `draw.c` is the host's.
* `draw.c s_panel` (the scores, the stage): digits straight from the BCD nibbles, their tiles
  from their index (`characterList`'s '0' is at 27), and only the characters that changed drawn
  (what each panel's columns show is kept, forgotten when a level's screen is loaded).
  `game.c PortFormatInt` (the chain scores' text) uses the conversion too on the Next.
* (`characterList` has no zero at its end: `s_char`'s search for a space ran past it to some 0
  in memory.  Spaces are blank tiles now without it.)
* A score redraw: 141K cycles to 27K; a Kill tick's 90th percentile (level 10): 276K to 195K.
* Checked: `bcd_u32` and the Next's `PortFormatInt` in z88dk's simulator against division (416
  and 315 values, edges included: none differ); `tools/logic_check.sh`, `tools/z80_check.sh` (level
  3, seed 2) all the same; the host's pictures the same as before these changes (4 games, 4,000
  frames); `tools/screen_check.py` 0 at 60Hz and 50Hz.

## 2026-11-09: The effects made cheaper (5): DropBlobs passes over the columns with nothing to do

* `players.c drop_column` (asm on the Next: `src/game/players_asm.asm`): whether a column has a
  gap (an empty cell under a full one) or a jiggling blob.  A column with neither has nothing
  for `DropBlobs` to do in either half, so it is passed over.  sdcc's code took about 300
  cycles for each cell of each column, recomputing `x * 13` and the pointers each time.
  `DropBlobs`'s and `ResolveSuction`'s cells are also reached through pointers, and their
  table is static, and `SurfaceDrawBoard` clears a blob-sized rect on the tile grid as four
  tiles at once (`s_on_cell`).
* A DropBlobs tick on level 10: 65K cycles (median) to 32K; `ResolveSuction` (once at the end
  of a drop) 134K to 120K.
* Checked: `tools/logic_check.sh` all the same; `tools/z80_check.sh` (level 10, seeds 1 and 2)
  the same; the host's pictures the same as before these changes (4 games, 4,000 frames).

## 2026-11-09: The effects made cheaper: where it stands

Level 10, computer against computer, seed 0x1a1b (`tools/tick_profile.py`), a player's part of a
tick (median / 90th percentile), before this work and now:

| | before | now |
|---|---|---|
| Zap (the groups found) | 718K / 850K | 182K / 233K |
| Kill (a pop's tick) | 279K / 437K | 146K / 195K |
| DropBlobs | 84K / 178K | 43K / 109K |
| a score redraw | 141K | 27K |

`tools/game_load.py` (same seed): levels 3, 10, 11 at 93.1%, 66.1%, 74.5% (were 85.5%, 56.4%,
66.7%); `--human` (the computer's side only) 94.8%, 87.8%, 84.1%.

What is left, largest first:
* The music: 74% of a frame on level 10's song (41% on level 5's).
* The computer's turns ("Falling" in the computer's own part: 90th percentile 309K, most 1.4M):
  its search's spread is 3 tries a tick, but some ticks still cost several frames.  (Wrong:
  `tick_profile.py` read the right player's role a byte off, so its ticks were mostly counted as
  Falling; the 1.4M was the grays' `Bounce`.  Below, 2026-11-09 (2).)
* A Kill tick: `KillBlobs` 115K, of which the dying blobs' redraws ~26K (6.2K each: sdcc's
  call chain to write four tiles) and the chunks ~31K (7K each: `CalcBlobRect`, `GetZapStyle`,
  `SurfaceDrawSprite`).  Both would go much further in asm, or with the chunks' offsets in a
  table worked out when a level starts.
* Zap: `SetupGrays` 57K, `CalculateGrays` 40K; `ResolveSuction` 120K once at a drop's end.

## 2026-11-09 (2): the grays' landing cheaper; the computer's search on a time budget

`tools/tick_profile.py` read the right player's role from `role + 2` (it is `signed char[2]`:
that is `halfway[0]`), so the right player's ticks were nearly all grouped as Falling; fixed.
With that, the grays' landing (`Bounce`: each landed column squashed, drawn again each tick,
and its splat) was the largest cost, and the computer's own ticks smaller than they seemed.

* **Bounce** (`grays.c`, `draw_column.c`): the column's blobs drawn directly as tiles
  (`DrawColumnBlob`: Bounce's rects are always within the column just cleared, so the general
  path's tests always find the same); its cells walked by pointers; `blobTop / 100` kept as a
  whole part and a remainder; `compressList` static.  The splats' chunks (`CleanSplat`,
  `DrawSplat`) without `GetZapStyle` and a `CalcBlobRect` each, and `CleanSplat` nothing at all
  when no sprite is on the board yet this tick (all it can clean).  Off-cell tiles four at once
  (`s_frame_tiles`), and cleared areas with one bank switch (`video_clear`).  `draw_column.c` is
  in bank 21: main memory had no room.
  A Bounce call (level 10, seed 0x1a1b): median 526K to 192K, 90th percentile 1335K to 539K.
* **The search's time budget** (`control.c` `s_think_tries`, `g_ai_tries`): on the Next, one
  placement a tick, then more while the last one's time would still end it within half a tick
  from the tick's start (`s_lines`: the raster's line and the frames the interrupt counts at
  line 240, `g_mus_frames`, against those at the tick's start, `video_frame`'s
  `g_vf_frames0`, `g_vf_line0`).  So the decision's tick depends on timing: the host build, and
  `tools/screen_check.py` (which sets `g_ai_tries` to 3), keep the fixed 3 a tick.
* **The clusters** (`s_clusters_of`): worked out once for a board, not each tick of a search
  (the board is kept to compare: it does not change while the pair falls).  89K a search tick
  saved, but when both players search at once (computer against computer).
* **The new piece's tick** (`ChooseAIDestination`, 48 random numbers): the generator in Z80N
  code (`random_asm.asm`: 0.9K a number, was ~2K), `control.c` calling it without the far
  call's stub, the placements' bits set a byte at a time (sdcc shifts 32 bits a place at a
  time).  A computer's new-piece tick 296K to 202K.

Level 10, computer against computer, a player's part of a tick (median / 90% / most):

| | before | now |
|---|---|---|
| Falling (the computer's search) | 65K / 337K / 795K | 70K / 197K / 389K |
| DropGrays (Bounce) | 121K / 421K / 724K | 74K-139K / 330K-429K / 494K-719K (*) |
| WaitRetrieval (the new piece) | 297K | 202K |

(*) The games differ from run to run now that the search's timing is the Next's.

`tools/game_load.py`, levels 3, 10, 11: computer against computer 89.5%, 72.8%, 86.4% (were
93.1%, 66.1%, 74.5%; level 3's game is another); the computer alone (`--human`) 96.1%, 92.4%,
91.7% (were 94.8%, 87.8%, 84.1%).  The budget at three quarters of a tick was no better.

* Checked: `tools/logic_check.sh` all the same; `tools/z80_check.sh` levels 10 (seed 1), 7
  (seed 3), 3 (seed 2, monkey 1) the same (the generator's asm); the host's pictures the same
  as the last commit's before this work (5 games, 8,000 frames); `$CC_CHECK_AI` levels 2, 5, 10,
  12 no differences; `tools/screen_check.py` 0 at 60Hz and 50Hz (frames 1200, 2600, 3000,
  3400); `tools/music_check.py` levels 5, 10 the same.

Left: a Bounce tick is still up to ~0.5M with several tall columns (each blob ~5K: the loop
and `DrawColumnBlob` in C; a column in asm would be ~5K in all); the shuffle's 48 random numbers
(~80K) and `DetermineEmotion` (41K) in the new piece's tick.

## 2026-11-09 (3): the grays' fall, landing and blinking in Z80 code

Level 10, computer against computer, seed 0x1a1b; the games differ between runs (the search's
timing), so these are a minute's distribution each.

* **A landed column** (`grays.c` Bounce on the Next): `SurfaceDrawBoard`'s clearing and the
  blobs down to row 1 in one routine (`src/draw_column_asm.asm` `draw_column_tiles`, from
  `draw_column.c` `DrawColumnBlobs`): ~24K a column, was ~14K + ~5K a blob.  Row 0's blob (a
  column full to the top) still by the C.
* **The splat** (`zap.c`): `CleanSplat` tests the box round its 8 rects once
  (`DrawSpritesIn`) and does nothing if no sprite meets it; `DrawSplat`'s chunks straight to
  `s_draw` (`DrawGrayChunk`): 24K to 17K.
* **The falling grays** (`DropGrays`): a column's grays in one routine
  (`draw_falling_grays`: each a sprite appended directly), their cleaning skipped when no
  sprite meets the column's whole span (exact: the column's own grays meet only edge to edge).
  `DrawCleanSprites` in Z80 code (`draw_asm.asm`, 130 bytes less main memory than sdcc's).
  ~7K a falling gray to ~1K.
* **The blink** (`BlinkGrays`): each gray on the board was `SurfaceDrawBoard`,
  `SurfaceDrawAlpha` and `CleanSpriteArea` (~12K); now its four tiles directly
  (`DrawBoardGray`), the board walked by pointers.  Its worst tick 267K to 31K.
* Room: `draw_column.c` in bank 23 (behind stubs: a call a column), `sound_next.c` in bank 22;
  the Z80 routines in bank 21, which must be above 0x6000 as they map bank 5 at 0x4000
  (`tools/check_next_map.py` checks).  Stack room 909 bytes.

| (K cycles) | median | 90% | most |
|---|---|---|---|
| DropGrays tick, before this work (2026-11-09 (2)) | 121 | 421 | 724 |
| DropGrays tick, now | 89 | 288 | 400 |
| Bounce call, at the start of the day | 526 | 1335 | 1389 |
| Bounce call, now | 10 | 235 | 291 |

`tools/game_load.py` barely moves (89.3%, 73.2%, 85.6%; `--human` 95.9%, 92.3%, 91.6%): the
grays' ticks are few; what changed is how long they stall.

* `tools/screen_check.py` has `--level`, `--autoplay`, `--seed` (a computer-against-computer
  game, so that the grays fall and land at known ticks: level 10, seed 0x1a1b, ticks
  1340-1380 at frames ~2330-2420 at 60Hz, ~2070 at 50Hz).
* Checked: `tools/screen_check.py` 0 at 60Hz (13 frames, through the fall, the landing of six
  columns and after) and 50Hz (5), and its default game; `tools/logic_check.sh` all the same;
  `tools/z80_check.sh` levels 10 (seed 1), 11 (seed 2, monkey 1) the same; the host's pictures
  the same as before this work (5 games, 8,000 frames).

Left: the splat's chunks (17K a column: `s_draw`'s C), the column's own costs in `Bounce`
(`GetRowHeight`, the far call), `PlaceGrayRow` 42-61K when a column lands.

## 2026-11-09 (4): the game stuck after 18 minutes

A game stopped with both players in their jiggle (role kJiggleBlobs), a magic piece cycling.
From the user's JNext snapshot (loaded headless, `--snapshot-mode force`; a script's `FRAME`
then goes on from the session's, so it counted its own frames): the tick count 97,892, and
`blobTime` 22 and 85: each player's piece had landed at ticks 65,558 and 65,621, where
`blobTime = animTime = GameTickCount( )` went through `animTime`, an `unsigned int` (16 bits
here, 32 in the original), and `JiggleBlobs`' `int frame = (GameTickCount( ) - blobTime) / 2`
was then negative for ever.  `boredTime`, `hintTime`, `fadeCharTime`, `animTime`,
`messageTime` (players.c) are now `MTicks`, as the other times were already.

* `tools/tick_wrap.jds`: the tick count started at 65,040, the computer on both sides: the
  build before stopped at the first piece past 65,536; now 37 pieces by frame 4000.
* Checked: `tools/logic_check.sh` all the same; `tools/z80_check.sh` level 10 the same.

## 2026-11-09 (5): the next round's song loaded before its screen

The pause at a round's start, after its screen was up, was `ChooseMusic` loading the song (34
frames in JNext; the pack's reads stop the clock).  `PreloadMusic` (music_far.c) loads a song
without starting it, if no song is playing (the silence, or a sample, may be); `ChooseMusic`
then only starts it.  `Win` preloads the next level's (`PortLevelMusic`) at winStage 140, where
the board stands still and the victory's sample (1.35 s) is over; `BeginRound` preloads before
`PrepareStageGraphics` (the first round, a continue).

* Measured (JNext, level 2, the right player made to lose; the left given the controls once it
  wins): before, `LoadStageScreen` to the song started 75 frames; now 40 (the screen's own
  loading), the song's 34 frames earlier, in the win's still screen.  The first tick of the
  round at the same frame (1943, 1944): the time is moved, not saved.
* Checked: `tools/logic_check.sh` all the same.

## 2026-11-09 (6): the right score at the bottom, the next windows at the boards' top

`build_assets.py`: the right player's score at y 220 (level with the boards' bottom), the next
windows at y 44 (the boards' top, where the sprites' clip window starts: a pair leaving a
window upwards is now clipped at its top, as on the boards); `SCREEN_VERSION` 3.  A pair coming
in from below still shows under its window (the clip window goes on to the boards' bottom), as
it did under the old windows.
* Checked: `tools/screen_check.py` 0 (60Hz default, 50Hz frame 2000, level 10 at frame 2400).

## 2026-11-09 (7): the losing board's fall

The blobs sliding off a losing board (`victory.c` `DropLosers`) were left behind, jumping about,
until the board was cleared at stage 120.  The fall is kept in 1/256ths of a pixel (the
original's float), in `last[]` and `thisDrop`, which were `int`: 16 bits here, and a column
falls 312 pixels (79,872) - past 32,767 (128 pixels) it went negative and the column was drawn
again near the top.  Now `int32_t`.  (The host build's `int` is 32 bits: it was right, and
`tools/screen_check.py` there showed 4,683 pixels different mid-fall, the Next's to the host's.)

Then the speed: each tick drew every column's blobs through `SurfaceDrawBlob` (~8K each), 2 to
3.5 frames a tick on level 2's board.  The blobs wholly on the board now go through
`DrawColumnBlobs` (the Z80 column routine, `draw_column_asm.asm`, with a mode for the losing
blobs' states: suction & kUpDown, or kDying); the others (row 0 above the board, those over its
bottom: sprites, or clipped tiles) as before, and the loop passes over the rows drawn.  A
`DropLosers` call (level 6, seed 0x1a1b): median 125K, 90% 244K, most 283K; the fall takes about
100 frames, the board emptied column by column.  What is left is ~13K a column (the 32-bit
arithmetic of the fall, the far call, the column's set-up).

* `JNext` tests made the right player lose (a gray put at its piece's cell, grid[1][2][1],
  when its next piece comes) and took screenshots of its board through the fall.
* Checked: `tools/screen_check.py` 0 through a natural loss (level 6, seed 0x1a1b, the right
  player at tick 3287: frames 4100-4300 at 60Hz, 3480-3540 at 50Hz), and its default game and
  level 10; `tools/logic_check.sh` all the same; `tools/z80_check.sh` level 6 the same; the
  host's pictures the same as the last commit's (3 games, 8,000 frames, level 6's loss among
  them).

## 2026-11-09 (8): the chain scores and a round's texts

The original's texts over the boards, as sprites (`draw_column.c`, in bank 23; the patterns
made by `build_assets.py text_asset`):
* **The chain score** ("160x4": `zap.c` `ZapScoreDisplay`, then `KillBlobs` each tick): the
  zap font's digits and 'x' at two thirds' size (10 lines; thresholded at 165/255 so that 0, 6, 8
  and 9 keep their holes), with a one-pixel black outline made from the scaled glyph (the
  original's outline font, PICT_255, would not survive the scaling).  A sprite a character at the
  original's places (`DrawZapScoreWidth` now the font's widths).  The original blends the text
  into what is behind it at its shading (65% to full and back); sprites cannot, so each
  player's text has a pen of its own in the sprites' palette 15 (`PAL_TEXT`), its colour the
  group's glow colour faded towards black by the shading (`video_sprite_colour`).
* **A round won** ("Clear Time:", "Clear Bonus:", `victory.c` `DrawWinText`): the victory font's
  words in yellow and the time and bonus with the zap font's "seconds" and "points" in white,
  each with a black shadow below right, at the original's places; kept until the next screen.
* The sprites' palette 15 is the texts' (the tilemap's 15 is the digits': the two palettes were
  the same until now; the host build has a separate sprites' palette too).  115 sprite patterns of
  128.
* A screen's loading (`video_load_screen`) turns the sprites off as it swaps the screens, as
  the hardware held the last tick's (the texts, the next windows' pieces) over the new screen
  until the game's next set; `s_sprites` turns them on again.
* Main memory: 786 bytes for the stack (768 needed): the texts' state and the far calls' stubs.
  `video_sprite_colour` is in `video_load_next.c` (bank 23) for the room.
* Checked: `tools/screen_check.py` 0 with chain scores up (level 10, ticks 1276-1366, 60Hz and
  50Hz), its default game and level 6's loss; JNext screenshots of a round won (the texts, then
  the next round's screen clean); `tools/logic_check.sh` all the same; `tools/z80_check.sh`
  level 10 the same.

## 2026-11-09 (9): the blobs' pupils

At two thirds' size an eye is a few pixels, and its pupil (a 2x2 black dot in a white eye at
24x24) was averaged away: grey eyes without pupils.  `build_assets.py` `pupils` finds them in
each original frame (small dark spots, mostly surrounded by the eye's white) and `mark_pupils`
draws each one's centre, at two thirds, in the darkest pen (black in every colour's palette),
unless the pixel there is dark already.  The blobs' frames (the master row, every colour) and the
grays' (found in the grays as shown: their colour by their alpha over GRAY_BEHIND).
* Checked: the frames before and after (the blobs gain their pupils; the grays, which kept theirs,
  darker ones); a game's screenshot; `tools/screen_check.py` 0.

## 2026-11-09 (10): the scorch, as sprites

The original chars the blobs round a bomb's blast (`players.c` `PlaceGrenade`: a cross of
`kChar11`..`kChar34`, each a piece of the blast) and draws each charred blob with a dark texture
(the sheet's bomb-top row from column 6) put on through that piece's streaks (the bomb-bottom
row) at the charring's strength, which fades a step every 135 ticks (`FadeCharred`).  The port
had darkened the whole blob's palette while the strength was 0x60 or more.

Now `build_assets.py` `scorch_asset` makes nine sprite patterns: each piece's streaks at two
thirds' size, dithered (4x4 Bayer: sprites have no alpha), within the plain blob's shape, each
pixel the blob's own shade pen.  `draw_column.c` `draw_scorch_sprites` puts one over each charred
blob lying on its cell (not in a column bouncing, above a gap while dropping, dying, or on a
board losing or winning), behind every other sprite, in the sprites' palette 7 + its colour.
Those palettes (the tiles' are the charred colours, no longer used: the tiles are the blobs' own)
are the colours taken towards the texture's (`SCORCH_BURN` 0.75 of it) in three steps by the
strength (`SCORCH_PALS`, written by `video_sprite_palette` as the strongest shown changes),
none below 0x40.

* Room: `DrawGrayMonitor` moved to `draw_column.c` (bank 23): main memory 1,363 bytes for the
  stack (was 786).  124 sprite patterns of 128; `video_load_tiles` sends them through the scratch
  8K at a time (they are more than it holds).
* Checked: host screenshots after a bomb (level 10, seed 0x1a1b, the right player's at tick
  2869); `tools/screen_check.py` 0 there (ticks 2879, 2945; 50Hz 2921), the default game and
  level 10's chain scores; `tools/logic_check.sh` all the same.

## 2026-11-09 (11): the controls redefinable, a settings file

The start of the front end (a title menu next).  From rainbowislands' `keys.c` / `config.c`:

* `keys.h`: each player's four controls (left, right, rotate, drop), up to two keys each, as
  codes (the matrix's row * 8 + bit; 64+ NR 0xB0's, 72+ NR 0xB1's), and a joystick port (1 0x1F,
  2 0x37, 0 none).  Defaults, the same in a game of one player or two: player 1 E, T, R, A and
  joystick 1; player 2 the cursor keys and joystick 2.  `video_init` sets NR 0x68 bit 4: the
  extended keys are read on their own (LEFT is no longer CAPS + 5, BREAK no longer CAPS + SPACE).
* `input_next.c`: the matrix, NR 0xB0-0xB1 and both joystick ports read in Z80 code
  (`input_sample`, from the music's interrupt each frame, ORed into what is seen; `input_read`
  takes it); `input.c` (main memory, both builds) the controls from them into `hitKey`, both
  players; `input_sdl.c` the PC's keys as the Next's.
* `config.c`: `candy.ini` (`keys=`, `keys2=`, `joystick=`, `joystick2=`), read at the start;
  `config_save` puts the settings in place of those there, keeping the other lines.  Its esxDOS
  calls go through `pack_call` (`pack_next.c`'s, now public: the music halted, the ROM in).
* The front end's code is in its own switchable bank, 18 (pages 36-37, at 0xc000 as 22 and 23),
  its globals with it (`--bss`): `keys.c`, `config.c`, and the menus' controls (`input_menu`).
  Main memory: 1,099 bytes for the stack (was 1,363).
* Checked: JNext, the keys held by a script and `hitKey` logged: E is player 1's left by default,
  the cursor LEFT player 2's (no CAPS or 5 with it), A the drop; with a `candy.ini` of
  `keys=O,P,Q,A+SPACE` / `joystick=0` (`--esxdos-stub-root`) O is the left and E nothing.
  `tools/screen_check.py` 0 (the default game; level 10 tick 1516).  (`config_save`: with the
  controls menu.)

## 2026-11-09 (12): the title menu

`menu.c` (bank 18): the original's `GameStartMenu`, without the mouse.

* The picture: `PICT_302` at half size (`build_assets.py` `menu_screen`, the pack's
  `SCREEN_MENU`: a level's screen's form, no faces), its items' rects (`k_titleItemDefs`, the
  credits left out) each quantised to 16 Layer 2 colours of their own after the rest's 144.  So an
  item is lit or darkened by its palette entries alone (`video_l2_palette`, in main memory: the
  menu's data is in bank 18, not seen from bank 23): the original's `titleGlow`, 192 for the
  others, stepping 6 a frame.  The items not yet in the port (tutorial, solitaire, controls, high
  scores) are dim gray (1 of 7, the brighter half of the item's pixels) and passed over.
* Moving: up and down by rows (the four, then the bottom row: controls, high scores, quit), left
  and right along the bottom; the cursor keys, either player's controls (rotate up, drop down) or
  joysticks; ENTER, SPACE or fire chooses (`kChime`), and the game waits for it to be let go.
* The falling blobs: the original's, in its coordinates (16 splats, one added every 5 frames at a
  side, falling 6 + bottom / 20, splatting with `GetZapStyle` style 4), as sprites at half size;
  the sprites' clip window the whole screen meanwhile (`video_sprite_clip`).  The title's song.
* `main.c`: the menu, then a game: one player against the computer, or two players
  (`kPlayerControl` both: the original's random level's screen); back to the menu when it ends
  (`showStartMenu`).  Quit: a soft reset (NR 0x02), NextZXOS's menu.  The pieces' seed also
  counts the menu's frames.
* Tests: `g_start_level` 0 is the menu; the scripts that set it go straight into a game, as
  before (`screen_check.py` now always sets it); on the host `$CC_SEED` or `$CC_LEVEL` do.
* Main memory: 922 bytes for the stack (was 1,099).
* Checked in JNext: the menu's screenshot against the host's at its 100th frame, 0 pixels differ
  (the sprites too); A twice from One Player goes to Two Player then Quit (passing solitaire and
  high scores); ENTER on One Player starts a game against the computer (`control` 0 1), on Two
  Player one of two players (0 0); `showStartMenu` set mid-game brings the menu back; Quit shows
  NextZXOS's welcome.  `tools/screen_check.py` 0 (the default game, level 10).

## 2026-11-09 (13): the controls menu

The title menu's "Controls" (`menu.c` `s_controls`): a page over the menu's screen, its items
hidden (their palettes black) and no new blobs falling.  A row for each control and the joystick,
a column for each player, then "Defaults" and "Done", in the score's font (`characterList`'s
tiles, as `draw.c` `s_char`); the chosen in yellow (the tilemap's palette 7, the digits' with red
and blue swapped: the charred blobs' palette, no longer used by the tiles).  ENTER on a key: "PRESS
A KEY", then (all keys let go first) the next key down but BREAK is the control's only key; BREAK
leaves it.  On a joystick: 1, 2, none in turn.  "Done" or BREAK saves (`config_save`) and goes
back to the menu.

* The title song is loaded before the menu's screen is shown: it takes some seconds (218 frames
  after a game), which were the menu frozen; now the last screen waits instead (on the first
  start, the loading screen).
* Main memory: 914 bytes for the stack.
* Checked in JNext (`--esxdos-stub-writable`): Controls, ENTER on player 1's left, O: `g_keys`
  41, 255; down to Done and ENTER: `candy.ini` keeps its own lines and gains `keys=O,T,R,A`; the
  menu again.  A game, the menu, a second game: its screen whole.  The menu at its 100th frame 0
  pixels from the host's; `tools/screen_check.py` 0.  (The page itself only by its screenshots:
  the host build has no keys in its tests.)

## 2026-11-10: KillBlobs draws a dying cell only when its picture changes

The slowdown after a large pop is the Kill ticks, not the finding of the group (done once, at
the Zap tick).  The original draws every dying cell every tick, but a blob's flash changes every 2
ticks, its squish every 4, a gray's every 6 to 8.  `zap.c` `g_kill_shown` (in bank 21 with the
code, `zap_asm.asm`: main memory has no room) holds what `KillBlobs` last drew on each cell, and a
cell is drawn only when that differs; a board's is forgotten when its last call was not the tick
before (another pop, a new round), a cell's when it empties.  When nothing is drawn the cell's
sprites are still cleaned if the board has any (`DrawSpriteCount`), as before.  Bank 21 has 161
bytes free (was 454).

Level 10, computer against computer, seed 0x1a1b (`tools/tick_profile.py --seconds 30`), a
player's part of a Kill tick, median / 90th percentile: 135.5K / 188.8K to 126.8K / 173.8K
cycles; `SurfaceDrawBlob` in those ticks 994 calls to 417 (6.3K each).  `tools/game_load.py`
(same seed) levels 3, 10, 11: 77.5%, 65.5%, 76.4% (the last commit's `.nex`) to 77.9%, 66.2%,
77.8%.  (The last commit's 77.5% on level 3 is well below the 93.1% of 2026-11-09's "where it
stands": something since then costs, not yet looked at.)

What is left in a Kill tick (`KillBlobs` 108K median): the chunks, 15.2K a blob (two sprites
each: `DrawChunks`'s chain of calls), about 33K a tick; the rest its own C and the scans.  The
Zap tick: 178K median.

* Checked: the host's pictures the same as the last commit's, frame by frame (levels 1, 3, 6,
  10, seeds 0x1a1b and 7, 8,000 frames each); `tools/screen_check.py` 0 (level 10 at six frames
  through its pops at 60Hz, two at 50Hz); `tools/logic_check.sh` all the same;
  `tools/z80_check.sh 10 1 ""` the same.

## 2026-11-10 (2): the chunks' offsets from a table

* A popped blob's chunks are placed by its character's chunk style (0-4, `zapStyle`: the
  opponent's by level; player 0's in a game against the computer chosen at random each round),
  which chunk and the frame; style 3 also mirrors on the right board.  Nothing depends on where
  the board is on the screen.  `src/game/chunks.c` (new: zap.c's `DrawChunks`) keeps a table of
  the two chunks' offsets for each player's style, made by `GetZapStyle` (`PrepareChunks`) when a
  round starts (`level.c BeginRound`), or when `DrawChunks` finds a player's style changed
  (solitaire's next level, `players.c`).  x is 16 bits: style 3's go to 161.  The chunk goes
  straight into the board's sprite list (`draw.c DrawBlobChunk`), not through
  `SurfaceDrawSprite`'s look-up of the surface.
* The file is in bank 22 (`--bss`: its table too, 240 bytes): bank 21 had no room for sdcc's
  code, bank 20 little, main memory none.  `KillBlobs` calls it through the far stub, which maps
  bank 22, also when `victory.c` (bank 23) calls `KillBlobs`.  Main memory: 863 bytes for the
  stack (was 914: the stubs and `DrawBlobChunk`).  Bank 21: 358 free, bank 22: 2,908.
* Level 10, seed 0x1a1b: `DrawChunks` 15.2K a blob to 6.9K (of which the two sprites 2.6K); a
  Kill tick 126.8K / 173.8K (median / 90th percentile) to 103.0K / 140.2K.
  `tools/game_load.py` levels 3, 10, 11: 77.9%, 66.2%, 77.8% to 78.4%, 67.0%, 78.7%.
* Checked: the host's pictures the same as the last commit's frame by frame (levels 1-5 and 8,
  the opponent's styles 0-4 and style 3 mirrored, seeds 0x1a1b and 7, 8,000 frames each);
  `tools/screen_check.py` 0 (level 10 at four frames through its pops and level 3 at three, 60Hz;
  level 10 at 50Hz); `tools/logic_check.sh` all the same; `tools/z80_check.sh 3 1 ""` the same.

## 2026-11-10 (3): the scorch looked at only when it may have changed; where level 3's speed went

Level 3's speed had fallen from about 89% to 77.5% since 2026-11-09 (3).  Each commit since built
and measured (`tools/game_load.py` 3 10 11, the same seed):

| commit | 3 | 10 | 11 |
|---|---|---|---|
| `3ee0b13` (the pupils; the chain scores before it changed nothing) | 88.9% | 74.1% | 85.3% |
| `255c043` the scorch | 80.1% | 68.5% | 79.7% |
| `f2d8a54` the redefinable controls | 77.5% | 65.5% | 76.4% |

Measured on level 3 (`tick_profile.py --incl`): `draw_scorch_sprites` 35.4K cycles every tick
with nothing charred (all 156 cells of both boards looked at, sdcc's C, through a far call), and
`CheckKeys` 15.0K (`keys_held` 3.9K a player: `key_down` for eight keys).  The game has about 142K
a frame beside level 3's song.

* `draw_column.c draw_scorch_sprites` now looks at the boards only when the scorch may have
  changed: a bomb going off (`grenadeFrame` up to `kBlastFrames`: new charring), or a board with
  charring that has not stood still since its last look (stood still: a piece falling, no column
  bouncing), or has faded (`fadeCharTime`'s low byte moved: `FadeCharred`, every 135 ticks and
  only while a piece falls).  Otherwise the sprite list's first slots are still the last
  frame's scorch (both builds keep a slot's sprite until it is written again; the screen's change
  only turns the layer off), and its palettes.  Most of a game no board has any charring.  The
  fade keeps the original's timing: it was never the cost.  Main memory: 856 bytes for the stack.
* `draw_scorch_sprites` 35.4K to 2.6K median (4.2K most: no bomb in 120 seconds of level 10's
  profile); `DrawSprites` 53.2K to 20.8K.  `tools/game_load.py` levels 3, 10, 11: 78.4%, 67.0%,
  78.7% to 86.3%, 70.4%, 84.6%.
* Checked: the host's pictures the same as the last commit's frame by frame through games with
  bombs (levels 5 and 3, two seeds each, 9,000 frames: bombs at ticks 4,470-6,728, found with a
  print put in `PlaceGrenade` for the purpose and taken out); `tools/screen_check.py` 0 on level 5
  after its bombs (ticks 4,598-5,535 at 60Hz, the scorch on the right board; 5,957 at 50Hz).
* Next: `CheckKeys`.

## 2026-11-10 (4): the controls cheaper

* `src/input_asm.asm` (bank 21, which stays mapped for the game and the menus): `keys_held` in Z80
  code, each code's row and bit from a table; the C in `input.c` is its specification, which the
  host runs.  `CheckKeys` works each player's joystick and the four counts in place (`s_player`,
  `s_count` gone: sdcc's calls cost more than their work).  Main memory: 879 bytes for the stack.
* `CheckKeys` 15.0K cycles a tick to 7.5K (`keys_held` 3.9K a player to 1.3K; `input_read`
  2.6K).  `tools/game_load.py` levels 3, 10, 11: 86.3%, 70.4%, 84.6% to 88.0%, 74.7%, 85.7% -
  level 3 where it was before the scorch (88.9%), 10 and 11 above.
* Checked: `keys_held` in z88dk's simulator against the C, 40,000 calls (random codes, none among
  them, random keys down): all the same.  JNext: E, T, R, A held one at a time count player 1's
  left, right, rotate, drop, and player 2's too with player 1's codes copied into `g_keys[1]` (the
  script cannot press the cursor keys: the last commit's `.nex` shows the same).

## 2026-11-10 (5): the sound effects play on while the pack is read

The chime at a game's start stopped as the level's screen and song loaded (some 130 frames),
and went on when the screen was up: every read of the pack stopped the music's interrupt and
the copper (`music_halt`) until the next `video_frame`, through the unpacking and the song's
loading between the reads too.
* Now a read makes the music quiet (`music_quiet`, `g_mus_quiet` in `music_isr.asm`) until the
  next `video_frame`: the interrupt runs on, but `mus_fill` mixes no song (its loader uses the
  post table, and loads where the song is): the sample playing or silence; the AY's effects play
  on; the half frames are not counted (the game's clock stopped, as before).  The interrupts are
  off only inside each esxDOS call (`pack_call`): DivMMC is over the bottom 16K then, where the
  interrupt maps its pages.  On the Next a read takes time: the copper plays its last frame
  again meanwhile (silence while quiet), and a line interrupt missed puts itself right (each
  sets the other half's line).
* `ChooseMusic` stops the interrupt (`music_stop`, no longer silencing the AY) only to start the
  song.  `video_load_screen` turns the interrupts off from line 230 for the screens' swap at 240.
* Measured (JNext, `--wav-record`, ENTER on the menu at frame 1500): before, the chime played 7
  frames, then about 145 silent, then the rest; now it plays through (about 100 frames) while
  the load goes on, at 60Hz and 50Hz.  The loading takes a little longer (the interrupt's work):
  a win's preload to the next screen 203 frames to 208.
* Checked: `tools/music_check.py` 1 3 10 at 60Hz, 1 10 at 50Hz: 0 differ, late 0;
  `tools/sfx_check.py` OK at 60Hz, and `--pcm victory`, `--pcm loss` OK (at 50Hz it says
  DIFFERENT, r 0.899/0.891, as the last commit's build does); `tools/screen_check.py` 0;
  autoplay from level 1 to frame 11,500, and a win into level 2 (the left given the round), the
  same events and the same picture as the last commit's build.

## 2026-11-12: the title song at 15kHz; the game's ticks due at the frame's start

The menu, left alone, measured (`tools/menu_load.py`, new: JNext, 30-60 seconds of the menu) with
the title song at 8kHz: the mixing 32% of the machine, the rest of the interrupt 4%, the menu's
ticks 22%, the game waiting **42%** (200,000 cycles a frame at 60Hz, 240,000 at 50Hz).
* The title song (ChooseMusic 13, only the menu's) is mixed at the most the copper's 2K holds:
  254 samples a frame, **15240Hz at 60Hz, 12700Hz at 50Hz** (`music_engine.c TITLE_SAMPLES`); every
  other song, and silence (so the 8kHz sampled effects), at 8kHz as before.  `ChooseMusic` builds
  the copper's program again for each song, so the menu to a game and back switch with it.  The
  mixer's half frame now up to 128 samples (`MIX_HALF_MAX`, `mix.asm`'s unrolled loop: 256 bytes
  more of page 48, 387 free; each output's sums already had a page); the same in s3mplay, whose
  host build the checks use (its own songs still play at 11kHz).
* With it, the menu: the mixing 51% at 60Hz (44% at 50Hz), the game waiting 23% (30%); no half
  late.  **But the menu missed frames**: at 60Hz a frame in 5 showed no new tick and the next two
  (even at 9.6kHz, 1 in 14; at 8kHz 1 in 1800).  The game's clock counted half frames, so a
  tick came due at either half's interrupt: one due at the second half's (line 240 - lines/2)
  began after that half's mixing, with what was left of half a frame before the sprites went up at
  line 240.  The clock (`g_mus_halves`) is now counted two at a time at line 240 only: every tick
  comes due just after the sprites go up, with a whole frame to be done in.  Then, at 15kHz:
  60Hz 1798 of 1800 frames show one new tick (one shown again); 50Hz the steady 1, 1, 1, 1, 2
  (2 slips in 1500 frames; at 8kHz with the old clock, 13).  (At 50Hz video_frame's "late" now
  counts the second tick of each fifth frame, due at once with the first.)
* The title song started before the menu's screen was loaded: its first two frames played, then
  about 10 frames of silence (the screen's reads quieten the music), then the rest.  Now
  `TitleMenu` loads it first (`ChooseMusic(-1)`, `PreloadMusic(13)`: its seconds still behind the
  last screen) and starts it after the screen.
* Checked: `tools/music_check.py` (new: LEVEL 0, the menu, its song at its rate) 0 1 3 10 11 at
  60Hz and 0 1 10 at 50Hz: 0 differ, late 0, 30 and 60 seconds (level 11 at 60 seconds differs at
  57s: the round won, `ChooseMusic(-1)`); the menu, ENTER, the game's song after it at 8kHz: 0
  differ at 60Hz and 50Hz; `tools/screen_check.py` 0 (the default game and level 10 at 60Hz, the
  default at 50Hz); `tools/sfx_check.py` OK, `--pcm loss`, `--pcm victory` OK.  The game's speed
  (`tools/game_load.py`, 60 seconds, before / after): level 1 100% / 100%, 3 88.0% / 88.0%, 10
  74.4% / 76.8%, 11 85.6% / 84.7% (no music late): the same.

## 2026-11-12 (2): the refresh rate a setting; "Controls" is "Settings"

* `candy.ini`'s `force_hz` (as the test builds' meson option): `60` or `50` sets the Next's
  refresh rate at the start (NR 0x05); without it (or `0`, or anything else) the machine's is left
  as it is, NR 0x05 not written (`music_far.c s_set_hz`, from `music_init`).  The test builds'
  `CC_FORCE_HZ` is over it.  `g_force_hz` is in main memory (`main.c`): the front end's bank sets
  it, bank 23 reads it.
* The title menu's "Controls" page is "Settings" (`menu.c s_settings`, `MENU_SETTINGS`), with a
  row more: REFRESH, "UNCHANGED" or "60HZ" ("50HZ" if the file says so; ENTER goes to 60HZ
  from it), changed at once: `music_set_hz` stops the music, writes the rate (or the machine's
  own back, read at the start), and starts the song again from its start at the new rate (the
  copper's program made again).  Done saves it (`force_hz=60`, no line when unchanged).
  DEFAULTS is the controls' only.
* The menu's picture says "Settings": `build_assets.py settings_item` letters it at 640x480 from
  the bottom row's own letters (S, e from Scores; t, n, s from Controls; i, g from High: the row
  has no O or p for "Options"), each a band of columns cut at the brightness's minima, by its
  brightness in Controls' blue with the items' glow left out, centred where "Controls" was.  The
  screens' cache key has its constants (it had kept the old picture).
* Checked in JNext with the release build (`builddir`, no forced rate; the "machine's" rate set
  by the script: `set nextreg[0x05]` before `main`; a writable `--esxdos-stub-root`):
  * no file: 50Hz stays 50Hz, 60Hz stays 60Hz; `force_hz=60` from 50Hz: 60Hz (264 lines);
    `force_hz=50` from 60Hz: 50Hz; `force_hz = 0` and `FORCE_HZ=70` (60Hz machine): unchanged.
  * Settings (A, A, E from One Player; ENTER; A x5; ENTER): from 50Hz, 60Hz at once (NR 0x05 bit
    2, `g_mus_lines` 264), no music half late over 40 seconds; ENTER again: 50Hz back; from 60Hz
    both stay 60Hz.  Done: the file kept its comment and `keys2=` and gained `force_hz=60`; with
    the rate unchanged, no such line.
  * The title song after the switch, against s3mplay_host at 15240Hz: 20,193 samples the same,
    then 635 of silence (Done's file write: the music quiet for esxDOS), then 624,801 the same.
  * Screenshots: the menu's "Settings", lit; the page's REFRESH row.
* `tools/music_check.py` 0 1 at 60Hz and 50Hz: 0 differ, late 0; `tools/screen_check.py` 0 at
  60Hz and 50Hz; `tools/menu_load.py`: 60Hz 1198 of 1199 frames a new tick, 50Hz the steady
  1, 1, 1, 1, 2.

## 2026-11-12: why the game slows when the computer's board is nearly full (measured)

The user: the game gets sluggish when the opponent's board is almost full, with nothing
happening on it.

* `tools/game_load.py` and `tools/tick_profile.py --fill N`: before each of the right player's
  pieces the script rewrites its board's bottom N rows (`game_load.py fill_script`: vertical
  pairs, each pair's neighbours of other colours, so nothing pops by itself; the tiles are not
  redrawn: for timing only).  With `--human` that is the user's case: nobody on the left, the
  computer on a crowded board on the right.
* `tick_profile.py --level 10 --human`, without and with `--fill 9` (60 seconds, the same seed;
  K cycles, the music's interrupt taken out; a frame 482K, the music 40-42% of it):

  | | normal | bottom 9 rows full |
  |---|---|---|
  | a tick, median / 90% | 137 / 235 | 167 / 314 (0.65 of a frame: over what the music leaves) |
  | `AIControl` in a falling tick, median / 90% / most | 8 / 35 / 138 | 86 / 179 / 302 |
  | `ai_score_cells`, a placement's scoring | 27 | 54 |
  | `ai_test` (the chain test) | not called | not called |
  | `ChooseAIDestination`, a piece | 9 (the first minute's stacking) | 118 |
  | `DetermineEmotion`, a piece | 39 | 41 |

  The scoring's cost is per blob (the ten neighbour tests), so it doubles on a full board, and
  the timed search then fits about one placement a tick: a decision's 23 placements take as
  many ticks, and the pair, with only a few rows to fall, is falling for little more than
  that.  So nearly every tick on a crowded board carries a placement of 80K or so.  The scans
  on timers (`BlinkGrays`, `BlinkBored`, `FadeCharred`, `GlowBlobs`) and the scorch's are the
  same on both boards.  `ChooseAIDestination`'s 118K is the shuffle (48 `RandomBefore`s), once
  the first minute's stacking is over: not the board.
* `tools/game_load.py --human`, levels 1 3 5 10 11: speed 98.6 96.1 97.1 94.8 93.1%; with
  `--fill 9` 94.5 85.6 93.2 91.4 89.2% (late ticks on levels 10 and 11: 21.5% to 54.7%, 30.6%
  to 46.3%; the filled board also loses rounds, so the levels' ends are in these).

## 2026-11-12 (3): the computer's search cheaper on a crowded board

From the measurements above.  The results are the same throughout (each change below gives the
same scores, so the same decisions); the timing of the Next's spread search changes.

* **A placement's score from the cells near the pair** (`control.c s_score_near`).  The board
  is scored once a decision (`s_score_board`, the first time a placement needs it after
  `s_clusters`), keeping the running score cell by cell (`s_prefix`, 79 words in the search's
  third page past `ai_test`'s cells).  A cell's score depends on itself and the cells next to it,
  diagonally, two above and below, and four above, so a cell put at (x, y) changes only those
  from y - 2 to y + 4 in its column and y - 1 to y + 1 in the columns beside it: the placement's
  score is the board's with those spans' scores before (from the running score) taken out and
  after (`ai_score_span`) put in, the difference in 16 bits (it is less than 32768 either way).
  Used when nothing pops (`s_pops`); a placement that pops is scored whole after its chains,
  as before.  `control_asm.asm`: `ai_score_cells` is now six column spans of `sc_span`, which
  `ai_score_span` also calls; two of its instructions are set for each call (the top rows'
  count for a span, and the jump that records the running score).
* **The timed search's guide**: the shortest placement's time this tick, not the last's (that
  included any half of the music mixed meanwhile, some 50 lines, and so nearly always allowed
  only one placement a tick); less the time the game was already behind when the tick began
  (`video.h g_vf_behind`).  The tick that works out a board's clusters (116K cycles on a full
  board) tries no placement (timed search only: the host's 3 a tick are as before).
* `s_clustered` (the board the clusters are of) moved to the search's first page past the padded
  board: main memory had a byte too few for the stack's 768 with the new variables (now 845).
* `DetermineEmotion` (each piece) walks the boards by pointers: 40K cycles to 18K.  (8-bit
  counts came to 21K: sdcc.)
* `tools/tick_profile.py --over K`: the ticks over K thousand cycles, by both players' roles.

Measured (`tools/tick_profile.py --level 10 --human --fill 9`, K cycles): a placement's scoring
54 to 21 (its spans 2-6 each, the rest the C around them); the placements a tick 1 to several;
`AIControl` in a falling tick, 90th percentile, 179 to 134.  What is left: a placement that pops
(on that board some 15%) is still about 160 (the chain test and the whole score), and the
clusters' tick 116 (`s_clusters`' flood fill, in C).  Of the ticks over 250K there, half are a
round's end (`Losing`/`Winning`: the left player, idle, loses every round), the rest mostly a
placement that pops.

`tools/game_load.py` (60 seconds, the same seed), before this work / after:

| | levels | speed before | after |
|---|---|---|---|
| computer v computer | 3, 5, 10, 11 | 88.0, 89.5, 76.8, 84.7% | 91.9, 87.4, 90.9, 98.6% |
| `--human` | 1, 3, 5, 10, 11 | 98.6, 96.1, 97.1, 94.8, 93.1% | the same |
| `--human --fill 9` | 1, 3, 5, 10, 11 | 94.5, 85.6, 93.2, 91.4, 89.2% | 95.6, 84.6, 94.9, 91.7, 88.6% |

(Level 10, computer v computer: late ticks 78.6% to 22.6%.  The filled board's are mostly the
rounds' ends and the placements that pop; and the games played differ with the timing.)

* Checked: `tools/logic_check.sh` all 12 levels, seeds 1-3, monkeys 1-2: all the same; and, with
  a temporary check that `s_score_near` equals the whole board's score at each placement, about
  52,000 placements, none different.  `tools/z80_check.sh` levels 1, 10, 11, 12 (seed 1, monkey
  1): the same (the assembly's spans and running scores).  `$CC_CHECK_AI=all` levels 2, 5, 10,
  11, 12, 20,000 frames: 553 decisions, the spread search's all the whole one's.
  `tools/screen_check.py` 0 pixels differ: 60Hz level 10 at frames 2600, 3400; 50Hz level 11
  at 3000 (the search's pages hold `s_clustered` now, past the tiles).

## 2026-11-12: two players' difficulty boards; BREAK leaves a game

* **The difficulty's boards** (`level.c InitDifficulty`, two players): the original draws its
  `picSelectDifficulty + backgroundID` picture (PICT_x004, "Select Difficulty" in each level's
  own lettering) as both boards' background, the digits 1-4 on it (score.c's font), and at the
  row's ends `SurfaceDrawBlob` of kGray with kEasyGray / kHardGray - which are not grays but the
  words "Easy" and "Hard" (the gray row's last frames, through the blobs' mask; their alpha is
  empty, so the port's gray tiles there were blank).
  * `build_assets.py select_board`: the picture with the digits drawn on at the original's place,
    at the board's size, quantised with the level's screen (below its faces: the same palette),
    stored as `ASSET_SELECT_n` (three LZSA2 pieces of 32 columns; none for 2300, which has no
    picture: its board stays, as the original's picture not found).  `SCREEN_VERSION` 4.
  * `draw_column.c DrawBoardPicture` (bank 23, beside level.c; was a stub in draw.c):
    `video_board` copies the board's columns into Layer 2's screen not shown (only the next
    `video_load_screen` writes it), then unpacks the select board over the shown one; at
    `ChooseDifficulty`'s picBoard / picBoardRight it copies the board's own back.  Host:
    `video_sdl.c` the same with a copy of its own.
  * The words: tiles of the gray frames 25-27 from the sheet through the mask, in the tilemap's
    palette 8 (`PAL_WORDS`: a charred palette, no tile's since the scorch became sprites), drawn
    by `DrawBoardDigit` before the first digit (in bank 23: the same in main memory's
    `SurfaceDrawBlob` left the stack under its 768 bytes).
* **BREAK** in a game (`main.c`, after each tick, the keys as `CheckKeys` read them): back to the
  menu - the original's pause dialog's "End Game", without the dialog.  There was no way out of a
  two-player game before.
* Tests: `main.c g_start_2p` (`$CC_2P` on the host) starts a game of two players with
  `g_start_level`; `tools/screen_check.py --two`.
* Main memory: 802 bytes for the stack (was 845).
* Checked: `tools/screen_check.py --two` 0 pixels differ at frame 800 (both boards choosing) and
  1150 (both chosen, by the 8 seconds' time-out: the boards' own back, the grays dropped); the
  default `tools/screen_check.py` 0.  BREAK in JNext (a script setting its bit in `g_key_rows`
  as `key_down` runs: JNext cannot press the extended keys) during the difficulty choice: the
  title menu.

## 2026-11-12: the loading screen until the menu; the menu shown with its items dark

* **The loading screen stays up** until the menu's screen is shown, through the music's set-up
  and the title song's loading (some seconds), which were a black screen.  The loader
  (`tools/nex_stub.asm`) now fades the picture in Layer 2's *second* palette, in use - with its
  second screen (pages 214-223), that is the game's `s_l2` 1 (`video_load_next.c`) - and
  `video_init` takes it as it is (screen 1 shown) instead of blacking it out; the first screen
  loaded goes into screen 0 and replaces it at once.
* **The menu's first frame**: its screen's palette has the items lit (the menu reads their lit
  colours from it), and they were darkened only after it was shown - a flash of every item lit.
  `video_load_screen( asset, VIDEO_HOLD )` now loads without showing, `video_l2_palette_next`
  writes the held screen's palette, `video_show_screen` shows it: the menu darkens its items
  first, so it appears with the logo and the items dark, the chosen one then lit as before.
  (`VIDEO_FACES` for the levels' screens, which were `faces` 1.)
* Main memory: 786 bytes for the stack (the two new far calls' stubs).
* Checked in JNext: screenshots from frame 550 to 700 the loading screen, the menu shown at
  frame 746 with every item dark, then One Player lit; the menu again after BREAK in a game.
  `tools/screen_check.py` 0, `--two` 0.

## 2026-11-12: the continue dialog

A one-player game lost with credits left asks to continue (the original's pause.c
`HandleDialog( kContinueDialog )`); before, a continue was always taken.

* `src/game/pause.c` (new, bank 22): the original's `HandleDialog` for the dialogs the port has
  (so far the continue): its random numbers as the dialog opens (`RandomBefore( 250 )`, then
  four points of the board: none used, but taken, as the pieces after them come from the same
  generator), `kWhomp`, then on "No" the original's end - `ChooseMusic( -1 )`, `AddHiscore`,
  `ShowGameOverScreen`, `showStartMenu` - and on "Yes" its new round.  `stubs.c`'s stand-in is
  gone (main memory: 822 bytes for the stack, was 786).
* The dialog itself, `PortContinue` (port.h; `src/menu.c`, the front end's bank), the Next's
  way: on the player's board, empty by then, in the score's font as the settings page's -
  "CONTINUE", YES and NO (the chosen in yellow; left/right or up/down move, ENTER, SPACE or fire
  chooses, BREAK is NO, as in a game it leaves), the countdown, the credits left.  The countdown
  is the original's: 9 to 0, 100 ticks a digit, `kContinueSnd` at each after the first, NO past
  0.  The game's clock (`g_ticks`) and the pieces' seed run on meanwhile.  The checks' stand-in
  (`draw_stub.c`) continues; their traces end at a round's end, before it.
* The host's screenshot (`$CC_SCREENSHOT`) now exits once taken: returning "closed", a loop
  that took that as an answer (the dialog's NO) went on to another frame and wrote its
  picture over the first.
* Checked: in JNext (seed 0xa4a5, level 1, nobody playing: the player loses at tick 2351, the
  dialog at frame 2807): ENTER continues (credits 4, a new round); T (player 1's right) then
  ENTER, NO, the menu; nothing pressed, the menu when the count passes 0.  `screen_check.py
  --frame 3300` (in the dialog, its countdown at 4) 0 pixels differ; the default and `--two` 0.
  `logic_check.sh "1 10" 1 1` the same.

## 2026-11-12: high scores - the name typed, the table kept in candy.ini

At a game's end (`AddHiscore`: the continue dialog's NO or count, the credits run out, the
game won), a player against the computer whose score is at least the table's 10th types a name.

* `hiscore.c AddHiscore`: the original's check (`score >= scores[n]`, one player against the
  computer) and insertion (those below moved down, the 10th lost); the dialog, the original's
  `HandleDialog( kHiScoreDialog )`, is the port's `PortHiscoreName` (`src/menu.c`), the name on
  `AddHiscore`'s stack (the menu's bank cannot see this one's); then `config_save`.  The best
  combo's part (its own dialog and name, with `ShowBestCombo`) is not yet.
* `kNameLength` 11 (was 40): names of 10 characters, as the board shows them; the tables in
  bank 23 smaller by 580 bytes (bank 23: 546 free).
* The dialog, on the player's board as the continue dialog's: "HIGH SCORE" (yellow), the score,
  "YOUR NAME", the name and a blinking dot for the cursor, "PRESS ENTER".  The letters, digits,
  SPACE and '.' (the Next's key, or SYMB + M) type, in capitals (the font's) - kPlace; DELETE or
  CAPS + 0 takes one back - kClick; ENTER with a name ends it - kSquishy.  A key held as it opens
  types nothing.  The host: backspace is DELETE, '.' the Next's '.'.
* `candy.ini`: `hiscore=SCORE NAME`, ten lines best first, read at the start (`PortSetHiscore`:
  the names in capitals) and written by `config_save` (`PortGetHiscore`) once the table is not
  the original's - at each new high score, and with the settings.
* Main memory: 801 bytes for the stack (the new far calls' stubs).
* Checked in JNext (`--esxdos-stub-root`, writable, a candy.ini of ten scores 90 to 0; seed
  0xa4a5, nobody playing, the continue's count run out): the name dialog at frame 3642; A N D Y
  SPACE 2 M, DELETE (its bit set in `g_key_rows` as the dialog reads the keys: JNext cannot
  press it), ENTER: the menu, and candy.ini's last line `hiscore=0 ANDY 2` (score 0 takes the
  10th's place, as the original's `>=`), the others kept (in capitals).  The host's picture of
  the dialog.  `logic_check.sh "1 10" 1 1` and `z80_check.sh 10 1 ""` the same;
  `screen_check.py` 0, `--two` 0.

## 2026-11-12: the best combo - its replay from the menu, its record and name, in candy.ini

"High Scores" in the menu now replays the best combo (the original shows its high score table
first: that page is next).  A player's best combo is recorded at a game's end with a name.

* `hiscore.c ShowBestCombo`, the original's "biggest kludge": a game of `kAutoControl` against
  nobody at the combo's level, its board and pair set, the pair placed, and the auto-control's
  `hiScorePattern` (wait 60, drop, wait for the chain, wait 60, `kComplete`) plays it;
  `EndTutorial` (stubs.c) now ends it (`showStartMenu`), as the original's.  Not the original's
  balloon nor fades.  `hiScorePattern` is in `control.c` (const, bank 22), where `AutoControl`
  reads it: hiscore.c's data is in its bank, 23, not mapped there.  main.c: `MENU_HISCORES`
  calls it in place of `InitGame`/`BeginRound`; BREAK leaves it as a game.
* Its texts (`PortBestCombo`, menu.c): "BEST COMBO" (yellow), the name (in capitals), "n POINTS"
  on the right board, empty in the replay (the original writes them on the backdrop, top and
  foot).  On the Next the screen is the level's own (the default combo's, the tutorial's, 2300).
* `AddHiscore`: the original's three cases (a high score and the best combo, the best combo, a
  high score), each its own dialog, are one call of `PortHiscoreName` told which (`what`:
  `kPortHiscore`, `kPortCombo`, and in a game of two `kPortPlayer1`/`2`, whose combo, on whose
  board, "PLAYER n" for "YOUR NAME"), then each table set as the original's.  The dialog shows
  "HIGH SCORE", "BEST COMBO" or both, and the score (the combo's points if only the combo).
  As the original, only a player at the keys submits combos (zap.c), and the replay, as nobody
  plays it at a level's multiplier, scores no more than the combo did.
* `candy.ini`: `combo=VALUE A B M G LV X R PLAYER GRID NAME` (hiscore.h `Combo`'s order; the 78
  cells a hex digit each, by columns), read at the start (anything amiss skips it;
  `ShowBestCombo` checks the level, as the original), written once it is not the original's.
* Memory: `potentialCombo` (202 bytes) moved out of main memory into bank 21 (always mapped:
  `src/bank_data.asm`; the C's own for the host and the checks); main memory 943 bytes for the
  stack (was 801).  Bank 23 is nearly full (36 bytes free): `AddHiscore`'s cases as one call
  saved the 179 it was over.
* Test hook: `g_start_level` 255 starts the replay (main.c).
* Checked: `screen_check.py --level 255` at frames 640, 720, 800 (the drop, the chain) 0 pixels
  differ.  In JNext: the menu, down twice (A), ENTER: the replay at frame 963, back to the menu
  at 1217.  A candy.ini of a 1-point combo "Test": its replay shows "TEST / 1 POINTS".  A game
  (seed 0xa4a5, level 1, E/T/R pressed every 23 frames) with a combo of 40 (frame 2265), the
  continue's count run out, the dialog "BEST COMBO / 40 / YOUR NAME" at 5709, NEXT, ENTER:
  candy.ini `combo=40 6 6 0 0 1 3 3 0 ...A6...26 NEXT`; replayed from the menu, level 1's
  screen, "NEXT / 40 POINTS", the replay's own combo 40.  `logic_check.sh "1 10" 1 1` and
  `z80_check.sh 10 1 ""` the same; `screen_check.py` 0, `--two` 0.

## 2026-11-12: the continue dialog chosen with the drop key

* `PortContinue`: a player's drop key (the menu's down: cursor down, joystick down) chooses, as
  ENTER, SPACE and fire do; left, right and rotate move between YES and NO.  Before, every
  control moved, and only ENTER/SPACE/fire chose - none of them a player's own key.  A drop held
  as the dialog opens chooses nothing (it is the keys' change that counts).
* Checked in JNext (seed 0xa4a5, level 1, the dialog at frame 2807): A (player 1's drop): a new
  round, 4 credits; T then A: NO, the menu.

## 2026-11-12: the music plays on while a screen loads; no last game's sprites in the replay

* The pack's reads no longer stop the song (`pack_next.c pack_call`: `music_hold`, was
  `music_quiet`): only a song's loading does (`ChooseMusic`, as before: its loader uses the
  mixer's pages).  `g_mus_quiet` bit 0 is that, bit 1 the reads: either stops the game's clock
  (the half frames not counted), so the game does not hurry after a load.  So the menu's song
  plays on into the best combo's replay (`BeginRound( false )`), and a level's screen loads
  under its song.  A screen's load takes longer with the song mixed meanwhile (the replay's:
  about 22 frames, was 14).
* The reads in pieces of 1K at most (`pack_read`, in asm: sdcc's loop was 69 bytes): each
  esxDOS call holds the interrupts off, and an interrupt held past its half makes the copper
  play a half again.  JNext answers esxDOS at once, so how long a real card's read of 1K takes
  is not measured here.
* `LoadStageScreen` clears the pairs', next windows' and boards' sprites: the replay after a
  game showed the last game's (the right board's pair, both next windows: nobody draws them).
* Main memory: 883 bytes for the stack (was 943).
* Checked: JNext, the menu then High Scores (builddir60): the DAC writes against s3mplay_host's
  title song, 99018 samples from the menu's start through the replay's load, 0 differ.
  `music_check.py 1 0` the same (late 0).  After a game left with BREAK, High Scores: the replay
  with no other sprites.  `screen_check.py` 0, `--two` 0, `--level 255` 0.

## 2026-11-12: the bitbymonster logo on the settings page

* `src/img/bitbymonster.png` (88x46, the author's) at the settings page's bottom right (x 224,
  y 190: 8 from the right, 20 lines from the foot).  It is in the menu's Layer 2 picture
  (`build_assets.py menu_screen`, `LOGO_AT`), on black there, in palette entries of its own after
  the items' (`LOGO_PAL0`, `LOGO_PENS`: its 59 colours exactly, as the Next's nearest - pixel
  art, not dithered), which the menu keeps black and the settings page lights (`menu.c`; the
  colours read with the items', from the pack).  The rest of the menu's picture has 85 colours,
  was 144 (its mean error 1.29 against 1.11: hardly seen).
* (Darkening the held palette goes through a stack buffer: its code is in bank 23, which cannot
  see the menu's bank.)
* Checked in JNext: the menu (the logo black), the settings page (the logo), BREAK back to the
  menu (black again).  `screen_check.py` 0.

* (2026-11-13) The logo's colours merged to 24 (`LOGO_COLOURS`: Ward's, the closest pair by their
  pixels at a time, so its small spots keep their colours), not its 59: with 85 left the menu's
  picture dithered CANDY's yellow Y green (seen on the machine).  Now 120 for the picture; the Y
  yellow again (JNext), the logo hardly changed.
* (2026-11-13) The logo 16 lines lower, at y 206 (4 lines from the foot, level with DONE): the
  20 lines' margin left it short of the bottom.

## 2026-11-13: the settings page without "Defaults"; DONE within the safe area

* The settings page's rows end at tile row 27 (lines 220-235), within the 16 lines from the foot
  that a television may not show: "DEFAULTS" (the controls' defaults) dropped, DONE moved up to
  its place.  (The menu's bottom row of items is within that too; the logo, at y 194, ends at 240.)
* Checked in JNext: the page, down to DONE (yellow), ENTER: `config_save`, the menu.

## 2026-11-13: the high scores' page

"High Scores" in the menu now shows the table first (the original's `ShowHiscore`), then the
best combo's replay.

* `menu.c ShowHiscore` (hiscore.h's, the port's own): a level's backdrop at random
  (`RandomBefore( 12 )`, as the original's `RandomBefore( kLevels )`), "HIGH SCORES" in yellow,
  the ten rows - rank, name (in capitals: the default table's are not), dots, the score to the
  right - in the score's font on the tilemap (tile rows 3, 7-25: within 16 lines of the foot).
  Any key goes on to the replay; BREAK to the menu (`showStartMenu`).  The original's colours
  fading from white down the rows, and its fades, are not done.
* The backdrops: `build_assets.py backdrop_asset`, each level's PICT_n+1 alone as a screen (no
  faces), dimmed to half (`HISCORE_DIM`) so the text reads over it; `ASSET_BACKDROP_0-11`
  (the pack about 450K larger).  The song plays on while it loads.
* DELETE (or CAPS + 0) held as the page opens clears both tables, as the original's
  (`PortResetHiscores`, hiscore.c), and `config_save` (its lines go: the tables are the
  original's).
* Memory: main memory 852 bytes for the stack; bank 23 has 13 bytes left.
* Checked in JNext: the menu, down twice, ENTER: the page (a candy.ini's table, and the default
  one); A: the replay.  DELETE held (its bit set in `g_key_rows`) as it opens: the default table,
  candy.ini's lines gone; BREAK: the menu, no replay.  `logic_check.sh "1 10" 1 1` the same;
  `screen_check.py` 0, `--level 255` 0.

## 2026-11-13: the one-player layout; a level's screen from its parts

A game with nobody on the right (the best combo's replay; solitaire, later) now has the
original's one-player layout: the board in the middle, the next window, the opponent and the
stage to its left, the gray monitor above the board, the score at the left, level with the
board's foot (notes/design.md, "The layout").

* `build_assets.py`: a level's screen is now its parts (notes/design.md, "A level's screen, from
  its parts"): the backdrop, the boards' pictures, their strips, the next window, two sets of
  faces (one for each layout's place), with a table of their offsets.  The palette is chosen
  from both layouts' screens; the two-player screen's mean error is as before (levels 1, 3, 12:
  2.29, 1.59, 2.10 before, 2.29, 1.59, 2.11 now).  `LAYOUTS`, and `assets.h LAYOUT_2P`,
  `LAYOUT_1P` for `src/layout.h`.
* The high scores' page uses a level's screen's backdrop, its palette halved (`VIDEO_DIM`): the
  separate dimmed backdrops are gone.  The pack is 5,296,867 bytes, 5.5K smaller than with them,
  and with the one-player layout's faces.
* `layout.h`: each layout's places; `draw_column.c SetLayout` (from `level.c InitGame`) chooses one,
  clearing the tilemap when it changes.  draw.c, draw_column.c, the loader, `video_opponent`,
  `video_board` and the menu's texts on the boards use it.
* The replay's texts (`menu.c PortBestCombo`) in the one-player layout's panels, which the
  replay does not use: "BEST COMBO" in the gray monitor's, the name on the stage's line, its
  points in the score's.
* `video_load_next.c`: `s_part` (a part's pieces into a screen; `video_board` uses it too),
  `s_face`; `music_far.c` moved to bank 22 for the room (bank 23 has 35 bytes left).  Main
  memory: 953 bytes for the stack (the layout's tables gone from it).
* Checked: `logic_check.sh "1 10" 1 1` the same; `music_check.py 1 0` 0 differ (the music's code
  moved bank); `screen_check.py` 0 for a game against the computer, `--two`, and `--level 255` (the
  replay, in the new layout); JNext: the high scores' page (dimmed) then the replay.

## 2026-11-13: from the high scores to the replay without a bare screen

Before, a key on the high scores' page cleared the table at once: its dimmed backdrop stood bare
while the replay's screen loaded (53 frames), then that showed bare for 7 more (the boards and
texts drawn after it), then the combo.  Now:

* `menu.c ShowHiscore` sets the one-player layout as it opens and, after the key (not BREAK),
  loads the best combo's level's screen held (`VIDEO_HOLD`), behind the table, which stays.
  `draw.h g_screen_held` says which; `draw.c LoadStageScreen` does not load it again.
* `video_load_next.c`: a held screen hides the tilemap (NR 0x6B) until it is shown, and
  `g_l2_held` says one is waiting; `video_frame` shows it if nothing else has: the replay's
  board and texts are drawn by then, so it appears whole.  (The menu's held screen is shown by
  the menu, as before; a level's screen in a game is still shown as it loads.)
* Left: between the load and the replay's first frame, the dimmed backdrop alone for 30 frames:
  the setting up (`RedrawBoardContents` 5 times, about 4 frames each with the music: 10,000
  cycles a cell, `SurfaceDrawBlob` 7,000 of them, even an empty one).
* Bank 23 has 11 bytes left; the stack 920.
* Checked: JNext with the card's `candy.ini` (a best combo at level 6), a picture every 2 frames:
  the table up during the load, then the backdrop alone, then the replay complete in one frame;
  `screen_check.py` 0 for a game, `--two`, `--level 255` (frames 579 and 1300).

## 2026-11-13: the songs prepared at build time; loading them 10 times faster

A song's load was nearly all the Z80's work, not reading: profiled in JNext (whose esxDOS reads
cost nothing), the title song's 200 frames were `s_read_sample` 127 (flipping signed samples to
unsigned, a byte at a time, through `s_far_copy`'s 256-byte copies: 21 more), `s_scan_pattern` 30
(the channels with notes), `io_read` 0.2.

* `tools/s3m_prep.py` (from `build_assets.py`): each song as the loader keeps it: samples 8-bit
  (16-bit: the high bytes) unsigned, cut at their loops' ends, their headers as the loader's
  checks leave them, the data after the rest of the file; "CC" at 0x36 and `song.used` at 0x38
  (reserved bytes).  The pads (1K a sample) are still made by the loader: stored, they would add
  300K to read, more than their few frames.
* `s3m_load.c` (candycrisis: ...): a prepared file's samples read straight into far memory, then
  padded; no clamp to the file's end (done); no pattern scan.  Other files load as before.
* Measured (JNext, 60Hz): the title song 200 frames to 16.5; level 1's 118 to about 16.  On a
  real Next the SD card's reading comes on top (not measured).  The .nex 40K smaller (the data
  past loops' ends).
* Checked: `tools/s3m_prep.py --check` on all 15 songs: the loader (compiled for the host,
  `tools/s3m_load_dump.c`) leaves the same `song_t` and far memory, byte for byte, for each
  prepared song as for its original (it found the clamp to the file's end cutting a looped last
  sample's length, fixed).  `music_check.py` 0 1 2 3 4 5: 0 differ.  Levels 6 to 12 differ in
  `music_check`, the Next silent from a point (level 6 from the start, its alignment): the same
  with the build before, at the same samples, so not this change (the next entry: the check's).

## 2026-11-13: music_check for every level

Levels 6 to 12 differed in `music_check` with every build: two faults in the check, none in the
music.

* Levels 7 to 12: the round ended within the 30 seconds (the computer against the computer; level
  12's at 8.2 s), and `EndRound` stops the song (`ChooseMusic(-1)`) for the win's or loss's
  sample: the check compared that silence with the song.  `music_check.py` now logs `music_go`
  and the first `EndRound`, and compares only to 6 frames before it (the song stops a frame or
  two before that frame), and says so.
* Level 6: s3mplay's `tools/dac_compare.py` aligned the traces where 300 of the host's samples,
  a second in, first appear in the Next's: song 133 has that stretch earlier too (music repeats
  exactly), so it aligned 716 samples early and everything differed.  It now takes, of all the
  stretch's matches, the one with the fewest differences (s3mplay 1a8111d; 99bb412: the stretch
  one with some variety, as a flat one matched everywhere and took hours), and an
  optional last host sample, for the round's end.
* Checked: `music_check.py` 0 to 12: 0 differ, levels 6 to 12 to their rounds' ends (8.2 s to
  32.1 s).

## 2026-11-13: the version, X.Y.Z (rainbowislands' scheme)

* `tools/version.py`, `tools/make_release.sh` (rainbowislands'), `src/version.h.in` through
  meson's `vcs_tag` (`CC_VERSION`): on `release_X_Y`, X.Y and the commits since `vX.Y.0`; on
  main, 0.0 and the commits since the first.  CLAUDE.md "Versions".  (rainbowislands' `--dev`
  header is not used here yet.)
* The menu shows "V" and it in the score's font at its foot, on the left (tile row 27, lines
  220-235: the last a television is sure to show), the first time it opens, for 120 ticks
  (2 seconds); a choice clears it sooner.
* Checked: JNext (builddir60): "V0.0.67" at the menu's first frames, gone 2 seconds later.
  Bank 18: 13,853 bytes; the stack 920.

## 2026-11-13: solitaire

* The menu's "Solitaire Crisis" on (`menu.c ENABLED`); `main.c` starts it as the original's
  level.c does: `InitGame( kPlayerControl, kNobodyControl )`, so the one-player layout, the
  level going up with the score (`players.c RetrieveBlobs`: the screen, the song and the
  opponent the next level's, mid-game).
* `players.c`: `levelClear[]` (port: `static const long`): the original's `int` is 32 bits; on
  the Z80 35,000, 500,000 and 1,000,000 overflowed (level 4 to 5 would have come at once), and
  a local table was copied onto the stack at each piece.
* Test hooks: `g_start_solo` (`$CC_SOLO`), `screen_check.py --solo`.  The trace checks:
  `CC_TRACE_SOLO` (the reference build and the port's trace main: nobody on the right),
  `logic_check.sh`/`z80_check.sh` a fourth argument, solo seeds (default 1); z80_check takes
  `$CC_TRACE_TICKS` too.  The trace's tick counter `uint32_t` (16 bits on the Z80 wrapped at
  65,536).
* Checked: `logic_check.sh` solitaire, the computer playing: levels 1, 3, 5 and seeds 1, 2 the
  same for 20,000 ticks, and 150,000 from levels 1 and 5 (from level 1: four level-ups, to level
  5); `"1 10" 1 1` all the same.  `z80_check.sh` from level 1, 150,000 ticks: the same to the
  trace counter's wrap at 65,536 (level 4 by then, 13,000 ticks in it without going up: so
  35,000 is compared right).  `screen_check.py --solo --autoplay` (ticks 609, 909) and `--solo`
  (a player's: the stage line) 0.  JNext: the computer's solitaire to level 2 at frame 18,006,
  the level's screen and song, the board kept, no music half late.

## 2026-11-13: the tutorial

* The menu's "Tutorial Mode" on; `main.c` starts it as the original's level.c: `InitGame(
  kAutoControl, kNobodyControl )`, `kTutorialLevel`, `InitTutorial`.  BREAK leaves it (the
  original's pause has "Skip Tutorial").
* `src/game/tutorial.c` (bank 19, new, pages 38-39): the original's tutorialPattern and balloon
  logic (the text typed a character each 2 ticks, the opponent chattering), with control.c's
  AutoControl and hiScorePattern (bank 22 had no room for the tables).  Changes: the message
  "press 'esc.'" says "To leave the game, press 'BREAK'." (`PORT_ORIGINAL_TEXT` for the checks);
  key names are the Next's (`keys.c PortKeyName`, player 1's keys); the library's string
  functions written as loops (in main memory otherwise).
* `src/balloon.c` (bank 19): the balloon drawn into Layer 2 as the original draws into its
  screen: a white rounded box, the tail the font's characters 1 and 2, the original's balloon
  font (PICT_253) at half size in 4 inks (`build_assets.py balloon_asset`, `BALLOON` in the
  pack, loaded into bank 19 by `InitTutorial`), its place the original's halved, right and
  bottom at (110, 128): left of the board, above the opponent.  The shown screen is copied into
  Layer 2's other at the start, and each balloon erased from it.  The tutorial's screen (2300)
  is quantised with a swatch of the four greys, so its palette has them exactly.
* `main.c`: `StopBalloon` before each game (the original's is in ShowBestCombo, in bank 23,
  full): a tutorial left with a balloon would otherwise type on in the replay.
* `tools/far_stubs.py`: `--group PAGE` (a bank's files call each other directly) and
  `far_local:` comments (no stub): 7 of bank 19's 11 functions have none.  Main memory: 798
  bytes for the stack; bank 19 7,071 bytes free; bank 22 1,862 (AutoControl gone from it).
* The checks: the tutorial traced (`CC_TRACE_TUTORIAL`; the reference's EndTutorial fade left
  out when tracing: it waits for the clock); the trace's output without printf (the Z80's is
  1.7K); z80_check's binaries split (CLAUDE.md), each checked under 64K.
* Checked: `logic_check.sh "1 4 8 12" "1 2" 1 1` all the same, the tutorial to its end (8,946
  ticks); `z80_check.sh 1 1 "" "" 1` the same, the tutorial too (and solitaire from level 1,
  150,000 ticks, before these changes); `screen_check.py` 0 for a game, `--two`, `--level 255`,
  `--solo`, `--tutorial` (ticks 304, 504, 904, 1404, 2404); JNext: the tutorial through to its
  end (frame 9,549), 41 balloons, no music half late, the key names ('T'), the menu's items lit.

## 2026-11-13: the tutorial's text at two thirds

At half size the balloon font was hard to read.  Now two thirds (`build_assets.py`
`BALLOON_ROWS` 16, 4 bytes a column), and the balloon laid out for the Next's room
(`balloon.c BalloonOpen`): each message's words wrapped to 92 pixels (the original's line
breaks as spaces, but a blank line), 13-pixel lines, the box's right at 110 and its tail's
bottom at 128 (the tallest message, 7 lines, from line 13).  The logic is the original's still
(`tutorial.c` types the message as it was, tick for tick); only where each character is drawn
is the port's: `BalloonChar` takes its place in the message.  Bank 19: 4,589 bytes free.

* Checked: `logic_check.sh` the tutorial the same (8,946 ticks); `screen_check.py --tutorial` 0
  at ticks 502, 2402, 5398, 7995; the host's balloons through the tutorial, the tallest above the
  opponent.

## 2026-11-14: the hints' glow

`src/glow.c` (bank 19): the original's SurfaceDrawColor, from players.c GlowBlobs (each 3 ticks,
the blobs that would pop with the falling pair, tinted towards their colour's glowColors by
glowArray's weight, out of 256, up to half).  Here the blob's tiles are put in a palette of
their own, its colour's pens so blended (in the Next's 3-bit components): the tilemap's palettes
7 and 9-13, free since the charring is drawn by sprites, each given to a colour while it glows
and taken back after 9 ticks unused (at most four colours glow at once: each player's pair's
two).  When the pair lands, PlaceBlobs draws the blobs again in their own palettes, as the
original redraws them.  The colours' own pens are read from the pack once (`GlowInit`, from
LoadStageScreen).  `SurfaceDrawColor` left draw.c: main memory 785 bytes for the stack; bank 19
3,222 free.

* The hints are the original's: levels 1 and 2 (and the tutorial, and a two-player game's easy
  and medium); a blob glows only when the pair, put down beside it at a column's top, makes four
  (`ChooseGlowingBlobs`), which in a computer's game was never (in 1,500 ticks, chains of 3 at
  most) - the traces have the glow grid, the same as the original's.  The tutorial's glow from
  tick 2,592.
* Checked: the host's tutorial, the red pair pulsing (frames 2593-2635); `screen_check.py
  --tutorial` 0 at ticks 2601, 2616, 2631 (glowing); a game and `--two` 0.

## 2026-11-14: the game over screen

* `menu.c PortGameOverScreen` (the original's level.c ShowGameOverScreen; the empty one in
  main.c gone): the picture (PICT_303, `build_assets.py picture_asset`: 320x240 in the middle of
  the 256 lines, as the menu's; `ASSET_SCREEN_GAMEOVER`, 10 pages and a palette) loaded behind the
  game's last frame (VIDEO_HOLD), the tiles and sprites cleared, then shown; 180 ticks (3
  seconds) or a key - one let go first, as the game's keys may be down as it ends.  As the
  original: after a one-player game's or solitaire's last credit, after the high score's name.
* Main memory: 777 bytes for the stack (its stub; 9 above the least).
* Checked: JNext, solitaire left alone: the game lost at frame 4,147, the picture shown at 4,161,
  the next game (the test hook's) at 4,343; `screen_check.py --solo --frame 4220` (tick 3,613,
  the picture) 0.

## 2026-11-14: the start and each game's start out of main memory

`main()`'s start-up (the video, the pack, the settings, the music, the test hooks' environment)
and each game's start (the menu's item, or the test hooks', and InitGame/BeginRound...) are
`menu.c PortStartup` and `PortMenu`, in the front end's bank 18; main() keeps the banks' mapping
and the game's loop.  Main memory: 1,025 bytes for the stack (777 before); bank 18 2,049 free.

* Checked: `screen_check.py` a game and `--tutorial` 0; JNext: the menu (and the version) as
  before; `music_check.py 0 1` 0 differ, none late.

## 2026-11-14: the bomb's blast

* The original draws a frame of PICT_205 (14 of 72x72) through its mask, PICT_206, on the board's
  sprite surface each tick (zap.c, SurfaceBlitAlpha).  The sprites have 4 patterns free (124 of
  128 used) and no free palette, so (`build_assets.py blast_asset`, `src/glow.c`):
  * each frame at a third, 24x24, in a 32x32 square of 4 patterns, shown at twice the size
    (`video_sprite`'s `VIDEO_X2`: the Next's X2/Y2 attribute, and the host's model): 48x48, the
    board's two thirds, in front of the board's sprites (draw.c DrawSprites);
  * no alpha: shown where the mask is over 0.45 (a dither, tried, was noisy at twice the size);
    in blob colour 4's palette, the nearest of the sprites' palettes to its yellows and whites;
  * the frame's 4 patterns copied into SPR_BLAST's each tick (`video_sprite_patterns`, the
    interrupts off: the music's interrupt puts the sprites up through the same port), from
    BLAST_PAGE (page 35), loaded at the first level's screen.  Both players' blasts at once
    share them.
* Main memory: 857 bytes for the stack (DrawSprites' blast, 136 bytes); bank 19 2,299 free.
* Checked: the host's tutorial, its bomb at tick 8,488: the flash, the fire, the smoke; 
  `screen_check.py --tutorial` 0 at ticks 8,485 and 8,489 (the blast).

## 2026-11-14: the opponent's glows and panic; the shadows left out

* The opponent's glows (the original's opponent.c UpdateOpponent: areas of the face, from
  PICT_51xx's second and third rows, tinted towards the character's glow colours by its glow
  arrays; and its panic, the whole face towards yellow by glowArray while the computer's board
  is nearly full): by palette.  `build_assets.py`: each level's screen quantised by classes
  (`quantise_classes`): the face's pixels (its outline's coverage over 0.25) in entries 192-255,
  split between the face and each glow's area (64; 44 + 20; 36 + 14 + 14, by the glows the mask
  has); the rest in 0-191; the backdrop alone dithered with 0-191 only.  `assets.h FACE_RANGES`.
  `glow.c OpponentGlow`, from draw.c DrawOpponent (each time the original would draw the face
  again): the 64 entries from the screen's own (read at its load, `GlowInit`), tinted, written
  to the shown palette.  SCREEN_VERSION 6.
* The cost, mean colour error (Lab) of the two-player screen: level 1 (no glows) the rest 8.34
  as before, its face 7.76 to 7.94; level 4 (two glows) the rest 8.60 as before, the face 2.14
  to 2.24.  (The backdrops need no more than 192 colours.)
* The blast's sprites moved into bank 19 too (`BlastSprites`, from DrawSprites): main memory
  907 bytes for the stack; bank 19 910 free.
* The shadows (the falling pair's and the next window's, a soft dark halo): left out, as decided
  with the user: no sprite pattern left, the sprites have no alpha, and darkening Layer 2 each
  tick costs too much.
* Checked: the host: level 2's lizard's glow, level 8's star; JNext, the panic forced (a script
  setting emotions[1]): the face pulsing yellow, the backdrop not; `screen_check.py` 0 for level 2
  (ticks 162, 257) and 8 (tick 99), a game, `--two`, `--level 255`, `--tutorial`.

## 2026-11-15: the end of the game

* `src/ending.c` (bank 3, new: pages 6-7, as the user asked rather than loading code at run
  time - banks 0, 1, 3, 4, 6 were free), port.h PortTotalVictory (main.c's empty one gone): the
  original's RegisteredVictory.  Its 7 pictures (PICT_304-310) halved, 320x365, each in its own
  palette (`build_assets.py ending_picture`), scrolled through 256 lines over 250 steps of 4
  ticks (NR 0x17, Layer 2's rows a ring: a row copied in as it comes in), faded in and out by the
  palette; song 14.  All read before the song starts (the pack's reads stop it) into pages 136-
  (233K compressed), each unpacked into the pages after as it comes.
* Its overlay (`ending_overlay`): the credits' bubble (the original's bubble font's letter), the
  credits (its hiscore and tiny fonts) and the message (here outlined: its white is fainter) as
  tiles over the game's (put back after: video_load_tiles), in the Next's layer mixing (NR 0x15
  layers 111, with NR 0x68 bits 6-5 the tilemap as the colour mixed: Layer 2 + the tilemap - 5,
  each 3-bit component): pen 5 leaves the picture, above lightens, below darkens, so the bubble
  lightens and its text darkens as the original's half-white bubble and black text; each faded
  by its palette.  The message fades in whole, not a letter at a time.  The host's model:
  `video_mix`, `video_l2_scroll`, `video_tile_patterns`.
* `video_next.c s_sprites` keeps NR 0x15's layer order (it wrote 0x2b, undoing the mixing).
* A key skips a picture (the original's mouse button); BREAK leaves.  Test hook: g_start_level 254.
* The level-12 overlap (deferred earlier): the round's bonus texts, sprites, were over the high
  score's name.  `menu.c PortHiscoreName` takes the sprites down while it is up.
* Main memory 884 bytes for the stack; bank 3 13,476 free.
* Checked: host and JNext through the pictures, skipping, back to the menu (its tiles and sprites
  as before), no music half late; `screen_check.py --level 254` 0 (tick 380), and a game,
  `--two`, `--level 255`, `--tutorial` 0; JNext from level 12 (the computer made to lose by a gray
  at its top): the win, the name entry clean, then the ending.

## 2026-11-15: development builds' test settings

* `src/dev.h.in` through meson's `vcs_tag` (`tools/version.py --dev`): `CC_DEV` 1 on main (0.0.Z)
  and any branch not a release's, 0 on `release_X_Y` (rainbowislands' RI_DEV).
* `candy.ini`, only `#if CC_DEV` (`config.c s_dev`): `level=N` (1-12): the one-player games and
  solitaire start at level N (the menu's; a two-player game chooses its own); `ending=1`: the end
  of the game's pictures at the start, once, then the menu.  Not in config.c's keys, so
  config_save keeps their lines.
* Checked: JNext with `level=7`, `ending=1`: the ending at the start, the menu after it, ENTER: a
  game at level 7.

## 2026-11-15: the opponent's glow cost 1.5 frames a call

The game felt slower and dropped keys since `75b3f09` (the opponent's glows and panic).  Bisected
by building each commit (`tools/game_load.py`, 40 seconds, the same seed; levels 3, 10, 11):
`22e7481`, `bc82100`, `af95006` 94.1%, 86.3%, 97.8%; `75b3f09` and HEAD 93.8%, 29.5%, 22.3%
(late ticks 100%).  `tick_profile.py --incl OpponentGlow`: **728K cycles a call** (a frame is 482K),
each time the face is redrawn while it glows or is in panic: 64 entries, each decoded, blended
and quantised with sdcc's 16-bit divisions (`* 255 / 7`, `/ 255`) and multiplies.

* `glow.c OpponentGlow`: a range's 8 levels a channel worked out once (`s_lut`, `glow_lut` in
  `src/glow_asm.asm`, the Z80N's `mul`; the C `glow_lut` beside it, which the host runs, is its
  specification), the divisions gone (x / 255 as `(x + 1 + (x >> 8)) >> 8`, n * 255 / 7 from a
  table), a range with no tint copied as the screen has it, and the entries written by
  `glow_range` (asm).  The same colours as before: the blend as `c + ((to - c) * w >> 8)` (or
  minus the rounded up product), checked equal to `(c * (256 - w) + to * w) >> 8` for all c, to
  and w up to 192.
* 728K to 90K a call (glow_lut about 13K a table, glow_range 11K a range).  `game_load.py`, levels
  3, 10, 11: 93.8%, 81.0%, 95.0% (late 48%, 47%, 28%).  What is left is still the feature's cost
  (levels 10 and 11 were 86.3%, 97.8% without it).
* Checked: the asm against the old formula in z88dk's simulator (`z88dk-ticks -mz80n`, a test
  program with `out (c),a` replaced by a store): all 7,328 lut entries (weights 0-192 in
  both stages, four colours) and both of `glow_range`'s paths equal; `screen_check.py` 0 for
  levels 2, 8, 4 and 10 (autoplay).  `src/game` is unchanged.

* `OpponentGlow` skips every other call while tinting (`s_face_skip`; the end of a tint, the
  restore, always runs): the pulse is slow.  `game_load.py` levels 3, 10, 11: 93.8%, 83.2%, 96.5%
  (late 48%, 42%, 25%).  `screen_check.py` level 4 autoplay 0.

* The tables (`glow.c s_tabled`, `GLOW_TAB_PAGE` 12, bank 6's first half, free: 2.8K made at run
  time, mapped at MMU1 only while `OpponentGlow` runs): the lut for the panic alone and for each
  glow alone, by frame (30 each), made the first time a frame comes (a glow's colour, its arrays
  and the panic's are constants of a level; `GlowInit` clears them), so nothing is made at a
  level's load.  Only a glow and the panic at once (about 21K as tables) is still made each time
  (`glow_lut`, 16K a range).  `glow_range` reads its table through `lutp`.  A call: median 13.5K
  (90%: the two together, 82K); `game_load.py` levels 3, 10, 11: 93.8%, 84.1%, 96.9% (the bench's
  level 10 has the panic on all the time, so the slowest case).  Next: the palette writes
  (`glow_range`, 11K a range of 44) are what is left.
* Checked: the host's pictures the same as before the tables, 24 (levels 2, 4, 10, 11, autoplay,
  frames 300-1300, a fixed seed; yellow panic frames among them); the asm's lut and range paths
  again in the simulator, with `lutp`; `screen_check.py` levels 2, 10 0.

* The palette writes' indices (`glow.c s_indices`, `glow_asm.asm glow_range`): each of the face's
  64 entries' three table indices made at `GlowInit` (page 12 after the tables: 192 bytes), and the
  table's bytes pre-shifted (red << 5, green << 2, blue >> 1, and blue's low bit: 32 bytes, so a
  table is 64 with its flag: 5.8K for the 90 frames).  `glow_range` copies the table to a fixed
  slot (`SLOT`, 0x3780, 32-aligned) and each entry is three lookups with only the low byte
  from the index, the partial byte in the shadow registers (the music's interrupt keeps them): no
  bit work in the loop.  `glow_range` 11.6K to 6.4K a range (median, 44 entries); `game_load.py`
  levels 3, 10, 11: 93.8%, 84.7%, 97.2% (before the glow feature: 94.4%, 86.3%, 97.8%).  What is
  left is `glow_lut` for a glow with the panic at once (17K a table, 0.75 a call on the bench's
  level 10).
* Checked: the simulator test of the new asm (all 7,328 table bytes and both `glow_range` paths
  equal to the C); the host's 24 pictures the same as the commit before; `screen_check.py`
  levels 2 and 10 0.

* The glow with the panic at once (the case a full computer board makes most: the panic is its
  board nearly full): each glow's table now keeps its levels as they are after the glow's blend
  and before the panic's (`mid`, 24 bytes after the 32 of the table, byte 40 on), and
  `glow_asm.asm glow_panic` makes the table with the panic from them: the panic's blend and the
  back to 3 bits only.  17.2K to 10.6K a table (the glow's own is made once a frame, 19K, kept).
  A call with both is about 21K (`tick_profile.py --fns`, level 10), the speeds as before
  (`game_load.py` 93.8%, 84.7%, 97.2%): the glow is no longer where level 10's time goes.
* Checked: the simulator, `glow_panic` against `glow_lut` with both weights (42,240 table bytes: 330
  weight pairs, 4 colour sets), and the rest as before; the host's 24 pictures the same as the
  commit before; `screen_check.py` levels 2 and 10 0.

* The game over screen kept clean: after `PortGameOverScreen` (shown inside `HandlePlayers`) the
  same tick still ran `UpdateOpponent` - `DrawOpponent` drew the face and its glow's palette
  over the picture - and `DrawSprites` - the next windows' blobs came back just before the
  menu.  `draw.c DrawOpponent` now does nothing once `showStartMenu` is set (the logic and its
  random numbers are untouched), and `main.c` leaves the tick's loop before `DrawSprites` then.
* Checked: on the Next (JNext build), the game over screen shows neither the face nor the blobs.
  Not re-run: `logic_check.sh` (no change to `src/game`), `screen_check.py`.

## 2026-11-15: the ending's text

* The credits' small text 1.4 times larger (`build_assets.py TINY_SCALE`; a line wider than the bubble's
  inside, `TINY_FIT`, is shrunk to fit, the titles too), their spacing 22 at least.
* The last Music panel (Chromatic Dragon) was clipped by the screen's foot: its bubble's v 340 -> 250
  (and the Source Port's, to match).
* The Source Port picture has a second bubble, top left: Spectrum Next Port / Bit By Monster /
  https://github.com/bitbymonster (`ENDING_CREDITS2`).
* Checked: host pictures 0, 3, 4, 5 by eye; `screen_check.py --level 254` 0 (tick 713).

## 2026-11-17: the title song kept through the high scores

* `TitleMenu` no longer stops and restarts the song when song 13 is already playing
  (`music_is_playing`, `music_far.c`; a stub returning false in the host's `stubs.c`): coming back
  from the high scores and the best combo's replay (`BeginRound(false)`, which leaves the music
  alone) the title song carries on.  From a game it starts at its beginning, as before.
* Checked: Next build; tried in JNext (the song is not reset on the way back to the menu).
  Not re-run: `logic_check.sh` (no change to the rules).

## 2026-11-21: grays' splat chunks left on tiles over the next column

* Seen on the Next: after grays land, now and then the two blobs beneath the new ones are left
  partly drawn until they animate.  Cause (`draw.c DrawGrayChunk`): a splat's chunks fly sideways
  over the neighbouring columns, and were drawn as tiles when inside `draw_redrawn`, which is
  only the *last* column redrawn.  With that column's bounce ending a tick before the splat's
  (grays landing a tick apart), its final redraw came first and the chunks' tiles after it:
  nothing cleans tiles, and they had replaced the blobs' own (a chunk's frame 22 over the gray's
  top half).  Now always a sprite, which `CleanSplat` cleans.
* Found by `$CC_CHECK_BOARD` (host build, `video_sdl.c s_check_board`): each board at rest (a
  piece falling, nothing bouncing or falling) has every cell's four tiles against its grid, a
  cell wrong for 30 frames reported with the column's dump; `$CC_WATCH=p,x,y` logs a cell's
  changes.  Before the fix, level 3 seeds 1 and 2 (`CC_AUTOPLAY=1 CC_SEED=n CC_LEVEL=3`) failed at
  frames 4038 and 3089; after, 12000 frames clean, and seeds 3-10 at level 5 for 100 s.
* Checked: `screen_check.py --autoplay --seed 1` 0 on the rebuilt Next build.  Not run:
  `logic_check.sh` (no change to the rules).

## 2026-11-22: the demo, and candy.dat

* GetIt downloads about 1.7MB at most (cause unknown; a guess: it buffers the file in the 2MB
  Next's free RAM), and the `.nex` was 5.8MB.  The pack is now in two parts (`build_assets.py`):
  the base, in the `.nex` (`pack_base.bin`), and the rest in `candy.dat` (the later levels'
  screens and songs, the ending's pictures and song), which sits beside the `.nex`.  `pack.bin`
  stays the whole pack (the host build, the checks).  Offsets are one range: `pack_seek`
  (`pack_next.c`, in asm) sends those from `PACK_BASE_SIZE` to candy.dat's handle.
* The base: the menu, game over, tiles, effects, the title's song (13), the tutorial's screen and
  song (0), then levels 1, 2, ... while the base fits `-Ddemo_limit` (default 1,400,000 bytes:
  the `.nex` is that plus ~260K of code, now 1,661,798).  `DEMO_LEVELS` in `assets.h` (3).
* `candy.dat` ends with a 16-byte header (`CCDATA`, `DATA_VERSION`, the data's size and checksum):
  `pack_open.c` (front end's bank, run once) opens it and checks it against the build's
  (`PACK_DATA_*`), so a file of other contents, or a download cut short, leaves the game a demo
  (`g_pack_full`, `g_pack_levels` 3 or 12), whose end screen says "not this version" if the file
  is there (`g_pack_stale`).  The header names the data, not the build: offsets are from its
  start, so code and base changes (the menu's picture, the title's song) keep the same
  candy.dat valid - one file serves many releases, until the later levels, their music or the
  ending change.  Bump `DATA_VERSION` (`build_assets.py`) when the code reads the data differently
  with the same bytes.
* The demo's rules, each a "(port: ...)" in `level.c`: `InitCharacter` gives no character for a
  level not in the pack, so the game's end follows the last one, `PortTotalVictory`, which in
  the demo (`ending.c`) is `menu.c PortDemoEnd` instead of the ending; `SelectRandomLevel` folds a
  random level into the demo's, after the random number.  The high scores' backdrop and the best
  combo's replay do the same.
* Main memory: the open and the check are in `pack_open.c`, out of it (the stack room is 852).
  `victory.c` moved to bank 3 for room in bank 23.
* Checked: with a base asset changed, `candy.dat` is byte-identical (same checksum); a file with
  a byte flipped gives the "not this version" screen; `logic_check.sh "1 6" 1 1 1` all the same; Next build in JNext: `screen_check.py
  --autoplay` 0, `music_check.py 4` and `2` 0 differ (level 4's song is read from candy.dat); level 3
  plays without candy.dat, level 4 shows the demo's end (an empty `--esxdos-stub-root`), the ending
  shows with it.  Host: `CC_DEMO=1` plays as the demo.  Not done: the download itself (needs the
  ESP/WiFi on a real Next), the demo's end screen is plain text, `sdcard_copy.py` copies the `.nex`
  only (JNext finds candy.dat beside the `.nex` in builddir).

## 2026-11-22: the download prototype (`tools/net_test/`)

* A small .nex (`net_test.c`, built by `build.sh OUT.nex HOST PORT PATH FILE [CHUNK]`) that fetches
  a file over plain HTTP through the ESP-01 (UART 0, AT commands) and writes it to the SD card,
  one ranged GET a chunk (the UART has a 512-byte FIFO and no flow control: nothing is written
  while the module is sending); `range_server.py FILE PORT` is a Range server for it (a LAN
  address: JNext refuses loopback).  Not part of the game yet; design in notes/design.md "Demo".
* In JNext (`--esp --esp-allow IP --esxdos-stub-root DIR --esxdos-stub-writable`): the whole
  candy.dat, 4,171,857 bytes, arrives byte-identical (`cmp`) in 20312 frames, 205 bytes a frame
  (~6.8 minutes at 50Hz: the wire's 115200 baud); 70,000 bytes with 8K chunks 183 bytes a frame,
  16K 199.  The program needs `ei` (the timeouts count the ROM's FRAMES) and the progress in
  place (the ROM console's "scroll?" waits for a key).
* Checked with curl: http://bitby.monster/ (GitHub Pages, custom domain) answers plain HTTP without
  a redirect, and a Range request with 206.  Not yet run on a real Next, or against bitby.monster
  from JNext/hardware; DNS names, a module that has not joined WiFi, and a connection that drops
  mid-way are untested.
* Download prototype, faster (net_test.c): the module and the Next's UART to 2Mbaud (AT+UART_CUR and
  the prescaler), an asm receive loop, the answer's header parsed after the connection closes;
  baud back to 115200 at the end.  In JNext 300,000 bytes arrive byte-identical (`cmp`) in 244
  frames (~1230 bytes a frame, ~60KB/s) against 205 before: the 16K chunks' per-request overhead
  is now most of it.  Overflow of the FIFO is reported ("FIFO overflow (raw ..)").  Not yet run
  on hardware in this version; KS1/KS2 boards untested (the UART ports are the same in the core).
* Download prototype on hardware (the user's Next, 1152000 baud works; 2000000 hung: the ESP lost bytes
  of the request, now paced in 24-byte pieces).  Overflows of the FIFO: the status on the first packet
  (`st 1d`) showed it full before the copy loop started, with only 36 bytes (`Recv 96 bytes`, `SEND OK`,
  `+IPD,`) ahead of it: the C that skipped them was too slow (rx_byte multiplied 32 bits a call) while
  the server's answer streamed in behind.  Now `rx_stream` (asm, interrupts off) takes the whole answer
  into RAM up to "\r\nCLOSED", nothing parsed meanwhile, and the markers are taken out after.  In JNext
  the whole candy.dat, 4,171,857 bytes, arrives byte-identical (`cmp`) in 4582 frames (~45KB/s).

* Download prototype on hardware, verified: the whole candy.dat (4,171,857 bytes) downloaded to the
  SD card with a matching `shasum`, at 115200 and at 1152000 (no retries on the second).  What it took:
  * `.HTTP` (the distribution's dot command) was tried and rejected: `-r` loses bytes (a 100,000-byte file
    came out 80,280, differing from byte 1962: the FIFO overflows while it writes to the card), and the
    4MB run hung the Next.  Writing only after the connection has closed (as net_test does) is what works.
  * The chunks past 884,736 overflowed the FIFO at 576000 and 1152000 but not at 115200: the request
    was exactly 96 bytes (4 pieces of 24, a number that depends on the offsets' digits) and `tx_paced`
    halted a frame after the last piece, when the module had already begun its answer (`first at 0`,
    `st 1d`, `frames 4`).  No halt after the last piece.
  * A failed chunk left the module's one connection open, so the retries all said "connect": `recover()`
    now waits out what is still coming, sends AT+CIPCLOSE and checks AT.  `short` now says raw/hdr/content.
  * The 'bytes a second' line is wrong on hardware (the frame counter stops with interrupts off); time
    it by hand.  Not tested: KS1/KS2, DNS (bitby.monster), a dropped connection mid-way.
* The downloader is now a library, `lib/zxnet/` (see notes/design.md), with `tools/net_test` as its client.
  The request's pacing is a ~1ms busy wait instead of a frame's `halt` and the replies are drained, not
  waited for, before each command: in JNext 300,000 bytes arrive byte-identical (`cmp`) in 195 frames,
  against 244.  On hardware the previous version (2:51 for 4.17MB at 1152000, no retries on that run):
  connecting 27s, requesting 26s, the card 64s (250ms per 16KB), receiving ~54s.  Not yet re-run on
  hardware with the shorter waits (the pacing is the risk: 2000000 baud once lost the request's bytes).
  (JNext: the build in `jnext/build` does not run .nex files here; the worktree one,
  `jnext-worktrees/mouse-click-capture-pref/build/jnext`, does; the ESP wants a LAN address, not 127.0.0.1.)

## 2026-11-23: the download in the game

* The demo's end offers the download (see notes/design.md "In the game"): `src/download.c`, the
  library in bank 3 (`lib/zxnet`, meson `next_zxnet`), `menu.c PortDemoEnd` and `PortDownloadText`.
  In JNext (`--esp --esp-allow IP`, `range_server.py` serving builddir's candy.dat on the LAN
  address, `-Ddownload_host=IP -Ddownload_port=8081`, an empty writable `--esxdos-stub-root`; a
  script sets `g_start_level` 254 for the demo's end and presses ENTER): the screen shows the offer,
  then the percent, then "DONE"; the `candy.dat` written is byte-identical (`cmp`) to the build's
  (4,171,857 bytes); and the same build started with that file in the folder plays the real ending
  (the pack checked complete).  Main memory: 803 bytes left for the stack (from 852), bank 3 has
  3.1K free.  Not run on hardware yet.  JNext: the build in `jnext/build` does not run .nex here,
  /Applications/jnext.app does.

## 2026-11-23: the download where the game needs it, and from the settings page

* On hardware the first version took 2:20 for the file, with one "retry 1 no header" message shown
  to the player.  Changed after that: the retries are silent; the offer is made where the next
  level is wanted, not at the game's end (see notes/design.md "In the game"); the settings page
  has a DOWNLOAD row (rows now at 13..27 by 2: the refresh and download rows take the gap the
  controls' group had, so no second page was needed).
* Checked in JNext (`--esp`, the test server on the LAN address, an empty writable stub root; a
  build of `builddir_dl`): (1) `g_start_level` 4 in the demo: the offer at once, ENTER: the
  download, "DONE", a key, and level 4 plays; the file `cmp`s equal to the build's.  (2) solitaire
  at level 3, `score` set to 15000 by the script (past levelClear[3]): declined with another key:
  the level 3 screen is back, then "END OF THE DEMO"; accepted: level 4 goes on with the same
  board and the score shown (15040).  (3) the settings page, DOWNLOAD row: the download on its own
  screen, then the menu again.  `tools/logic_check.sh`: all the same (the hooks are never reached
  with the full pack).  Not run on hardware yet; bank 18 has 40 bytes free.

## 2026-11-23: the offer's wording, the WiFi check, the data file row

* New wording (the author's), the offer page now in `download.c download_ask` (bank 3: bank 18
  was 269 bytes over; its text is read there, drawn through `PortDownloadText`, the key through
  `PortDemoKey`).  The WiFi is checked first (`download_wifi`: the module answers and has an
  address, at 115200, closed again); if not, "WIFI IS NOT AVAILABLE HERE / DOWNLOAD CANDY.DAT FROM
  BITBY.MONSTER" (the font has no '/' or ','), a key, back.  The settings row is "DATA FILE",
  cell DOWNLOAD or INSTALLED; installed, the cursor skips it.  JNext: without `--esp` the
  unavailable page; with it the offer; with candy.dat beside the .nex the row says INSTALLED and
  the cursor goes from REFRESH to DONE.  Main memory: 771 bytes left for the stack (768 is the
  build's floor).

* The font's missing characters: `art/font_extra.png` (committed; 8 x 16 cells for "/,:-", made by
  `tools/make_font_extra.py`, hand-editable: ink is any opaque pixel darker than mid grey).
  `build_assets.py extra_glyphs` colours them as the letter H (gradient, darker edge) and adds them
  to the tiles after the font's 41 (`EXTRA_CHARS` in assets.h; `menu.c s_text` finds them).  The
  unavailable page now reads "DOWNLOAD FROM / BITBY.MONSTER/CANDY".  `screen_check.py`: 0 differ.

## 2026-11-23: the site, and two library bugs it found

* The data file is published at http://bitby.monster/candy/1/candy.dat (a landing page at
  /candy/; the repository `bitbymonster/bitbymonster.github.io`, GitHub Pages).  The `1` is the
  data file's version: a build is meant to fetch the file that goes with it, so a change to the
  pack's format gets a `/candy/2/` (the old directory stays for the old builds); the meson option
  `download_path` defaults to `/candy/1/candy.dat`.  Plain http is answered (no redirect to https),
  Range with 206 and Content-Range.  `shasum` of the file as served matches the build's.
* Against it in JNext (`--esp --esp-allow bitby.monster`: the name, not the address): the first
  runs found (1) `hdr[400]` and the header search stopped at 400 bytes, GitHub's answer is ~550
  (now 800); (2) a failed first chunk was never retried: `continue` in the do-while tested
  `start < total` with the total still 0, so the download "succeeded" with nothing (a `for (;;)`
  now); and a 206 without a total is a failure.  Then the whole file, SHA-1 equal, "DONE".
  (The hardware's "retry 1: no header" may have been one of these.)  A meson build directory keeps
  its own `download_*` values: `meson configure BUILDDIR -Ddownload_host=bitby.monster
  -Ddownload_port=80 -Ddownload_path=/candy/1/candy.dat` to go back to the site.

## 2026-11-23: the QR code

* The WiFi-unavailable page offers "PRESS ENTER FOR A QR CODE": a screen (`SCREEN_QR`, in the
  .nex's base) with the code for https://bitby.monster/candy, 29 modules (version 3, error
  level M) at 6 pixels in a white square with its quiet zone, 222 pixels, on dark blue.  Any key
  leaves it.  The matrix is `art/qr_candy.txt` (made by `tools/make_qr.py`, which needs `pip
  install segno`; the build only reads the text, so it has no QR dependency); `build_assets.py
  qr_asset`.  Checked: JNext's screenshot decodes (OpenCV's QRCodeDetector) to the URL, also
  scaled to 320x256 and blurred.  Not tried with a phone on a television.


### Resuming a failed download

* A failed download left a short candy.dat that the next try truncated.  Now `candy.prt` (one byte)
  says P while a download is under way and D when it is whole; a try continues from candy.dat's size
  (F_FSTAT, F_SEEK, opened without truncating) only if the marker says P and the file is short.  Any
  other candy.dat (another version's, whole, no marker) is made new: a stale file cannot be spliced
  with the server's tail.  (Rename and unlink are not in JNext's esxDOS, so a temp file renamed at the end was not used.)
* The library rejects a chunk whose total differs from the first's (`job.total` is preset to the size
  the build expects).  The user's "THE SERVER HAS ANOTHER FILE" at 90% was true: the QR screen and the
  font's extra glyphs (both in the .nex's base) took the base 211 bytes over `demo_limit` with
  level 3, so level 3 (456,926 bytes) moved into candy.dat (4,628,783) and the site's file (4,171,857)
  was the old split.  `demo_limit` is now 1,405,000 (build_assets.py, meson_options.txt): DEMO_LEVELS
  3 again, candy.dat byte for byte the site's (SHA-1 9afdaf57...).  A change that grows the base
  must be checked for DEMO_LEVELS in assets.h and for candy.dat's SHA-1 against the site's.
* Checked in JNext against the LAN server: 1,000,000 bytes and P -> "CONTINUING", 33% a moment later,
  the whole file's SHA-1 equal to the original's, marker D.

## 2026-12-04: the loading screen is the .nex format's own

* The `.nex` carries the loading screen as a V1.2 Layer 2 one (header byte 10 = 1: the palette
  at 512, 256x192 pixels at 1024), so other programs can show it (Shelf reads 256x192, ULA or
  LoRes screens, not 320x256).  It is the centre of the title picture: 16 pixels of stray blobs
  are outside it.
* NextZXOS shows it (16K banks 9-11), then loads the stub, which copies it into the middle of
  the 320x256 screen at pages 214-223, switches there at line 224, and loads the game.  The
  fade-in has gone (the picture is already up).  The header's border is now black.
* Checked in JNext (`--load`): after 8 frames the screen equals the picture's centre in black,
  0 pixels different, and the game reaches its menu.  Not yet tried: NextZXOS's own loader on a
  real Next or a booted SD image, and Shelf reading it.
