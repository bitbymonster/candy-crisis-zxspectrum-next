/* The game's state, one line a tick, for comparing the port with the original
 * (tools/reference/build.py builds the original with this file; the port's host build compiles
 * it too, against the port's own headers, which keep the original's names).
 *
 * trace_open(): CC_TRACE=FILE to write to, CC_TRACE_LEVEL (1) to start at, CC_TRACE_TICKS
 * (20000) to stop after; CC_TRACE_SEED (1) for both players' piece seeds.  The computer plays
 * both sides, unless CC_TRACE_MONKEY=SEED: then player 0 is a player, against the computer
 * (a one-player game), pressing keys at random (trace_keys(), in place of CheckKeys: the
 * random numbers its own).  CC_TRACE_SOLO=1: nobody on the right (solitaire), player 0 the
 * computer or the monkey.  CC_TRACE_TUTORIAL=1: the tutorial, to its end (the game left).  trace_tick() after each pass of the main loop: one line, then the
 * tick counter moves on; the run ends when a round is won or lost, or after the ticks asked
 * for.  In a line, each player's grids are 13 rows of 6 cells, two hex digits each (a character
 * each would include control characters, which the Z80 simulator's console changes).
 *
 * Built with TRACE_FIXED (tools/z80_check.sh: the port's logic as sdcc compiles it, run by z88dk's
 * Z80 simulator) there is no environment: the trace goes to stdout, and its settings are
 * TRACE_LEVEL, TRACE_SEED, TRACE_MONKEY, TRACE_SOLO, TRACE_TUTORIAL and TRACE_TICKS, given when
 * building.  (Numbers are
 * printed as long: the Z80's int is 16 bits.) */
#include <stdio.h>
#include <stdlib.h>

#include "trace.h"

#ifdef TRACE_FIXED /* (z88dk's classic library for its test target writes the console only) */
#undef fprintf
#undef fputc
#undef fclose
#define fprintf(f, ...) printf(__VA_ARGS__)
#define fputc(c, f) putchar(c)
#define fclose(f) ((void)0)
#endif

uint32_t g_trace_ticks;
int g_trace;
static FILE *s_out;
static long s_stop;
static unsigned long s_monkey; /* (0: none) */
static int s_held[4];          /* the monkey's keys: ticks left to hold each (left, right, drop, rotate) */

/* (the output by characters, not printf: on the Z80 its library is more than the simulator's 64K
 * has room for) */
static void s_str(const char *t)
{
    while (*t)
        fputc(*t++, s_out);
}

static void s_ulong(unsigned long v)
{
    char d[11];
    int n = 0;
    do
        d[n++] = (char)('0' + v % 10);
    while (v /= 10);
    while (n)
        fputc(d[--n], s_out);
}

static void s_val(const char *label, long v)
{
    s_str(label);
    if (v < 0) {
        fputc('-', s_out);
        s_ulong(0UL - (unsigned long)v);
    } else
        s_ulong((unsigned long)v);
}

static void s_grid(signed char g[kGridAcross][kGridDown], int bias)
{
    for (int y = 0; y < kGridDown; y++)
        for (int x = 0; x < kGridAcross; x++)
            if (bias < 0) { /* (two hex digits: not printf's %02x, which the Z80's library lacks) */
                fputc("0123456789abcdef"[(g[x][y] >> 4) & 15], s_out);
                fputc("0123456789abcdef"[g[x][y] & 15], s_out);
            }
            else
                fputc(g[x][y] + bias, s_out);
}

#ifdef TRACE_FIXED
void trace_open(void)
{
    s_out = stdout;
    g_trace = 1;
    s_stop = TRACE_TICKS;
    s_monkey = TRACE_MONKEY;
}

unsigned int trace_seed(void)
{
    return TRACE_SEED;
}

int trace_level(void)
{
    return TRACE_LEVEL;
}

int trace_solo(void)
{
    return TRACE_SOLO;
}

int trace_tutorial(void)
{
    return TRACE_TUTORIAL;
}
#else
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

unsigned int trace_seed(void)
{
    return getenv("CC_TRACE_SEED") ? (unsigned int)atol(getenv("CC_TRACE_SEED")) : 1;
}

int trace_level(void)
{
    return getenv("CC_TRACE_LEVEL") ? atoi(getenv("CC_TRACE_LEVEL")) : 1;
}

int trace_solo(void)
{
    return getenv("CC_TRACE_SOLO") != NULL;
}

int trace_tutorial(void)
{
    return getenv("CC_TRACE_TUTORIAL") != NULL;
}
#endif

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

void trace_tick(void)
{
#ifdef TRACE_QUIET /* (no line: for timing the game alone in the Z80 simulator) */
    g_trace_ticks++;
    for (int p = 0; p < 2; p++)
        if (role[p] == kLosing || role[p] == kWinning || (long)g_trace_ticks >= s_stop) {
            s_val("t", (long)g_trace_ticks);
            fputc('\n', s_out);
            exit(0);
        }
    return;
#endif
    s_str("t");
    s_ulong((unsigned long)g_trace_ticks);
    s_str(" rnd");
    s_ulong((unsigned long)TraceRandomSeed());
    s_str(",");
    s_ulong((unsigned long)randomSeed[0]);
    s_str(",");
    s_ulong((unsigned long)randomSeed[1]);
    for (int p = 0; p < 2; p++) {
        /* (a field at a time) */
        s_val(" | p", p);
        s_val(" role", role[p]);
        s_val(" ctl", control[p]);
        s_val(" xyr", blobX[p]);
        s_val(",", blobY[p]);
        s_val(",", blobR[p]);
        s_val(",", blobSpin[p]);
        s_val(" col", colorA[p]);
        s_val(",", colorB[p]);
        s_val(" next", nextA[p]);
        s_val(",", nextB[p]);
        s_val(",", nextM[p]);
        s_val(",", nextG[p]);
        s_val(" mg", magic[p]);
        s_val(",", grenade[p]);
        s_val(" spd", speed[p]);
        s_val(" drop", dropping[p]);
        s_val(" half", halfway[p]);
        s_val(" anim", anim[p]);
        s_val(" chain", chain[p]);
        s_val(" score", (long)score[p]);
        s_val(",", (long)displayedScore[p]);
        s_val(" grays", grays[p][0]);
        for (int x = 1; x < kGridAcross; x++)
            s_val(",", grays[p][x]);
        s_val(" un", unallocatedGrays[p]);
        s_val(" lock", lockGrays[p]);
        s_val(" emo", emotions[p]);
        s_val(" dest", destinationX[p]);
        s_val(",", destinationR[p]);
        s_str(" bt");
        s_ulong((unsigned long)blobTime[p]);
        fputc(' ', s_out);
        s_grid(grid[p], -1);
        fputc(' ', s_out);
        s_grid(suction[p], -1);
        fputc(' ', s_out);
        s_grid(charred[p], -1);
        fputc(' ', s_out);
        s_grid(death[p], -1);
        fputc(' ', s_out);
        s_grid(glow[p], -1);
    }
    s_val(" | opp", opponentFrame);
    s_val(",", opponentMood);
    s_val(" level", level);
    fputc('\n', s_out);
    g_trace_ticks++;
    int over = showStartMenu; /* (the game left: the tutorial's end) */
    for (int p = 0; p < 2; p++)
        if (role[p] == kLosing || role[p] == kWinning)
            over = 1;
    if (over || (long)g_trace_ticks >= s_stop) {
        fclose(s_out);
        exit(0);
    }
}
