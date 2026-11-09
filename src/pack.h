/* The data pack: tools/build_assets.py's pack.bin, its assets' offsets in assets.h.
 *
 * On the Next it is the end of the .nex itself, which stays open after loading
 * (tools/nex_stub.asm leaves the handle and the pack's offset in the file at the start of page
 * 174); it is read with NextZXOS's esxDOS calls (pack_next.c).  The host build reads pack.bin
 * from the current directory, or from $CC_PACK (pack_host.c). */
#ifndef PACK_H
#define PACK_H

#include <stdint.h>

/* Find the pack: 0 if it is there */
int pack_init(void);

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
