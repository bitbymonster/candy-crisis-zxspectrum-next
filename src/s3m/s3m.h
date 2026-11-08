/* The S3M replayer: Scream Tracker 3.21's, after Olav Sørensen's st3play (BSD 3-clause,
 * https://github.com/8bitbubsy/st3play; see NOTICE), cut down to its sample channels and
 * reshaped for the Z80: the song lives in far memory (far.h), and the mixing is mixer.c's.
 * The same code runs on the Next and in the host build (tools/host_main.c), which renders it to
 * a WAV and dumps the replayer's state tick by tick for comparing with st3play's.
 *
 * Names follow st3play's (and so ST3's own: zchn, aspd, docmd1...) so the two can be read
 * side by side. */
#ifndef S3M_H
#define S3M_H

#include <stdbool.h>
#include <stdint.h>

#define C2FREQ 8363
#define MAX_ORDERS 256
#define MAX_INSTRUMENTS 99
#define MAX_PATTERNS 100
/* Channels: 0-15 are the samples' (ST3's L1-L8, R1-R8), 16-31 the AdLib's, which aren't
 * played, but their effects (speed, tempo, jumps...) are. */
#define ACHANNELS 32
#define PCM_CHANNELS 16

/* Bytes after each sample in far memory: the loop continued (or a fade to silence), so a run
 * of mixed samples can overshoot the end and be wrapped afterwards (mixer.c). */
#define SAMPLE_PAD 1024

typedef struct {
    uint32_t lin; /* far address of the 8-bit unsigned data, SAMPLE_PAD bytes after it */
    uint16_t length, lbeg, lend, c2spd;
    uint16_t mend; /* a loop's end as ST3 plays it: a short loop unrolled to under 500 bytes */
    uint8_t type, vol, flags;
} s3m_ins_t;

typedef struct zchn_t {
    /* the mixer's view (st3play's m_*), first: mix.asm reads them at these offsets */
    uint8_t m_ins;    /* +0  the sample playing (1-99), 0 none (st3play's m_base) */
    uint8_t m_mixvol; /* +1  the volume mixed at, 0-63: m_vol, halved at the centre (s3m.c) */
    uint8_t m_side;   /* +2  the output it is mixed to: MIX_L, MIX_R, MIX_M (mixer.h) */
    uint8_t m_stepi;  /* +3  the step a mixed sample: m_stepi + m_stepf / 65536 (0: stopped) */
    uint16_t m_stepf; /* +4 */
    uint16_t m_pos;   /* +6 */
    uint16_t m_poslow; /* +8 */
    uint16_t m_end;   /* +10 */
    uint16_t m_loop;  /* +12 */
    uint32_t m_lin;   /* +14 the sample's far address (s3m_ins_t.lin) */
    uint8_t m_vol;    /* 0-63 (st3play's) */

    int8_t aorgvol, avol;
    bool atreon;
    uint8_t channelnum, achannelused, aglis, atremor, atrigcnt, anotecutcnt, anotedelaycnt;
    uint8_t a0volcut, avibtretype, note, ins, vol, cmd, info, lastins, lastnote, alastnfo;
    uint8_t alasteff, alasteff1;
    int16_t avibcnt, asldspd, aspd, aorgspd;
    uint16_t astartoffset, astartoffset00, ac2spd;
    int8_t amixtype;
    uint8_t apanpos;
} zchn_t;

typedef struct {
    char name[29];
    uint16_t ordnum, insnum, patnum, flags, cwtv, ffv;
    uint8_t globalvol0, initspeed, inittempo, mastermul, defaultpan252;
    uint8_t channel[32];
    uint8_t defaultpan[32];
    uint8_t order[MAX_ORDERS + 1];
    uint32_t patlin[MAX_PATTERNS]; /* far address of each pattern's packed rows, 0 none */
    s3m_ins_t ins[MAX_INSTRUMENTS];
    bool gus; /* played as with a Gravis Ultrasound (else a Sound Blaster Pro): st3play's guess */
    uint16_t used; /* bit n: sample channel n has notes in the patterns (s3m_load.c) */

    zchn_t ch[ACHANNELS];
    bool oldstvib, fastvolslide, amigalimits, stereomode;
    int16_t np_patoff, aspdmin, aspdmax, np_ord, np_row, np_pat, globalvol;
    uint16_t masterflags;
    int8_t patterndelay, patloopcount, lastachannelused;
    uint8_t musicmax, breakpat, startrow, musiccount, tempo;
    int16_t jmptoord, patloopstart, jumptorow;
    uint16_t useglobalvol, patmusicrand;
    uint8_t KxyLxxVolslideType;
    bool ended; /* the order list reached its end (and restarted) */
    uint8_t mastervol; /* the post table's master volume (mixer.c) */
} song_t;

#ifdef __Z88DK_ZXNEXT__
/* (candycrisis: in the music's data page, mapped while it plays: ../next_mem.h) */
#include "next_mem.h"
#define song (*(song_t *)SONG_ADDR)
#else
extern song_t song;
#endif

/* The mixer's rate (samples a second) and how many make a tick: set by s3m_play. */
extern uint16_t s3m_rate;
extern uint32_t s3m_tick_len; /* samples a tick, 16.16 */

/* Start the loaded song from order 0 (st3play's zplaysong). */
void s3m_play(uint16_t rate);
/* One tick (st3play's dorow and updateregs): called by the mixer when a tick's samples are
 * done. */
void s3m_tick(void);
#ifndef __Z88DK_ZXNEXT__
/* (the host build: called after each tick, to dump the state) */
extern void (*s3m_trace)(void);
#endif

/* Jump to an order (the player's keys). */
void s3m_goto_order(int16_t order);

/* The step a mixed sample for ch->aspd (st3play's setspd), and the volume (setvol). */
void setspd(zchn_t *ch);
void setvol(zchn_t *ch);
/* The channel's output (mixer.h MIX_*) from its pan and the song's stereo flag. */
void s3m_set_side(zchn_t *ch);

#endif
