/* The mixer: the sample channels mixed as Scream Tracker 3 mixed them for a Sound Blaster
 * (st3play's sbpro.c): each sample scaled by its volume to 8 bits, summed around 1024, and
 * the sum's 11 bits turned into the output by the "post table" (the master volume, clipped).
 *
 * Three outputs: left, right and centre, for the Next's DACs B (left), C (right) and A+D
 * (both).  A frame's samples are made in two halves (next_main.c: the copper plays one while
 * the other is made); each half is split where the ticks fall (s3m.c s3m_tick), and each channel
 * is mixed through the half in runs (mix_run: the Next's in mix.asm, the host's in mixer.c). */
#ifndef MIXER_H
#define MIXER_H

#include <stdint.h>

#include "s3m.h"

#define MIX_L 0
#define MIX_R 1
#define MIX_M 2

/* Samples in a half frame, at most (mix.asm unrolls its loop for them) */
#define MIX_HALF_MAX 112

/* One run of samples: a channel's, from its sample into an accumulator (a page of 16-bit
 * sums); mix_run moves src and frac on. */
typedef struct {
#ifdef __Z88DK_ZXNEXT__
    uint16_t src; /* in the window far_map maps */
#else
    const uint8_t *src;
#endif
    uint16_t frac;
    uint16_t stepf;
    uint8_t stepi;
    uint8_t vol; /* 0-63: the volume table's page */
    uint8_t n;   /* 0-MIX_HALF_MAX */
    uint8_t *acc;
} mix_run_t;

extern mix_run_t g_run;
void mix_run(void);

/* Set up for the rate (samples a second) and samples a half frame; the tables. */
void mix_init(uint16_t rate, uint8_t half);
/* The post table for the song's master volume and the user's boost (0 = as the song asks;
 * each step is about 1.5dB) */
void mix_post_table(int8_t boost);
/* The post table's output for silence */
uint8_t mix_silence(void);
/* Mix the next half frame into the accumulators, then out through the post table:
 * g_out[MIX_L..MIX_M][0..half-1] on the host; on the Next into the copper program's half at
 * dst (its first MOV's value: next_main.c), in ring slot `slot` (next_mem.h). */
void mix_half(uint8_t *dst, uint8_t slot);

/* (from s3m.c) a channel's step for a speed (st3play's aspd, ST3's period); the tick's length
 * for a tempo */
void mix_set_step(zchn_t *ch, uint16_t spd);
void mix_set_tempo(uint8_t bpm);

extern uint8_t g_mix_half;   /* samples a half frame */
extern uint8_t g_mix_active; /* channels mixed in the last half (for the display) */

#ifndef __Z88DK_ZXNEXT__
extern uint8_t g_out[3][MIX_HALF_MAX];
extern uint8_t g_voltab[64][256];
#endif

#endif
