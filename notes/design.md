# The plan

From a survey of the original (Iliyas Jorio's source port, at
`~/Developer/opensource/CandyCrisis`) and of what rainbowislands and s3mplay already do on the
Next.  Figures marked *to measure* are estimates until measured.

## What the original is

* About 11,000 lines of C, all one thread, SDL3 underneath.  `MTickCount()` counts 60ths of a
  second, which is the Next's frame at 60Hz.
* The game is two 6×13 grids (`grid`, `suction`, `charred`, `glow` per cell: `main.h`), the
  falling pair, the gray (garbage) blobs, bombs (`grenade`), chains and scores.  The computer
  player is `control.c` (629 lines); the rules and the per-player state machine are
  `players.c`, `level.c`, `zap.c`, `grays.c`, `score.c`, `random.c`.
* Floating point is only in cosmetics (fades, the pause screen's rainbow text, the opponent's
  glow table, `tweak.c`'s rotation offsets): all can be tables made at build time.
* The random numbers are an LCG (`internalRandom`), and `RandomRange` comes to
  `(r * n) >> 15` exactly, so the Next can reproduce the original's sequences bit for bit.
  Each player has their own seed, set from `SDL_GetTicks()` (to be fixed for tests).
* Graphics are drawn by `blitter.c` / `gworld.c` with alpha, masks and weighted blends at
  640×480.  None of that ports: the Next's version is new code.

### Resources (`CandyCrisisResources/`)

| Pictures | Size | What |
|---|---|---|
| `PICT_1x01` (13 levels) | 640×480 | backdrop |
| `PICT_1x00`, `1x04` (`1x05`) | 144×288 | a player's board (left, right) |
| `PICT_1x02` | 32×72 | the "next" window |
| `PICT_200`-`202` | 672×264 | blobs: 28 frames × 11 rows (7 colours, then bombs, grays, sun), mask, charring mask |
| `PICT_203`/`204` | 656×32 | score digits and mask |
| `PICT_205`/`206` | 72×1008 | the bomb's blast, 14 frames of 72×72 |
| `PICT_250`-`260` | | fonts (proportional strips) |
| `PICT_300`-`310` | 640×480/730 | title, game start / over, victory pictures |
| `PICT_500`-`502` | 246×111 | logo |
| `PICT_50xx`, `51xx` | 960×64, 960×192 | each opponent: 15 frames of 64×64, and masks |

Music: 15 songs, 10 S3M and 5 MOD (Protracker `M.K.`), 105K to 551K each, 4.4MB in all.
Channels: 6 to 16, and one (`mod_129`, *3rd Impulse*) with 32 enabled.  Effects: 17 short
WAVs, about 230K.

## The screen

320×256, the 640×480 layout at about half size and moved about to suit the layers.

### Decided (2026-11-03)

* **16×16 blobs on the tilemap** (below), not 12×12 sprites.
* **The backdrops letterboxed**: 640×480 to 320×240, with black bands of 8 lines at the top
  and bottom (lines a television may not show anyway).
* **The gray monitors line up with the boards**, above them; the scores go in the middle
  column.
* **One blob shape for every colour, recoloured by palette.**  In the original each colour has
  shapes of its own (blue a speech bubble, green a teardrop, purple leaning, red round...),
  perhaps so that the colours can be told apart without colour.  Keeping them would take about
  26 frames shown in place × 4 tiles × 7 colours, over the tilemap's 512 tiles, so every colour
  uses the red blob's shapes (`build_assets.py MASTER_ROW`), each with a 16-colour palette whose
  shades are matched by brightness to that colour's own art.  (Checked: sharing quarters of a
  blob between frames doesn't save the per-colour shapes, as the eyes move with the suction
  and cross the quarters.)

### The layout (as built: `tools/build_assets.py`, its numbers in `assets.h`)

The tilemap is scrolled (NR 0x31) so that tile row r is at line 8r + 4; everything below is on
those rows.  At least 20 lines from the top and bottom, 8 pixels from the sides.

