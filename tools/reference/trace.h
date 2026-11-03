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

extern unsigned int g_trace_ticks;
extern int g_trace;

void trace_open(void);
unsigned int trace_seed(void);
int trace_level(void);
int trace_monkey(void);  /* player 0 a player, pressing keys at random */
void trace_keys(void);   /* (in place of CheckKeys, with the monkey) */
void trace_tick(void);
/* (uint32_t: the original's unsigned int, which is 32 bits, as uint32_t is, on the host) */
uint32_t TraceRandomSeed(void); /* random.c's internalRandomSeed */
extern uint32_t randomSeed[2];   /* (random.c's, in no header) */

#endif
