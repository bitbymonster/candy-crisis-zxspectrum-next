/* The game's state, one line a tick, for comparing the port with the original
 * (tools/reference/build.py builds the original with this file; the port's host build compiles
 * it too, against the port's own headers, which keep the original's names).
 *
 * trace_open(): CC_TRACE=FILE to write to, CC_TRACE_LEVEL (1) to start at, CC_TRACE_TICKS
 * (20000) to stop after; CC_TRACE_SEED (1) for both players' piece seeds.  The computer plays
 * both sides, unless CC_TRACE_MONKEY=SEED: then player 0 is a player, against the computer
 * (a one-player game), pressing keys at random (trace_keys(), in place of CheckKeys: the
 * random numbers its own).  trace_tick() after each pass of the main loop: one line, then the
 * tick counter moves on; the run ends when a round is won or lost, or after the ticks asked
 * for.  In a line, each player's grids are 13 rows of 6 cells, a character each (death: two hex
 * digits each). */
#include <stdio.h>
#include <stdlib.h>

#include "trace.h"

unsigned int g_trace_ticks;
int g_trace;
static FILE *s_out;
static long s_stop;
static unsigned long s_monkey; /* (0: none) */
static int s_held[4];          /* the monkey's keys: ticks left to hold each (left, right, drop, rotate) */

static void s_grid(signed char g[kGridAcross][kGridDown], int bias)
{
    for (int y = 0; y < kGridDown; y++)
        for (int x = 0; x < kGridAcross; x++)
            if (bias < 0)
                fprintf(s_out, "%02x", g[x][y] & 0xff);
            else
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
    s_monkey = getenv("CC_TRACE_MONKEY") ? strtoul(getenv("CC_TRACE_MONKEY"), NULL, 10) : 0;
}

int trace_monkey(void)
{
    return s_monkey != 0;
}

static int s_monkey_rand(int n)
{
    s_monkey = s_monkey * 1103515245UL + 12345UL;
    return (int)(((s_monkey >> 16) & 0x7fff) * (unsigned long)n >> 15);
}

/* The monkey's keys for player 0, as CheckKeys counts them (hitKey: the ticks held, 0 if up):
 * each key, when up, goes down one tick in 12 (rotate, drop) or 20 (left, right), and is held
 * 1-30 ticks */
void trace_keys(void)
{
    short *keys[4] = { &hitKey[0].left, &hitKey[0].right, &hitKey[0].drop, &hitKey[0].rotate };
    static const int chance[4] = { 20, 20, 12, 12 };
    for (int k = 0; k < 4; k++) {
        if (!s_held[k] && s_monkey_rand(chance[k]) == 0)
            s_held[k] = 1 + s_monkey_rand(30);
        if (s_held[k]) {
            s_held[k]--;
            (*keys[k])++;
        } else
            *keys[k] = 0;
    }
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
        s_grid(death[p], -1);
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