```
 x:  8      104 112     208 216      312
 y:  +------+   +-------+   +------+
 20  | gray |   |score 1|   | gray |    gray monitors 96x16, above their boards
 36  +------+   +-------+   +------+    scores 96x16, in the middle: the left's at the top
 44  +------+   Next  Next  +------+    next windows 24x48, y 44-91, x 128 and 168 (level
     |      |               |      |      with the boards' tops: the sprites' clip window)
     |board |               |board |
     | 6x12 |   opponent    |      |    opponent 48x48, y 132-179 (Layer 2)
     |cells |   STAGE n     |      |    stage 48x16, y 196 (not yet)
     |96x192|   +-------+   |      |
 220 |      |   |score 2|   |      |    the right's score at the bottom, level with the boards'
 236 +------+   +-------+   +------+
```

* The boards at x 8-103 and 216-311 (tile columns 1-12 and 27-38), y 44-235 (tile rows 5-28).
* The next windows' bottom edge is not clipped: the sprites' one clip window is the boards'
  (y 44-235), so a pair sliding in from below shows under its window (by up to a blob and a
  half, for the few frames of the slide: `next.c ShowPull`'s slide).  Left as it is for now
  (2026-11-09).  If it is ever to be pixel perfect: cover sprites beneath each window, the
  picture's own pixels there (24 wide, as deep as the slide reaches below: ~32 lines, so 2 x 2
  16x16 sprites a window; 8-bit patterns, or 4-bit if 16 colours do for that patch of the
  backdrop), shown after the next windows' blob sprites (a later sprite is in front), so that the
  blobs pass behind what looks like the background.  Not the copper (its program is the
  music's DAC writes, 8 bytes a sample, filled by the mixer), nor a mid-frame line interrupt.
* Vertically 20 + 16 (gray monitor) + 8 + 192 (board) + 20 = 256.
* The panels' backgrounds are from the original's own pictures: the board (`PICT_1x00`, the
  right one `1x05` where there is one), the gray monitor's and the scores' a strip of the
  board's top (as the original draws them), the next window (`1x02`).
* The one-player layout (the original's `level.c InitGame` 734-740: the board in the middle,
  the next window, the opponent and the stage to its left), when there is nobody on the right
  (solitaire, the best combo's replay): the board at x 112-207 (tile columns 14-25), its gray
  monitor above it (112, 20), the next window at (44, 44), the opponent at (32, 132), the stage's
  panel at (8, 196), the score at (8, 220), level with the board's foot.  `src/layout.h` holds
  each layout's places (written by `build_assets.py`, `LAYOUTS`), chosen by `SetLayout`.

### A level's screen, from its parts

A level's screen is stored as its parts, as the original draws it: the backdrop (Layer 2's 10
pages), each board's picture, each board's strip (the gray monitor's and the score's panel), the
next window, and the opponent's faces over the backdrop where each layout has them (two sets).
`video_load_screen` draws the backdrop, then each part where the layout puts it.  The palette is
chosen from both layouts' screens as shown (with the faces and the select board), and each part
cut from them: the dither is a 4×4 pattern by position, and every part is at a multiple of 4 in
both layouts, so a part's pixels are the same wherever it is (`screen_asset` checks it).  So the
two-player screen looks as it did when it was stored whole (its mean error the same), and the
backdrop, dithered with that palette, serves the high scores' page too (its palette halved:
`VIDEO_DIM`).

### The pictures' colours

