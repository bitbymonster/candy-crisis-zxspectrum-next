/* The controls (keys.h; src/game/keyselect.h CheckKeys), from the keys read (input_next.c,
 * input_sdl.c): in main memory on the Next. */
#include "keys.h"

#include "main.h"
#include "keyselect.h"

uint8_t g_keys[PLAYERS][KEY_CONTROLS][2];
uint8_t g_joystick[PLAYERS];
uint8_t g_key_rows[10];
uint8_t g_joy[2];

uint8_t key_down(uint8_t code)
{
    if (code >= KEY_CODES)
        return 0;
    return (uint8_t)(g_key_rows[code >> 3] & (1 << (code & 7)));
}

#define C_LEFT 1
#define C_RIGHT 2
#define C_ROTATE 4
#define C_DROP 8

/* (on the Next in Z80 code, input_asm.asm: the same) */
#ifndef __SDCC
uint8_t keys_held(uint8_t p)
{
    const uint8_t *k = g_keys[p][0];
    uint8_t c = 0;
    for (uint8_t bit = 1; bit < 16; bit <<= 1, k += 2)
        if (key_down(k[0]) || key_down(k[1]))
            c |= bit;
    return c;
}
#endif

/* A control's count in hitKey: the ticks it has been held, 0 when not (the original's) */
#define COUNT(k, down) do { if (down) (k)++; else (k) = 0; } while (0)

void CheckKeys(void)
{
    /* (each player's keys and joystick, then the counts, in place: these were small functions,
     * and sdcc's calls cost more than their work) */
    KeyList *h = hitKey;
    uint8_t p, c, j;
    input_read();
    for (p = 0; p < PLAYERS; p++, h++) {
        c = keys_held(p);
        j = g_joystick[p];
        if (j) {
            /* (Kempston / Mega Drive pad: bit 0 right, 1 left, 2 down, 3 up, 4 fire, 5 the pad's C) */
            j = g_joy[j - 1];
            if (j & 0x02)
                c |= C_LEFT;
            if (j & 0x01)
                c |= C_RIGHT;
            if (j & 0x38)
                c |= C_ROTATE;
            if (j & 0x04)
                c |= C_DROP;
        }
        COUNT(h->left, c & C_LEFT);
        COUNT(h->right, c & C_RIGHT);
        COUNT(h->rotate, c & C_ROTATE);
        COUNT(h->drop, c & C_DROP);
    }
}
