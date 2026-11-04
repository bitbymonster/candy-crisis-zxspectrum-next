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
 *   pages 18-27    Layer 2 (16K banks 9-13)
 *   pages 28-29    the scratch pages: compressed data read from the pack
 *   pages 30-34    the level's opponent's faces, OPP_PIECE (3) to a page (video_opponent)
 *   page 174       tools/nex_stub.asm's first page: the .nex's handle, the pack's offset
 *   pages 214-223  the loading screen (nex_stub.asm), free once the game has started */
#ifndef NEXT_MEM_H
#define NEXT_MEM_H

#define TILEMAP_ADDR 0x4000
#define TILE_PATTERNS 0x4c00 /* (NR 0x6F: 0x0C) */
#define L2_BANK 9
#define L2_PAGE 18
#define SCRATCH_PAGE 28
#define SCRATCH_ADDR 0x4000
#define OPP_PAGE 30
#define STUB_PAGE 174
#define AI_PAGES 0x7d00  /* (in bank 5, past the tile patterns: control.c, the search's pages) */
#define IM2_TABLE ((uint16_t *)0xbfe0)
#define IM2_I 0xbf
#define CODE_LOW_PAGE 40  /* (bank 20, at 0x0000) */
#define CODE_MID_PAGE 42  /* (bank 21, at 0x4000) */
#define CODE_HIGH_PAGE 44 /* (bank 22, at 0xc000) */

#endif
