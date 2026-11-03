/* The Next's memory, so far (notes/design.md, "Memory"):
 *
 *   0x0000-0x3fff  the ROM (MMU0-1: 0xff); MMU1 borrowed briefly to unpack into Layer 2
 *   0x4000-0x7fff  bank 5 (pages 10-11): the tilemap at 0x4000 (40x32 x 2 bytes) and the tile
 *                  patterns from 0x4c00 (TILE_PATTERNS); the video reads them from bank 5
 *                  itself.  MMU2-3 borrowed to read the pack into SCRATCH_PAGE
 *   0x8000-0xffdf  the program (banks 2 and 0), the stack down from 0xffe0
 *   0xffe0-0xffff  the IM 2 vectors (video_next.c)
 *
 *   pages 18-27    Layer 2 (16K banks 9-13)
 *   pages 28-29    the scratch pages: compressed data read from the pack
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
#define STUB_PAGE 174
#define IM2_TABLE ((uint16_t *)0xffe0)

#endif
