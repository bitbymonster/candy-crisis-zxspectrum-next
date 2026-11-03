/* LZSA2 raw blocks (BlockFormat_LZSA2.md in lzsa), for the host build: what unlzsa2.asm does
 * on the Next.  (From rainbowislands' far.c.) */
#include "lzsa2.h"

#include <string.h>

static const uint8_t *s_in;
static int s_nibble_held = -1;

static unsigned s_nibble(void)
{
    if (s_nibble_held >= 0) {
        unsigned n = (unsigned)s_nibble_held;
        s_nibble_held = -1;
        return n;
    }
    uint8_t b = *s_in++;
    s_nibble_held = b & 15;
    return b >> 4;
}

void lzsa2_unpack(const uint8_t *src, uint8_t *out)
{
    uint16_t offset = 0;
    s_in = src;
    s_nibble_held = -1;
    for (;;) {
        uint8_t token = *s_in++;
        unsigned lits = (token >> 3) & 3;
        if (lits == 3) {
            unsigned n = s_nibble();
            lits += n;
            if (n == 15) {
                uint8_t b = *s_in++;
                if (b == 239) {
                    lits = s_in[0] | (unsigned)s_in[1] << 8;
                    s_in += 2;
                } else {
                    lits = b + 18u;
                }
            }
        }
        memcpy(out, s_in, lits);
        out += lits;
        s_in += lits;
        unsigned z = ((token >> 5) & 1) ^ 1; /* (the inverted bit) */
        switch (token >> 6) {
        case 0: /* 00Z: 5 bits */
            offset = (uint16_t)(0xffe0 | s_nibble() << 1 | z);
            break;
        case 1: /* 01Z: 9 bits */
            offset = (uint16_t)(0xfe00 | z << 8 | *s_in++);
            break;
        case 2: { /* 10Z: 13 bits, less 512 */
            unsigned n = s_nibble();
            offset = (uint16_t)((0xe000 | n << 9 | z << 8 | *s_in++) - 512);
            break;
        }
        default:
            if (!(token & 0x20)) { /* 110: 16 bits */
                offset = (uint16_t)(s_in[0] << 8 | s_in[1]);
                s_in += 2;
            } /* (111: the last offset again) */
            break;
        }
        unsigned len = (token & 7) + 2u;
        if (len == 9) {
            unsigned n = s_nibble();
            len += n;
            if (n == 15) {
                uint8_t b = *s_in++;
                if (b == 232)
                    return; /* the end */
                if (b == 233) {
                    len = s_in[0] | (unsigned)s_in[1] << 8;
                    s_in += 2;
                } else {
                    len = b + 24u;
                }
            }
        }
        const uint8_t *from = out + (int16_t)offset;
        while (len--)
            *out++ = *from++;
    }
}
