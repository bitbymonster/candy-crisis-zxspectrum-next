/* Loading a song (music.h), in the loader's page with s3mplay's loader (MUS_LOAD_PAGE at
 * 0x6000, run through mus_call with the music's data page mapped: next_mem.h): the song, an S3M
 * in the data pack (assets.h SONG_TABLE), read by s3m_load as if it were a file (io.h). */
#include <stdbool.h>
#include <stdint.h>

#include <arch/zxn.h>

#include "assets.h"
#include "far.h"
#include "io.h"
#include "next_mem.h"
#include "pack.h"
#include "s3m.h"
#include "s3m_load.h"

uint32_t g_far_top;
extern uint8_t g_mus_which; /* (music_next.c: the song to load) */

static const uint32_t s_songs[SONGS][2] = SONG_TABLE; /* (offset, size) */
static uint32_t s_base, s_size, s_pos;

/* lin's page alone at MMU7 (0xe000-0xffff): lin there (s3mplay's mix.asm far_map7) */
uint8_t *far_map7(uint32_t lin) __z88dk_fastcall __naked
{
    (void)lin;
    __asm
        ld a, h
        rlca
        rlca
        rlca
        and 7
        ld b, a
        ld a, e
        add a, a
        add a, a
        add a, a
        or b
        nextreg 0x57, a
        ld a, h             ; 0xe000 + (lin & 0x1fff)
        or 0xe0
        ld h, a
        ret
    __endasm;
}

bool io_open(const char *name)
{
    (void)name;
    s_pos = 0;
    pack_seek(s_base);
    return true;
}

void io_close(void)
{
}

uint16_t io_read(void *dst, uint16_t n)
{
    if (n > s_size - s_pos)
        n = (uint16_t)(s_size - s_pos);
    pack_read(dst, n);
    s_pos += n;
    return n;
}

bool io_seek(uint32_t pos)
{
    if (pos > s_size)
        return false;
    s_pos = pos;
    pack_seek(s_base + pos);
    return true;
}

uint32_t io_size(void)
{
    return s_size;
}

/* Song g_mus_which loaded: true if it was */
bool mus_load(void)
{
    /* the far memory there is: to page 223 with 2MB, to 95 with 1MB (where 223 is 95); the byte
     * tested put back (page 223 is Layer 2's second screen: next_mem.h) */
    volatile uint8_t *b = (volatile uint8_t *)0xe000;
    ZXN_WRITE_MMU7(223);
    uint8_t was = *b;
    *b = 0x55;
    ZXN_WRITE_MMU7(95);
    *b = 0xaa;
    ZXN_WRITE_MMU7(223);
    g_far_top = (uint32_t)(*b == 0x55 ? SFX_PAGE : 96) << 13; /* (the samples' after: next_mem.h) */
    *b = was;

    s_base = s_songs[g_mus_which][0];
    s_size = s_songs[g_mus_which][1];
    return s3m_load("") == 0;
}

/* The sound effects (next_mem.h), once: the samples (the pack's SFX_PCM) into their pages
 * (SFX_PAGE), the AY's tables (SFX_AY) after the ring (SFX_AY_ADDR, in SLOT_PAGE) */
void mus_load_sfx(void)
{
    uint32_t lin = (uint32_t)SFX_PAGE << 13, n = SFX_PCM_SIZE;
    pack_seek(ASSET_SFX_PCM);
    while (n) {
        uint16_t k = n > 0x2000 ? 0x2000 : (uint16_t)n;
        pack_read(far_map7(lin), k);
        lin += k;
        n -= k;
    }
    pack_seek(ASSET_SFX_AY);
    pack_read(far_map7(((uint32_t)SLOT_PAGE << 13) + (SFX_AY_ADDR - 0x2000)), SFX_AY_SIZE);
}
#if SFX_AY_SIZE > 0x4000 - SFX_AY_ADDR || SLOT_ADDR + RING * SLOT_SIZE > SFX_AY_ADDR
#error "the AY's effects' tables are more than the ring's page holds"
#endif
#if SFX_PCM_SIZE > (L2_PAGE2 - SFX_PAGE) * 0x2000UL
#error "the samples are more than their pages hold"
#endif
