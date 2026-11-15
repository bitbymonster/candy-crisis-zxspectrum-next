/* The Next's memory, so far (notes/design.md, "Memory"):
 *
 *   0x0000-0x3fff  game code: bank 20 (pages 40-41, linked at 0x0000: players.c and others,
 *                  meson.build); the ROM there (0xff) for each esxDOS call (pack_next.c), and
 *                  MMU1 borrowed briefly to unpack into Layer 2
 *   0x4000-0x7fff  game code: bank 21 (pages 42-43, linked at 0x4000: zap.c and others); bank 5
 *                  (pages 10-11) there while the video writes it (video_next.c s_bank5): the
 *                  tilemap at 0x4000 (40x32 x 2 bytes) and the tile patterns from 0x4c00
 *                  (TILE_PATTERNS) - the video reads them from bank 5 whatever is mapped.  MMU2-3
 *                  borrowed to read the pack into SCRATCH_PAGE
 *   0x8000-0xbfdf  the program's main memory (bank 2): the platform's code, the game's data,
 *                  the stack down from 0xbfe0
 *   0xbfe0-0xbfff  the IM 2 vectors (video_next.c)
 *   0xc000-0xffff  game code, switchable: bank 22 (pages 44-45, linked at 0xc000: control.c and
 *                  others), mapped at first, or bank 23 (pages 46-47: level.c and others), each
 *                  while its code runs (src/far_call.asm)
 *
 *   pages 18-27    Layer 2 (16K banks 9-13), and its second screen at pages 214-223 (banks
 *                  107-111): a level's screen is unpacked into the one not shown
 *                  (video_load_next.c)
 *   pages 28-29    the scratch pages: compressed data read from the pack
 *   pages 30-34    the level's opponent's faces, OPP_PIECE (3) to a page (video_opponent)
 *   pages 6-7      the end of the game's code and data (bank 3: ending.c), switchable at 0xc000
 *                  as the others.  (Banks 0, 1, 4 and 6 - pages 0-3, 8-9, 12-13 - are free too;
 *                  7 and 8 left alone, NextZXOS's)
 *   page 35        the bomb's blast's frames (glow.c)
 *   page 12         the opponent's glows' tables and indices, 6K made at run time (glow.c; bank 6's
 *                  first half)
 *   pages 136-     the end of the game's pictures, compressed, then the one shown unpacked
 *                  (ending.c: above the largest song; only during the ending)
 *   pages 36-37    the front end's code and data (bank 18: keys.c, config.c), switchable at
 *                  0xc000 as banks 22 and 23
 *   pages 38-39    the tutorial's code and data (bank 19: game/tutorial.c, balloon.c: its
 *                  pattern, its balloon's font), switchable at 0xc000 the same way
 *   page 174       tools/nex_stub.asm's first page: the .nex's handle, the pack's offset
 *   pages 214-223  the loading screen (nex_stub.asm), then Layer 2's second screen
 *
 * The music (s3mplay's replayer and mixer: src/s3m/, src/music_*.c, music_isr.asm) is played by
 * the line interrupt, whatever the game has mapped: it saves MMU0-3 and MMU6-7, maps its own,
 * mixes, and puts the game's back.  While it mixes:
 *
 *   0x0000-0x3fff  the volume tables (VOL_PAGE, VOL_PAGE + 1); the second page swapped for the
 *                  ring's (SLOT_PAGE, at SLOT_ADDR) to write a half, or to send one to the
 *                  copper; and for the replayer's ticks, its code (REPLAY_PAGE: bank 25)
 *   0x4000-0x5fff  MUS_DATA_PAGE (not in the .nex: made at run time): the post table (POST_ADDR,
 *                  2K-aligned), the accumulators (ACC_ADDR), the song (SONG_ADDR: s3m.h), and
 *                  the interrupt's stack while it mixes (from SONG_END up: music_isr.asm
 *                  MUS_STACK); while a song loads, the post table's 2K is the loader's scratch
 *   0x6000-0x7fff  MUS_CODE_PAGE (page 48): the mixer and the music's engine, their data too;
 *                  or, while a song loads, MUS_LOAD_PAGE (page 49): the loader
 *   0xc000-0xffff  far memory (far_map): the samples, the patterns; the loader's by MMU7
 *
 *   pages 56-206   the song (far.h FAR_FIRST_PAGE; a 2MB Next: on a 1MB one, to page 95),
 *                  over the stub's page, which is free by then
 *   pages 207-213  the sound effects played as samples (SFX_PAGE: kLoss then kVictory, the
 *                  pack's SFX_PCM, loaded once by music_init), played by the music's engine in
 *                  place of a song (music_engine.c mus_fill); the AY's effects' tables are
 *                  in SLOT_PAGE after the ring (SFX_AY_ADDR, at MMU1: their player,
 *                  sfx_engine.c, maps it) */
#ifndef NEXT_MEM_H
#define NEXT_MEM_H

#define TILEMAP_ADDR 0x4000
#define TILE_PATTERNS 0x4c00 /* (NR 0x6F: 0x0C) */
#define L2_BANK 9
#define L2_PAGE 18
#define L2_BANK2 107
#define L2_PAGE2 214
#define SCRATCH_PAGE 28
#define SCRATCH_ADDR 0x4000
#define OPP_PAGE 30
#define BLAST_PAGE 35 /* (the bomb's blast's frames, 7K: src/glow.c) */
#define GLOW_TAB_PAGE 12 /* (the opponent's glows' colour tables, made as they are needed: src/glow.c; bank 6's) */
#define ENDING_PAGE 136 /* (the end of the game's pictures, above the largest song's: src/ending.c) */
#define STUB_PAGE 174
#define AI_PAGES 0x7d00  /* (in bank 5, past the tile patterns: control.c, the search's pages) */
#define IM2_TABLE ((uint16_t *)0xbfe0)
#define IM2_I 0xbf
#define CODE_LOW_PAGE 40  /* (bank 20, at 0x0000) */
#define CODE_MID_PAGE 42  /* (bank 21, at 0x4000) */
#define CODE_HIGH_PAGE 44 /* (bank 22, at 0xc000) */

/* The music (above) */
#define MUS_CODE_PAGE 48 /* (meson.build PAGE_48, at 0x6000) */
#define MUS_LOAD_PAGE 49 /* (PAGE_49, at 0x6000) */
#define REPLAY_PAGE 50   /* (BANK_25, at 0x0000) */
#define VOL_PAGE 52
#define SLOT_PAGE 54
#define MUS_DATA_PAGE 55
#define POST_ADDR 0x4000
#define ACC_ADDR 0x4800
#define SONG_ADDR 0x4b00
#define SONG_END 0x5c00 /* (then the interrupt's stack, to 0x6000) */
#define SLOT_ADDR 0x2000
#define SLOT_SIZE 0x400
#define RING 4
/* (s3m_load.c's scratch: SCRATCH_ADDR, as above, but in MUS_DATA_PAGE's post table) */
#define SCRATCH_SIZE 0x0800
#define SFX_PAGE 207
#define SFX_AY_ADDR 0x3000 /* (the AY's effects' tables: in SLOT_PAGE after the ring, at MMU1) */

#endif
