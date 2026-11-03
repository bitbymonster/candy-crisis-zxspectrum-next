/* The tick-by-tick trace (trace.c), in the original and in the port's host build */
#ifndef TRACE_H
#define TRACE_H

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
void trace_tick(void);
unsigned int TraceRandomSeed(void); /* random.c's internalRandomSeed */
extern unsigned int randomSeed[2];   /* (random.c's, in no header) */

#endif