The Next has 8 levels a component, so the sandy and marbled backdrops' colours are near few of
its 512 (17 for level 2's sand), and showing each pixel as its nearest posterises them into flat
bands.  So the picture is ordered-dithered (rainbowislands' `next_image.py`, 4×4 Bayer) against
its true colours, from a palette of the colours it is near plus their neighbours a level away in
each component, which lets the dither mix within a hue.  The mean colour difference falls from
6.9 to 2.9 (CIELAB), at the price of a fine speckle.  A stronger penalty on mixing distant
colours (`next_image.dither`'s 0.25) turns the dither off altogether.

### Why 16×16 on the tilemap

The 24-pixel blobs at 2/3 size are 16×16: 2×2 tiles of 8×8, and exactly one sprite.

* A board is 6×12 visible cells: 96×192.  Two boards are 192 wide, leaving 128 for the
  middle (the scores, the next pieces, the opponent, the stage).
* **Settled blobs are tiles.**  The 40×32 tilemap (4-bit tiles, 512 of them, each entry with a
  4-bit palette offset) holds every blob that is still: the shape (its suction to its
  neighbours, its animation frame) is the tile pattern, drawn once in shades, and **the colour is
  the palette offset**.  A blob costs four tilemap writes when it changes, nothing while it
  doesn't.  28 blob frames × 4 tiles = 112 tiles, plus the grays, bombs, charring, the digits
  and the text: well inside 512 (with one shape for every colour, above).
* **Moving things are sprites**: the falling pair, blobs falling after a pop, the chunks of a
  popped blob, the bomb's blast, the floating chain score ("160x4").  Also 4-bit 16×16 with a
  palette offset, the same patterns as the tiles' blobs.
* Sprite count: only things in flight.  The worst ordinary case is a big pop, each blob
  breaking into 4 chunks for 20 frames (`zap.c`, `kBlobClusterSize`): 20 blobs popped on one
  board is 80.  If both boards pop big at once, or a whole board falls, the chunks can be thinned
  (2 per blob), and no multiplexing is needed.
* The status (scores, the gray monitor, "Next", the stage) is tilemap too.
* The tilemap's 40×32 at 8×8 covers the whole 320×256, the same as Layer 2.

### The alternative not taken: 12×12 blobs on sprites

Half size, as the 640→320 scale suggests.  But 12 is not a multiple of 8, so the tilemap can't
show them: every blob would be a 16×16 sprite (a quarter of each pattern unused), two full
boards are 144 blobs plus everything in flight, over the 128 sprites, so the sprites must be
multiplexed by line interrupts every frame.  The board's 12-pixel rows make that possible
(a board row's sprites are free once its 12 lines are drawn), but it costs CPU time every
frame, which the music needs (below), and the chunks flying across rows complicate it.  The
blobs would also be harder to read, at 12 pixels on a television.

### The rest

* **Layer 2, 320×256 at 256 colours**: the backdrop (640×480 down to 320×240, black bands of
  8 lines above and below), with the panels drawn into it.  One picture per level, in the data
  pack as ten LZSA2 pieces (one per 8K page of Layer 2, 16-39K in all), read from the open
  `.nex` and unpacked at the level's start.  Behind everything.
* **The opponent**: 64×64 frames down to 48×48 (3×3 sprites, 8-bit, 2.3K a frame), uploaded to
  their patterns by DMA when the frame changes (every few frames).  Or drawn into Layer 2 by
  DMA, since it's a rectangle: whichever leaves the palettes easier.
* **Palettes**: Layer 2's from the backdrop (above); the tilemap's and the sprites' share the
  blobs' ramps (7 colours, 16 entries each), with the opponent's colours in the sprites' upper
  half.
* The title and victory pictures: full-screen Layer 2, compressed, as the backdrops.
* Layer order S-U-L: the sprites over the tiles, Layer 2 at the back.

## Music and sound

* **The player is s3mplay's** (the st3play replayer and the copper DAC mixer), which already
  plays all ten S3Ms bit-exactly at 50Hz and 60Hz in JNext.  The game becomes the program
  around it.
* **The MODs are converted to S3M at build time** (`tools/mod2s3m.py`), so there is one
  replayer.  The reference is how the original plays them: with ibxm (its `src/support/ibxm.c`,
  for MODs and S3Ms alike), which is not quite Protracker: PAL pitch (8287Hz, not ST3's 8363Hz),
  exact eighth-semitone finetunes, FastTracker 2-like effect memories for some effects and
  Protracker's rule (a zero parameter does nothing) for others, volume slides of up less down.
  `tools/ibxm_compare.c` plays a MOD and its conversion side by side in ibxm and compares every
  channel at every tick: for 100,000 ticks of each of the five, the instruments and volumes all
  the same, and the pitch too but during some portamentos (within 0.6%: they slide in periods,
  whose scale differs a little).  Their master volume (0xB8) puts them as loud, against ibxm, as
  the game's own S3Ms.
* **CPU, measured** (`tools/music_load.py`: s3mplay's own `.nex` in JNext, each song played
  to its end at 50Hz and at 60Hz, the cycles of every half frame's mixing, the replayer's
  ticks included), as % of a frame.  "4 halves" is the worst two frames running, what the ring
  of mixed-ahead halves has to absorb; over 100% means the ring is being drawn down.  No half
  was ever late.

  | Song | Where (`level.c` `characterList` `.music`) | Mean 50/60Hz | Worst 4 halves 50/60 |
  |---|---|---|---|
  | 128 (MOD) | level 1 | 36 / 39 | 46 / 53 |
  | 129 | level 2 | 62 / 63 | 112 / 120 |
  | 130 | level 3 | 80 / 81 | 116 / 123 |
  | 131 (MOD) | level 4 | 41 / 42 | 53 / 54 |
  | 132 | level 5 | 66 / 67 | 114 / 116 |
  | 133 | level 6 | 56 / 57 | 113 / 121 |
  | 134 | level 7 | 61 / 62 | 97 / 106 |
  | 135 | level 8 | 45 / 46 | 59 / 64 |
  | 136 | level 9 | 55 / 56 | 79 / 85 |
  | 137 | level 10 | 64 / 65 | 106 / 117 |
  | 138 | level 11 | 61 / 62 | 96 / 102 |
  | 139 (MOD) | level 12 | 38 / 42 | 48 / 54 |
  | 140 (MOD) | `ChooseMusic(12)` | 38 / 41 | 47 / 53 |
  | 141 (MOD) | the title (`ChooseMusic(13)`) | 40 / 41 | 52 / 57 |
  | 142 | `ChooseMusic(14)` | 64 / 65 | 100 / 100 |

  So the music is most of the machine: on average 36-81% of every frame, and for a couple of
  frames at a time all of it and more.  Even a 4-channel MOD costs 36-42%: about 20% of a
  frame is fixed cost (three outputs, the post table, the copper's halves), then about 4% a
  channel playing.  The game gets what is left, which in level 3 is a fifth of the machine.
  What follows (not yet decided):
  * the mixing must come first, the game taking the time left (its logic at 60 steps a second,
    shown at whatever rate the time allows), and the bursts over 100% stall the game for a frame
    or two unless the ring is made longer;
  * the computer opponent's thinking (`control.c`) is spread over frames;
  * s3mplay's fixed cost is the first place to look for time: it is paid by every song.
* **Speeding up** (`FastMusic`, ×1.3 when a board is nearly full) is a tempo factor in the
  replayer.
* **Sound effects** (decided 2026-11-08, with the user): not in the mixer, which is the
  game's largest cost already.
  * The two the original plays with the music stopped (kLoss, kVictory, after
    `ChooseMusic(-1)`) are its samples, at the music's 8kHz, through the DACs in the song's
    place.
  * The other 15 are AY effects, made automatically from the WAVs (`tools/sfx_ay.py`: each
    frame's loudness, pitch and noisiness, one channel each).  Each player's go on a chip of
    its own, heard on its side only (AY 0 left, AY 1 right); `PlayMono`'s on AY 2, both sides.
    A chip's three channels play three at once, and its one noise generator isn't shared
    between the players.
  * Up to three parts an effect (the user's idea, 2026-11-09), a channel each: a frame that is
    mostly a few spectral peaks is played as those peaks; any other keeps the one-channel
    analysis, plus the strongest peaks that aren't its harmonics.  The tool keeps a part only
    if it brings the spectrogram 8% nearer the original's.  The extra parts take only free
    channels, so they never cut a player's other effects short.
* **Memory**: s3mplay maps its volume tables at 0x0000-0x3fff while mixing, and has its own
  memory map (`src/next_mem.h` there).  The game's code must live around that: in
  0x4000-0xbfff and banks.  The biggest part of the integration.
* **Where the songs live**: in the one `.nex`, after the banks NextZXOS loads.  As in
  rainbowislands, the `.nex` loads itself with a small stub (`nex_link.py`, `nex_stub.asm`,
  V1.2 header byte 140: the file left open, its handle in C; the loading screen is the format's
  own 256x192 Layer 2 one, which Shelf reads, copied by the stub into the 320x256 screen); here the stub keeps the file open
  instead of closing it, and the game reads a song with esxDOS `F_SEEK`/`F_READ` into its pages
  when a level starts (the same `RST 8` calls rainbowislands' `config.c` makes).  The original
  plays one song per level, so a load between levels is natural.  *To measure*: load time on a
  real Next (half a megabyte).
* **A 2MB Next**: the largest song is 551K, which s3mplay says is past what a 1MB Next can hold
  beside the game.

## What ports, and what is new

* **Ported closely**: the rules and state machines (`players.c`, `level.c` minus drawing,
  `zap.c` and `grays.c` logic, `score.c` values, `random.c`), the computer player
  (`control.c`), the level and difficulty tables, the tutorial's script (`tutorial.c`).
* **New**: everything that draws (the tilemap and sprite layer replacing `blitter.c`,
  `gworld.c`, `graphics.c`, `SDLU.c`, the fonts), input (keys, joysticks: rainbowislands'
  `keys.c` and its controls menu), the menus and dialogs (`pause.c`), the high-score entry, the
  settings file, and the sound glue.
* Drawing calls in the logic (`SurfaceDrawBlob`, `CleanSpriteArea`...) become calls into the
  new layer, keeping the logic files' shape so they can be compared with the original.
* **As done** (`src/game/`): the original's files copied and changed only where they must be,
  each change marked "(port: ...)".  `port.h` stands in for SDL (the surfaces are names only;
  acquiring one makes it the one drawn into); `draw.h` is the display: the original's own
  drawing functions by name, and a call for each window (`DrawScore`, `DrawNext`...).  The flow
  outside play (menus, dialogs, high-score entry, the tutorial's balloon, the endings) is
  stubbed, to be the port's own.
* **The logic on the Z80 is big: about 53K of code** (sdcc, size-optimised), more than main
  memory, so it will be banked as rainbowislands' code is.

## Memory (as built: `src/next_mem.h` has the detail)

| Where | The game | The music, in its line interrupt |
|---|---|---|
| 0x0000-0x3fff | game code, bank 20 (`players.c`, ...); the ROM there for each file read | the volume tables (pages 52-53); the ring's page (54) in their second half to write or send a half, or for the AY effects' tables (after the ring); the replayer's code (bank 25) for its ticks |
| 0x4000-0x7fff | game code, bank 21 (`zap.c`, ...); bank 5 there while the video writes the tilemap, and for the computer player's search | at 0x4000 its data (page 55: the post table, the accumulators, the song, its stack); at 0x6000 the mixer and engine (page 48), or the loader (page 49) |
| 0x8000-0xbfff | main memory: the platform's code, the game's data, the stack, the IM 2 vectors, the music's interrupt | (as the game) |
| 0xc000-0xffff | game code, switched: bank 22 (`control.c`, ...) or bank 23 (`level.c`, `music_far.c`, ...), each while its code runs (`src/far_call.asm`) | the samples and patterns (`far_map`) |
| pages 56-206 | | the song (up to ~70 pages), over the loader's page once the game has started |
| pages 207-213 | | the two sampled sound effects (kLoss, kVictory), loaded at the start |
| pages 214-223 | Layer 2's second screen (over the loading screen): a level's screen is unpacked into the one not shown, then both it and its palette shown at once | |

The interrupt saves the game's MMU0-3 and MMU6-7, maps its own, mixes, and maps the game's back,
so the game's code can be anywhere.  Main memory has about 1220 bytes for the stack (since a
palette buffer moved to the scratch pages); the game reaches 590 bytes deep, the interrupt adds
~30 (it mixes on its own stack, in its data page).

Pictures and fonts compressed: 13 backdrops at 75K each raw.  Only the current level's
backdrop and opponent need to be unpacked.

## How it is checked (from rainbowislands)

* **A host build** (SDL3) of the same C, with a software model of the Next's layers (as
  rainbowislands' `video_sdl.c`), for debugging and for replays.
* **The reference is the original game itself**, which builds from its checkout (CMake +
  SDL3).  A small patch there (kept here, in `tools/`) fixes the seeds, plays a recorded input
  script, and writes the game's state (both grids, the pieces, scores, the computer player's
  choice) every tick.  The host build replays the same input and compares tick by tick: the
  equivalent of rainbowislands' MAME capture and replay.  The computer player against itself
  makes long tests with no input at all.
* **Determinism**: no input while replaying or taking screenshots; the seeds fixed; the
  logic stepped at a fixed 60 a second at both refresh rates (rainbowislands' CTC timing at
  50Hz).
* **On the Next, JNext headless**: scripts, screenshots at given frames compared with
  reference pictures, `--esxdos-stub-root` to serve the settings file.  An autoplay build (the
  computer on both sides) for a regression picture, as rainbowislands' `tools/regress.sh`.
* **The sound**: `tools/music_check.py`, the game's DAC writes against s3mplay's host mixer, byte
  for byte.  `tools/sfx_check.py`: the AY effects as JNext plays them (recorded) against a model
  of the player, and the two samples' bytes in the DAC writes.

## Milestones

1. **Build skeleton**: meson, z88dk, the host build, the asset converter (reading
   `CandyCrisisResources/`), `nex_link.py` with a loading screen; a `.nex` that shows one level's
   screen (Layer 2 backdrop, tilemap blobs, palettes).  Checked by JNext screenshot.  *Done.*
2. **Measure the music** in s3mplay: each song's peak Mix, at 50Hz and 60Hz; and MOD→S3M.  This
   decides whether the game logic needs care for time.  *Done* (above): it does.
3. **The logic, on the host**: one player against the computer, checked tick by tick against
   the original's traces.  *Done*, and on the Z80 too (`notes/progress.md`).
4. **The Next build plays**: sprites for what moves, the chunks, input; the opponent's face.
5. **Music in the game**: s3mplay integrated, songs read from the open `.nex` per level.
6. **The rest**: the effects (the hint glow, shadows, the bomb's blast, the floating chain
   scores, the texts of a round won), the one-player layout, sound effects, title, menus,
   tutorial, high scores, victory pictures, settings file, two players.

## Demo, and the download of candy.dat

GetIt, the usual way to install on the Next, takes about 1.7MB at most (a guess at the cause: it
holds the file in RAM, and a 2MB Next has about that free), the whole game is 5.8MB (4.4MB of it
music).  So one `.nex` is both: the title, the tutorial and levels 1-3 in the file (1.66MB: the
pack's base, `build_assets.py --demo-limit`), the rest in `candy.dat` beside it (`src/pack.h`).  Its
header (last in the file) names its contents, so one candy.dat serves every `.nex` built for it.
Without it the game is the demo, and its end says how to get the rest.

The plan for the rest: the demo fetches candy.dat itself over the ESP-01 WiFi module.

* **Plain HTTP.**  The Next's module runs old AT firmware, with TLS that a current server will not
  accept, and JNext's emulation has none; so the file must be served over http://.  GitHub
  releases are https-only (and redirect to another host).  GitHub Pages on a custom domain
  (bitby.monster) answers http:// without a redirect, as 206 Partial Content to a Range request
  (checked with curl, 2026-11-22), unless "Enforce HTTPS" is turned on there - leave it off.  (The
  github.io name redirects to the custom domain over http.)  A file up to 100MB, 1GB a site.
* **Chunks.**  The UART has a 512-byte FIFO and no flow control, so nothing may be written to the
  SD card while the module is sending: one ranged GET a chunk, the chunk in RAM until the module
  says CLOSED, then written.  The same requests resume.  The server must answer 206.
* **Speed**: at NextZXOS's 115200 baud the wire gives ~11.5KB/s (4.2MB in ~7 minutes).  The
  prototype switches the module with `AT+UART_CUR=<baud>,8,1,0,0` (2000000, else 1152000, else
  576000) and sets the Next's prescaler to Fsys / baud (Fsys from NR 0x11; 17 bits, ports 0x153b
  and 0x143b; not readable), then checks `AT`; it puts both back to 115200 when it ends, as
  NextZXOS expects.  At these rates a byte comes every 140-280 cycles at 28MHz, so the receive is
  asm (`rx_copy`, ~113 cycles a byte) into RAM, and **nothing slower than that may run while an
  answer is coming**: the answer's header is parsed only after the connection closes (a first
  version that parsed it between the packets overflowed the FIFO, which the status port's bit 2
  reports).  Each chunk's overhead (connect, request) now dominates: keep-alive requests on one
  connection, or bigger chunks, would cut it.
* **The library**: `lib/zxnet/` (`zxnet.h`, `zxnet.c`), the downloader on its own with no game code in it,
  so another project can copy the folder: `zxnet_open`, `zxnet_fetch` (one ranged GET into the caller's
  buffer), `zxnet_download` (a whole file to an open esxDOS file, with retry, resume at `start`, a
  progress callback), `zxnet_close`.  The caller supplies the host, path, buffer and the file; no user
  settings (a download that happens once picks its speed itself: 1152000, else 576000, else 115200).
* **In the game**: where the next level is not in the pack (`level.c BeginRound`, `players.c
  RetrieveBlobs` - the two places the original's `InitCharacter` says "no more levels", each with
  a `(port: ...)` call of `PortOfferDownload`), `menu.c` offers the download on its own screen:
  ENTER or SPACE downloads, any other key goes on without.  Done, the game carries on with the
  level (the stage graphics are drawn again as for any level change: a solitaire game keeps its
  board); declined or failed, the game's screen is drawn again (`PrepareStageGraphics(backgroundID
  / 100)`) and the game ends as before: `TotalVictory`'s high score entry, then `PortDemoEnd`
  (now a note, "END OF THE DEMO ... THE SETTINGS PAGE CAN DOWNLOAD IT").  The settings page has a
  DOWNLOAD row (cell "NOT HERE" / "ALL HERE") that does the same on a screen of its own and then
  begins the menu again (`MENU_AGAIN`).  `src/download.c` (bank 3, with the library) does it:
  the song stopped (the receive and each card write hold the interrupts off), candy.dat closed and
  made new, the chunks (15K) received into the scratch pages at MMU2-3 (the video code puts MMU2
  back to the game's code after each tile, so every callback maps them again), each written
  through `pack_call`, the percent shown as text; then `pack_init` opens it again and checks its
  header, so the game is whole at once.  The retries are silent (the library's `note` is not
  given: they are not something the player can act on); only the last failure's reason shows.  The
  server is `-Ddownload_host/_port/_path` (meson; default bitby.monster:80/candy/1/candy.dat;
  `download_cfg.h`).  Not done: resuming across runs (a cut-short download is replaced, as a "not
  this version" file is), a progress bar, a check that the WiFi is there before offering it.  A
  bank's strings are not readable from another bank's code (menu.c's text drawing is bank 18):
  download.c copies each text to the stack first.
* **Prototype**: `tools/net_test/` (a client of the library) (`net_test.c`, `build.sh`, `range_server.py`): a small .nex that
  fetches a file this way and writes it.  In JNext (`--esp --esp-allow IP`, the server on the
  machine's LAN address, since loopback is refused): see notes/progress.md.

## Ideas for later

* **The grays tinted by each level's background** (the user's): the grays are drawn see-through in
  the original (a colour and an alpha a pixel).  Quantise their pixels by colour and alpha
  together, keeping each shade's (colour, alpha); then for each level, from the average colour of
  its boards' background, a gray palette of colour x alpha + average x (1 - alpha), 32 bytes with
  the level's screen.  The bombs share the palette and are opaque (alpha 1), so unchanged.
* **The computer player thinking ahead** (the user's): while its piece moves to the destination
  it has chosen, work out the board it will leave (the pair placed, the chains) and score every
  placement of the next pair (already known: the Next window) in spare time.  When the piece
  comes, if the real board is the predicted one, only the shuffle and the pick are left (exact);
  if not (grays came, or the piece landed elsewhere), search then.

## Open questions

* The scores' look in the middle column: 16 lines tall, a label and up to 6 digits.
* The artwork and music are the copyright of their owners (the GPL covers the code): fine to
  build from a checkout for personal use, but worth checking before distributing a `.nex`.
