/* The keys read (keys.h input_read), for the host build: the PC's keys as the Next's keys they
 * stand for (from rainbowislands' input.c): the letters, digits, ENTER, SPACE, the shifts; the
 * arrows as the Next's cursor keys, F1 as BREAK, backspace as DELETE, '.' as the Next's '.'.  No joysticks. */
#include <SDL3/SDL.h>
#include <string.h>

#include "keys.h"

static void s_key(const bool *k, SDL_Scancode sc, uint8_t code)
{
    if (k[sc])
        g_key_rows[code >> 3] |= (uint8_t)(1 << (code & 7));
}

void input_read(void)
{
    static const char matrix[] = "\0ZXCVASDFGQWERT1234509876POIUY\0LKJH\0\0MNB";
    const bool *k = SDL_GetKeyboardState(NULL);
    memset(g_key_rows, 0, sizeof(g_key_rows));
    g_joy[0] = g_joy[1] = 0;
    for (uint8_t i = 0; i < 40; i++) {
        char c = matrix[i];
        uint8_t code = (uint8_t)((i / 5) * 8 + i % 5);
        if (c >= 'A' && c <= 'Z')
            s_key(k, (SDL_Scancode)(SDL_SCANCODE_A + c - 'A'), code);
        else if (c == '0')
            s_key(k, SDL_SCANCODE_0, code);
        else if (c >= '1' && c <= '9')
            s_key(k, (SDL_Scancode)(SDL_SCANCODE_1 + c - '1'), code);
    }
    s_key(k, SDL_SCANCODE_LSHIFT, 0);
    s_key(k, SDL_SCANCODE_RETURN, KEY_ENTER);
    s_key(k, SDL_SCANCODE_SPACE, KEY_SPACE);
    s_key(k, SDL_SCANCODE_RSHIFT, 7 * 8 + 1);
    s_key(k, SDL_SCANCODE_RIGHT, KEY_CUR_RIGHT);
    s_key(k, SDL_SCANCODE_LEFT, KEY_CUR_LEFT);
    s_key(k, SDL_SCANCODE_DOWN, KEY_CUR_DOWN);
    s_key(k, SDL_SCANCODE_UP, KEY_CUR_UP);
    s_key(k, SDL_SCANCODE_F1, KEY_BREAK);
    s_key(k, SDL_SCANCODE_BACKSPACE, KEY_DELETE);
    s_key(k, SDL_SCANCODE_PERIOD, 64 + 4); /* (the Next's own '.') */
}
