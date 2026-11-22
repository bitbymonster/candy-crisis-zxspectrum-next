/* Finding the pack on the Next (pack.h): the .nex's handle and the pack's offset in it, which
 * tools/nex_stub.asm leaves in page 174, and candy.dat beside it, if it is there and of this build.
 * Run once, in the front end's bank (far.h) rather than main memory, which is short; its esxDOS call is
 * made through pack_call, as config.c's. */
#include "far.h" /* (first: the switchable banks) */
#include "pack.h"

#include <arch/zxn.h>

#include "assets.h"
#include "next_mem.h"

extern uint8_t g_pack_h0, g_pack_h1, g_pack_full, g_pack_stale, g_pack_levels; /* (pack_next.c) */
extern uint32_t g_pack_base;

/* F_OPEN of candy.dat (the current folder, as the settings file): its handle in g_pack_h1, 0 if
 * it is not there */
static const char s_dat[] = "candy.dat";
static void s_open(void) __naked
{
    __asm
        push ix
        ld ix, _s_dat
        ld a, 0x2a          ; the default drive
        ld b, 1             ; read
        rst 8
        .db 0x9a            ; F_OPEN
        jr nc, open_ok
        xor a
    open_ok:
        ld (_g_pack_h1), a
        pop ix
        ret
    __endasm;
}

int pack_init(void)
{
    static uint8_t hdr[PACK_DATA_HEADER];
    static const uint8_t want[PACK_DATA_HEADER] = PACK_DATA_HEADER_BYTES;
    uint8_t i, ok = 1;
    /* (tools/nex_stub.asm: the handle at offset 3 of its page, the pack's offset at 4-7) */
    uint8_t mmu2 = ZXN_READ_REG(0x52);
    ZXN_NEXTREGA(0x52, STUB_PAGE);
    g_pack_h0 = *(volatile uint8_t *)0x4003;
    g_pack_base = *(volatile uint32_t *)0x4004;
    ZXN_NEXTREGA(0x52, mmu2);
    /* candy.dat: its header, last, is "CCDATA", its version, the rest's size and checksum */
    pack_call(s_open);
    if (g_pack_h1) {
        g_pack_full = 1;
        pack_seek(PACK_SIZE);
        pack_read(hdr, PACK_DATA_HEADER);
        for (i = 0; i < PACK_DATA_HEADER; i++)
            ok &= hdr[i] == want[i];
        g_pack_full = ok;
        g_pack_stale = !ok;
        if (ok)
            g_pack_levels = 12;
    }
    return 0;
}
