/* The game's state, one line a tick, for comparing the port with the original
 * (tools/reference/build.py builds the original with this file; the port's host build compiles
 * it too, against the port's own headers, which keep the original's names).
 *
 * trace_start(): CC_TRACE=FILE to write to, CC_TRACE_LEVEL (1) to start at, CC_TRACE_TICKS
 * (20000) to stop after; CC_TRACE_SEED (1) for both players' piece seeds.  The computer plays
 * both sides.  trace_tick() after each pass of the main loop: one line, then the tick counter
 * moves on; the run ends when a round is won or lost, or after the ticks asked for. */
#include <stdio.h>
#include <stdlib.h>

#include "trace.h"

unsigned int g_trace_ticks;
int g_trace;
static FILE *s_out;
static long s_stop;

static void s_grid(signed char g[kGridAcross][kGridDown], int bias)
{
    for (int y = 0; y < kGridDown; y++)
        for (int x = 0; x < kGridAcross; x++)
            fputc(g[x][y] + bias, s_out);
}

void trace_open(void)
{
    const char *path = getenv("CC_TRACE");
    if (!path)
        return;
    s_out = fopen(path, "w");
    if (!s_out) {
        perror(path);
        exit(1);
    }
    g_trace = 1;
    s_stop = getenv("CC_TRACE_TICKS") ? atol(getenv("CC_TRACE_TICKS")) : 20000;
}

unsigned int trace_seed(void)
{
    return getenv("CC_TRACE_SEED") ? (unsigned int)atol(getenv("CC_TRACE_SEED")) : 1;
}

int trace_level(void)
{
    return getenv("CC_TRACE_LEVEL") ? atoi(getenv("CC_TRACE_LEVEL")) : 1;
}

void trace_tick(void)
{
    fprintf(s_out, "t%u rnd%u,%u,%u", g_trace_ticks, TraceRandomSeed(), randomSeed[0], randomSeed[1]);
    for (int p = 0; p < 2; p++) {
        fprintf(s_out, " | p%d role%d ctl%d xyr%d,%d,%d,%d col%d,%d next%d,%d,%d,%d mg%d,%d spd%d drop%d half%d anim%d"
                       " chain%d score%ld,%ld grays%d,%d,%d,%d,%d,%d un%d lock%d emo%d dest%d,%d bt%u ",
                p, role[p], control[p], blobX[p], blobY[p], blobR[p], blobSpin[p], colorA[p], colorB[p],
                nextA[p], nextB[p], nextM[p], nextG[p], magic[p], grenade[p], speed[p], dropping[p],
                halfway[p], anim[p], chain[p], (long)score[p], (long)displayedScore[p], grays[p][0],
                grays[p][1], grays[p][2], grays[p][3], grays[p][4], grays[p][5], unallocatedGrays[p],
                lockGrays[p], emotions[p], destinationX[p], destinationR[p], (unsigned)blobTime[p]);
        s_grid(grid[p], 'a');
        fputc(' ', s_out);
        s_grid(suction[p], 'A');
        fputc(' ', s_out);
        s_grid(charred[p], 'a');
        fputc(' ', s_out);
        s_grid(death[p], 'Z');
        fputc(' ', s_out);
        s_grid(glow[p], '0');
    }
    fprintf(s_out, " | opp%d,%d level%d\n", opponentFrame, opponentMood, level);
    g_trace_ticks++;
    int over = 0;
    for (int p = 0; p < 2; p++)
        if (role[p] == kLosing || role[p] == kWinning)
            over = 1;
    if (over || (long)g_trace_ticks >= s_stop) {
        fclose(s_out);
        exit(0);
    }
}
