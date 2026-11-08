/* The keys (src/game/keyselect.h CheckKeys), on the Next: player 0's controls into hitKey as the
 * original counts them (the ticks each is held, 0 when up).  O or cursor left, P or cursor
 * right, Q, SPACE or cursor up to rotate, A or cursor down to drop; or a Kempston joystick
 * (fire rotates, down drops).  (The original's player 2 keys and the controls menu: later.)
 *
 * The music's interrupt samples them too, once a frame (input_sample, from music_isr.asm), and a
 * control it saw down counts as down at the next CheckKeys: so a tap between two of the game's
 * ticks, when they come slowly, is not lost. */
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

#define C_LEFT 1
#define C_RIGHT 2
#define C_ROTATE 4
#define C_DROP 8

/* The controls down now (C_*) */
static uint8_t s_controls(void)
{
    uint8_t yuiop = s_row(0xdf), qwert = s_row(0xfb), asdfg = s_row(0xfd), space = s_row(0x7f);
    uint8_t ext = ZXN_READ_REG(0xb0); /* (the cursor keys: bit 3 up, 2 down, 1 left, 0 right) */
    uint8_t joy = z80_inp(0x1f);      /* (Kempston: bit 4 fire, 3 up, 2 down, 1 left, 0 right) */
    uint8_t c = 0;
    if (joy == 0xff)
        joy = 0;                      /* (none there) */
    if ((yuiop & 0x02) || (ext & 0x02) || (joy & 0x02))
        c |= C_LEFT;
    if ((yuiop & 0x01) || (ext & 0x01) || (joy & 0x01))
        c |= C_RIGHT;
    if ((qwert & 0x01) || (space & 0x01) || (ext & 0x08) || (joy & 0x18))
        c |= C_ROTATE;
    if ((asdfg & 0x01) || (ext & 0x04) || (joy & 0x04))
        c |= C_DROP;
    return c;
}

static volatile uint8_t s_seen; /* (seen down by the interrupt since the last CheckKeys) */

void input_sample(void)
{
    s_seen |= s_controls();
}

void CheckKeys(void)
{
    uint8_t c = s_controls() | s_seen;
    s_seen = 0;
    s_count(&hitKey[0].left, c & C_LEFT);
    s_count(&hitKey[0].right, c & C_RIGHT);
    s_count(&hitKey[0].rotate, c & C_ROTATE);
    s_count(&hitKey[0].drop, c & C_DROP);
}
