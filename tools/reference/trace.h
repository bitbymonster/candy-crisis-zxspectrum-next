/* The tick-by-tick trace (trace.c), in the original and in the port's host build */
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

#include "main.h"
#include "players.h"
#include "score.h"
#include "grays.h"
#include "zap.h"
#include "level.h"
#include "opponent.h"
#include "control.h"
#include "random.h"

extern uint32_t g_trace_ticks; /* (the original's unsigned int, 32 bits: 16 on the Z80, which wrapped at 65536) */
extern int g_trace;

void trace_open(void);
unsigned int trace_seed(void);
int trace_level(void);
int trace_monkey(void);  /* player 0 a player, pressing keys at random */
int trace_solo(void);    /* nobody on the right: solitaire (player 0 the computer, or the monkey) */
int trace_tutorial(void); /* the tutorial */
void trace_keys(void);   /* (in place of CheckKeys, with the monkey) */
void trace_tick(void);
/* (uint32_t: the original's unsigned int, which is 32 bits, as uint32_t is, on the host) */
uint32_t TraceRandomSeed(void); /* random.c's internalRandomSeed */
extern uint32_t randomSeed[2];   /* (random.c's, in no header) */

#endif
