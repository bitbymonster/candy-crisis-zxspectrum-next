/* The data pack: tools/build_assets.py's pack.bin, its assets' offsets in assets.h.
 *
 * On the Next it is the end of the .nex itself, which stays open after loading
 * (tools/nex_stub.asm leaves the handle and the pack's offset in the file at the start of page
 * 174); it is read with NextZXOS's esxDOS calls (pack_next.c).  The host build reads pack.bin
 * from the current directory, or from $CC_PACK (pack_host.c).
 *
 * The pack is in two parts (tools/build_assets.py): the base, ASSET offsets below PACK_BASE_SIZE,
 * in the .nex (GetIt downloads about 1.7MB at most), and the rest in candy.dat beside it - the
 * later levels' screens and songs, and the end of the game.  Without candy.dat (pack_full 0) the
 * game is the demo: title, tutorial and levels 1 to DEMO_LEVELS. */
#ifndef PACK_H
#define PACK_H

#include <stdint.h>

/* Find the pack: 0 if it is there */
int pack_init(void);

/* The levels in the pack: 12 with candy.dat, else assets.h DEMO_LEVELS (game/port.h) */
extern uint8_t g_pack_levels;

/* 1 if candy.dat is there, and of this build (its header, last in it: version, size and checksum),
 * so that the whole pack can be read; 0 for the demo, where the pack is the base alone */
extern uint8_t g_pack_full;
/* 1 if candy.dat is there but not the one this build wants (the demo's end says so) */
extern uint8_t g_pack_stale;

/* The next pack_read from offset (in the pack) */
void pack_seek(uint32_t offset);

/* n bytes from the current position into dst.  On the Next, dst must be in 0x4000-0xffff
 * (the ROM and DivMMC are in the bottom 16K meanwhile), and MMU2-7 are left as they are. */
void pack_read(void *dst, uint16_t n);

#ifdef __Z88DK_ZXNEXT__
/* (pack_next.c) fn, which makes esxDOS calls (RST 8), called with the ROM in the bottom 16K and
 * DivMMC's automapping on; MMU0-1 and NR 0x0A put back after, the interrupts left off.  The music
 * is stopped first (video_frame starts it again).  fn, and the memory its calls use, must be in
 * 0x4000-0xffff (config.c) */
void pack_call(void (*fn)(void));
#endif

#endif
