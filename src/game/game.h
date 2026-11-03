/* The game as the port runs it (game.c) */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>

void GameInit( void );  /* the game's state as the original's start-up leaves it */
void GameTick( void );  /* one pass of the original's main loop: a tick */

/* The pieces' seed at the start of each round (the original's SDL_GetTicks()): set it before */
extern uint32_t g_port_seed;

#endif
