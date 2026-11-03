/* The keys (src/game/keyselect.h CheckKeys), for the host build: as input_next.c's, with the
 * arrows as the Next's cursor keys, and Z and X too (rotate, drop) */
#include <SDL3/SDL.h>

#include "main.h"
#include "keyselect.h"

static void s_count(short *k, int down)
{
    if (down)
        (*k)++;
    else
        *k = 0;
}

void CheckKeys(void)
{
    const bool *k = SDL_GetKeyboardState(NULL);
    s_count(&hitKey[0].left, k[SDL_SCANCODE_O] || k[SDL_SCANCODE_LEFT]);
    s_count(&hitKey[0].right, k[SDL_SCANCODE_P] || k[SDL_SCANCODE_RIGHT]);
    s_count(&hitKey[0].rotate, k[SDL_SCANCODE_Q] || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_Z]);
    s_count(&hitKey[0].drop, k[SDL_SCANCODE_A] || k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_X]);
}
