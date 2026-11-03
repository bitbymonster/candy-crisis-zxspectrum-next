/* The keys (src/game/keyselect.h CheckKeys), on the Next: player 0's controls into hitKey as the
 * original counts them (the ticks each is held, 0 when up).  O or cursor left, P or cursor
 * right, Q, SPACE or cursor up to rotate, A or cursor down to drop; or a Kempston joystick
 * (fire rotates, down drops).  (The original's player 2 keys and the controls menu: later.) */
#include <arch/zxn.h>
#include <z80.h>

#include "main.h"
#include "keyselect.h"

/* a row of the keyboard's matrix, its keys active high (bit 0 the outermost) */
static uint8_t s_row(uint8_t half)
{
    return (uint8_t)~z80_inp((uint16_t)half << 8 | 0xfe) & 0x1f;
}

static void s_count(short *k, uint8_t down)
{
    if (down)
        (*k)++;
    else
        *k = 0;
}

void CheckKeys(void)
{
    uint8_t yuiop = s_row(0xdf), qwert = s_row(0xfb), asdfg = s_row(0xfd), space = s_row(0x7f);
    uint8_t ext = ZXN_READ_REG(0xb0); /* (the cursor keys: bit 3 up, 2 down, 1 left, 0 right) */
    uint8_t joy = z80_inp(0x1f);      /* (Kempston: bit 4 fire, 3 up, 2 down, 1 left, 0 right) */
    if (joy == 0xff)
        joy = 0;                      /* (none there) */
    s_count(&hitKey[0].left, (yuiop & 0x02) || (ext & 0x02) || (joy & 0x02));
    s_count(&hitKey[0].right, (yuiop & 0x01) || (ext & 0x01) || (joy & 0x01));
    s_count(&hitKey[0].rotate, (qwert & 0x01) || (space & 0x01) || (ext & 0x08) || (joy & 0x18));
    s_count(&hitKey[0].drop, (asdfg & 0x01) || (ext & 0x04) || (joy & 0x04));
}
