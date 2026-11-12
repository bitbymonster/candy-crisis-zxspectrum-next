/* The data pack, read from the open .nex (pack.h) with NextZXOS's esxDOS API: RST 8 and a
 * call number, the ROM in the bottom 16K (DivMMC maps itself over it for each call) and its
 * automapping on.  As rainbowislands' config.c makes its calls, except that every IM 2
 * vector already points at a do-nothing handler (video_init), so an interrupt NextZXOS lets
 * in does nothing. */
#include "pack.h"

#include <arch/zxn.h>
#include <intrinsic.h>

#include "music_play.h"
#include "next_mem.h"

#define F_READ 0x9d
#define F_SEEK 0x9f

static uint8_t s_handle;
static uint32_t s_base; /* the pack's offset in the file */
static uint32_t s_offset;
static void *s_buf;
static uint16_t s_len;

/* F_SEEK to s_offset, from the start */
static void s_seek(void) __naked
{
    __asm
        push ix
        ld de, (_s_offset)
        ld bc, (_s_offset + 2)
        ld ix, 0            ; (IXL: from the start)
        ld a, (_s_handle)
        rst 8
        .db 0x9f            ; F_SEEK
        pop ix
        ret
    __endasm;
}

/* F_READ of s_len bytes to s_buf */
static void s_read(void) __naked
{
    __asm
        push ix
        ld ix, (_s_buf)
        ld bc, (_s_len)
        ld a, (_s_handle)
        rst 8
        .db 0x9d            ; F_READ
        pop ix
        ld hl, (_s_buf)     ; (the next read after this one: pack_read)
        ld bc, (_s_len)
        add hl, bc
        ld (_s_buf), hl
        ret
    __endasm;
}

/* (pack.h) one call, with the ROM in and DivMMC's automapping on; MMU0-1 and NR 0x0A put back after.
 * The interrupts are off for the call alone, as DivMMC is over the bottom 16K meanwhile, where
 * the music's interrupt maps its pages; and the game's clock held until the next video_frame
 * (music_play.h: the song plays on, unless it is its loader that reads). */
void pack_call(void (*fn)(void))
{
    music_hold();
    intrinsic_di();
    uint8_t mmu0 = ZXN_READ_REG(0x50), mmu1 = ZXN_READ_REG(0x51), nr0a = ZXN_READ_REG(0x0a);
    ZXN_NEXTREG(0x50, 0xff);
    ZXN_NEXTREG(0x51, 0xff);
    ZXN_NEXTREGA(0x0a, nr0a | 0x10);
    fn();
    intrinsic_di();
    ZXN_NEXTREGA(0x0a, nr0a);
    ZXN_NEXTREGA(0x50, mmu0);
    ZXN_NEXTREGA(0x51, mmu1);
    if (g_mus_running)
        intrinsic_ei();
}

int pack_init(void)
{
    /* (tools/nex_stub.asm: the handle at offset 3 of its page, the pack's offset at 4-7) */
    uint8_t mmu2 = ZXN_READ_REG(0x52);
    ZXN_NEXTREGA(0x52, STUB_PAGE);
    s_handle = *(volatile uint8_t *)0x4003;
    s_base = *(volatile uint32_t *)0x4004;
    ZXN_NEXTREGA(0x52, mmu2);
    return 0;
}

void pack_seek(uint32_t offset)
{
    s_offset = s_base + offset;
    pack_call(s_seek);
}

/* (a read at a time at most: each esxDOS call holds the music's interrupt off - music_play.h) */
#define PACK_CHUNK 1024 /* (pack_read: its asm has it) */

void pack_read(void *dst, uint16_t n) __naked
{
    (void)dst;
    (void)n;
    __asm
        pop af              ; (the return)
        pop hl              ; dst
        pop de              ; n
        push de
        push hl
        push af
        ld (_s_buf), hl
    pack_read_more:
        ld a, d
        or e
        ret z
        ld bc, 1024         ; PACK_CHUNK, or what is left if less
        ld a, d
        cp 4
        jr nc, pack_read_chunk
        ld b, d
        ld c, e
    pack_read_chunk:
        ld (_s_len), bc
        ex de, hl
        or a
        sbc hl, bc
        push hl             ; (n left)
        ld hl, _s_read
        push hl
        call _pack_call
        pop af
        pop de
        jr pack_read_more
    __endasm;
}
