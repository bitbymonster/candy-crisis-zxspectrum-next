/* The keys and joysticks read (keys.h input_read), on the Next.  The music's interrupt samples
 * them too, once a frame (input_sample, from music_isr.asm), into s_seen: a key it saw down
 * counts as down at the next input_read, so a tap between two of the game's ticks, when they
 * come slowly, is not lost. */
#include <arch/zxn.h>
#include <intrinsic.h>

#include "keys.h"

/* (s_seen's rows, NR 0xB0, NR 0xB1, then the joysticks: as g_key_rows then g_joy) */
static uint8_t s_seen[12];

/* The keys and joysticks down now, ORed into s_seen (the matrix's rows read active low; a
 * joystick's port reading 0xFF is none there) */
void input_sample(void) __naked
{
    __asm
        ld hl, _s_seen
        ld bc, 0xfefe
    sample_row:
        in a, (c)
        cpl
        and 0x1f
        or (hl)
        ld (hl), a
        inc hl
        rlc b               ; (0xFE, 0xFD ... 0x7F: then no carry)
        jr c, sample_row
        ld bc, 0x243b
        ld a, 0xb0
        out (c), a
        inc b
        in a, (c)
        or (hl)
        ld (hl), a
        inc hl
        dec b
        ld a, 0xb1
        out (c), a
        inc b
        in a, (c)
        or (hl)
        ld (hl), a
        inc hl
        ld bc, 0x001f
        call sample_joy
        ld c, 0x37
    sample_joy:
        in a, (c)
        inc a
        jr z, sample_none   ; (0xFF: none)
        dec a
        or (hl)
        ld (hl), a
    sample_none:
        inc hl
        ret
    __endasm;
}

void input_read(void)
{
    input_sample();
    intrinsic_di();
    for (uint8_t i = 0; i < 10; i++) {
        g_key_rows[i] = s_seen[i];
        s_seen[i] = 0;
    }
    g_joy[0] = s_seen[10];
    g_joy[1] = s_seen[11];
    s_seen[10] = s_seen[11] = 0;
    intrinsic_ei();
}
