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

uint8_t keys_held(uint8_t p)
{
    const uint8_t *k = g_keys[p][0];
    uint8_t c = 0;
    for (uint8_t bit = 1; bit < 16; bit <<= 1, k += 2)
        if (key_down(k[0]) || key_down(k[1]))
            c |= bit;
    return c;
}

/* A player's controls down: their keys and joystick */
static uint8_t s_player(uint8_t p)
{
    uint8_t c = keys_held(p), j = g_joystick[p] ? g_joy[g_joystick[p] - 1] : 0;
    /* (Kempston / Mega Drive pad: bit 0 right, 1 left, 2 down, 3 up, 4 fire, 5 the pad's C) */
    if (j & 0x02)
        c |= C_LEFT;
    if (j & 0x01)
        c |= C_RIGHT;
    if (j & 0x38)
        c |= C_ROTATE;
    if (j & 0x04)
        c |= C_DROP;
    return c;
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
    input_read();
    for (uint8_t p = 0; p < PLAYERS; p++) {
        uint8_t c = s_player(p);
        KeyList *h = &hitKey[p];
        s_count(&h->left, c & C_LEFT);
        s_count(&h->right, c & C_RIGHT);
        s_count(&h->rotate, c & C_ROTATE);
        s_count(&h->drop, c & C_DROP);
    }
}
