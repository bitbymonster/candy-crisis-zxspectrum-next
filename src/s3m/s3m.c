/* The S3M replayer (s3m.h): st3play's DIG*.C (Scream Tracker 3.21's replayer, ported to C by
 * Olav Sørensen) for the sample channels.
 *
 * Derived from st3play, Copyright (c) 2021-2025, Olav Sørensen, under the BSD 3-Clause
 * License: its conditions and disclaimer are in NOTICE.
 *
 * The AdLib channels' notes are skipped; their effects still run, as they steer the song
 * (speed, tempo, jumps).
 *
 * Kept as st3play has it, ST3's quirks included, so that its tick-by-tick state can be compared
 * with st3play's (tools/st3ref.c).  What differs:
 *   - the mixer's step (m_stepi.m_stepf) is for s3m_rate, not ST3's mixing rate;
 *   - the patterns and samples are in far memory (far.h), the samples unsigned;
 *   - no GUS or AdLib register updates, no SB Pro low-pass filter (S0x), which ST3.21 breaks;
 *   - three outputs, not ST3's stereo pans (s3m_set_side), and a stereo song's centred channels
 *     at half volume (s_mixvol). */
#include "s3m.h"

#include <stddef.h>

#include "arith.h"
#include "far.h"
#include "mixer.h"

#ifndef __Z88DK_ZXNEXT__
/* (candycrisis: on the Next the song is at SONG_ADDR, and these two in mixer.c, which is mapped
 * whenever the replayer is) */
song_t song;
uint16_t s3m_rate;
uint32_t s3m_tick_len;
#endif

static uint8_t *np_patseg; /* the pattern being read, mapped (far_map) for this tick */

#define CLAMP(x, low, high) (((x) > (high)) ? (high) : (((x) < (low)) ? (low) : (x)))
#define GET_LAST_NFO                                                                                \
    if (ch->info == 0)                                                                             \
        ch->info = ch->alastnfo;

/* ---- digdata.c ---- */

static const int8_t retrigvoladd[32] = {
    0, -1, -2, -4, -8, -16, 0, 0, 0, 1, 2, 4, 8, 16, 0, 0,
    0, 0,  0,  0,  0,  0,   10, 8, 0, 0, 0, 0, 0, 0, 24, 32};

/* (the last 8: ST3.21's overflow into the next table, as st3play keeps them) */
static const uint8_t octavediv[8 + 8] = {0, 1, 2, 3, 4, 5, 6, 7, 0, 5, 11, 17, 27, 32, 42, 47};

static const uint16_t xfinetune_amiga[16] = {8363, 8413, 8463, 8529, 8581, 8651, 8723, 8757,
                                             7895, 7941, 7985, 8046, 8107, 8169, 8232, 8280};

static const int16_t notespd[12 + 1 + 3] = {27392, 25856, 24384, 23040, 21696, 20480, 19328,
                                            18240, 17216, 16256, 15360, 14512, 13696,
                                            0x0100, 0x0802, 0x0A09};

static const int16_t vibsin[64] = {
    0x00,  0x18,  0x31,  0x4A,  0x61,  0x78,  0x8D,  0xA1,  0xB4,  0xC5,  0xD4,  0xE0,  0xEB,
    0xF4,  0xFA,  0xFD,  0xFF,  0xFD,  0xFA,  0xF4,  0xEB,  0xE0,  0xD4,  0xC5,  0xB4,  0xA1,
    0x8D,  0x78,  0x61,  0x4A,  0x31,  0x18,  0x00,  -0x18, -0x31, -0x4A, -0x61, -0x78, -0x8D,
    -0xA1, -0xB4, -0xC5, -0xD4, -0xE0, -0xEB, -0xF4, -0xFA, -0xFD, -0xFF, -0xFD, -0xFA, -0xF4,
    -0xEB, -0xE0, -0xD4, -0xC5, -0xB4, -0xA1, -0x8D, -0x78, -0x61, -0x4A, -0x31, -0x18};

static const int16_t vibramp[64] = {
    0,    -248, -240, -232, -224, -216, -208, -200, -192, -184, -176, -168, -160,
    -152, -144, -136, -128, -120, -112, -104, -96,  -88,  -80,  -72,  -64,  -56,
    -48,  -40,  -32,  -24,  -16,  -8,   0,    8,    16,   24,   32,   40,   48,
    56,   64,   72,   80,   88,   96,   104,  112,  120,  128,  136,  144,  152,
    160,  168,  176,  184,  192,  200,  208,  216,  224,  232,  240,  248};

/* (vibsqu: 0xff for the first half, then 0) */
#define VIBSQU(i) ((i) < 32 ? 0xff : 0)

/* ---- dig.c ---- */

static void dorow(void);
static void settempo(uint8_t bpm);
static void setspeed(uint8_t val);
static int16_t neworder(void);
static void docmd1(void);
static void docmd2(void);
static void donewnote(uint8_t channel, bool fromNoteDelayEfx);

static void setglobalvol(int8_t vol)
{
    song.globalvol = vol;
    if ((uint8_t)vol > 64)
        vol = 64;
    song.useglobalvol = (uint16_t)vol << 2; /* 0..256, for setvol() */
}

static void setmasterflags(void)
{
    song.masterflags = song.flags;
    song.fastvolslide = !!(song.masterflags & 64);
    if (song.masterflags & 16) { /* amiga limits */
        song.amigalimits = true;
        song.aspdmin = 453;
        song.aspdmax = 3424;
    } else {
        song.amigalimits = false;
        song.aspdmin = 64;
        song.aspdmax = 32767;
    }
}

static void checkheader(void)
{
    /* (the SB Pro's master volume: mixer.c's post table) */
    song.mastervol = song.mastermul & 127;
    if (song.mastervol < 16)
        song.mastervol = 16;

    settempo(song.inittempo != 0 ? song.inittempo : 125);
    setspeed(song.initspeed != 255 ? song.initspeed : 6);
    setglobalvol(song.globalvol0 != 255 ? song.globalvol0 : 64);
    if (song.flags != 255)
        setmasterflags();
    else
        song.masterflags = 0;
}

/* The volume the channel is mixed at: a stereo song's centred channels at half, as their
 * share of each side (the GUS's balance gives each side about half), where a mono song's
 * channels are all centred at full */
static void s_mixvol(zchn_t *ch)
{
    ch->m_mixvol = ch->m_side == MIX_M && song.stereomode ? ch->m_vol >> 1 : ch->m_vol;
}

static void s_set_side(zchn_t *ch);

void s3m_set_side(zchn_t *ch)
{
    s_set_side(ch);
    s_mixvol(ch);
}

static void s_set_side(zchn_t *ch)
{
    /* Three outputs (mixer.h): the left, the right and the centre, which is both.  GUS songs
     * pan as ST3 did with a GUS (st3play's gcmd_setstereo, and gcmd_update for S8x), rounded
     * to the nearest of the three; SB songs by the channel's side (L1-L8, R1-R8: st3play's
     * SB Pro mixer has them the other way round, as the SB Pro played them), with SAx. */
    if (!song.stereomode) {
        ch->m_side = MIX_M;
        return;
    }
    uint8_t left = ch->channelnum < 8;
    if (song.gus) {
        uint8_t pan = ch->apanpos >= 0xf0 ? ch->apanpos & 0x0f : (left ? 3 : 12);
        ch->m_side = pan <= 4 ? MIX_L : pan >= 11 ? MIX_R : MIX_M;
        return;
    }
    switch (ch->amixtype) {
    case 1:
    case 3:
        left = !left; /* swapped */
        /* fall through */
    case 0:
    case 2:
        ch->m_side = left ? MIX_L : MIX_R;
        break;
    default:
        ch->m_side = MIX_M; /* centred */
    }
}

static void shutupsounds(void)
{
    zchn_t *ch = song.ch;
    for (uint8_t i = 0; i < ACHANNELS; i++, ch++) {
        uint8_t *p = (uint8_t *)ch;
        for (uint8_t k = 0; k < sizeof(zchn_t); k++)
            p[k] = 0;
        ch->channelnum = i;
        ch->achannelused = 128;
        s3m_set_side(ch);
    }
    song.lastachannelused = 1;
}

static void initmodule(void)
{
    song.jmptoord = -1;
    song.musiccount = 0;
    song.patterndelay = 0;
    song.patloopstart = 0;
    song.patloopcount = 0;
    song.np_row = 0;
    song.np_pat = 0;
    song.startrow = 0;
    song.breakpat = 0;
    shutupsounds();
    song.KxyLxxVolslideType = 0;
}

static void loadheaderpans(void)
{
    zchn_t *ch = song.ch;
    for (uint8_t i = 0; i < 32; i++, ch++) {
        if (song.defaultpan[i] & 32)
            ch->apanpos = 0xf0 | (song.defaultpan[i] & 0x0f);
        s3m_set_side(ch);
    }
}

static uint16_t stnote2herz(uint8_t note)
{
    if (note == 254)
        return 0; /* 0 hertz/keyoff */
    uint16_t noteVal = notespd[note & 0x0f];
    uint8_t shiftVal = octavediv[note >> 4];
    if (shiftVal > 0)
        noteVal >>= shiftVal & 0x1f;
    return noteVal;
}

static uint16_t roundspd(zchn_t *ch, uint16_t spd) /* for Gxx with semitone slides */
{
    uint32_t newspd = umul16(spd, ch->ac2spd);
    if ((newspd >> 16) >= C2FREQ)
        return spd; /* (division overflow) */
    g_udiv_rem = 0;
    newspd = udiv32(newspd, C2FREQ);

    /* find the octave */
    int8_t octa = 0;
    uint16_t lastspd = ((uint16_t)notespd[12] + (uint16_t)notespd[11]) >> 1;
    while (lastspd >= newspd) {
        octa++;
        lastspd >>= 1;
    }

    /* find the note */
    int8_t newnote = 0;
    int16_t notemin = 32767;
    for (int8_t i = 0; i < 11; i++) {
        int16_t note = notespd[i];
        if (octa > 0)
            note >>= octa;
        note -= (int16_t)newspd;
        if (note < 0)
            note = -note;
        if (note < notemin) {
            notemin = note;
            newnote = i;
        }
    }

    /* the speed of the new note */
    newspd = umul16(stnote2herz((uint8_t)((octa << 4) | (newnote & 0x0f))), C2FREQ);
    if ((newspd >> 16) >= ch->ac2spd)
        return spd;
    g_udiv_rem = 0;
    newspd = udiv32(newspd, ch->ac2spd);
    return (uint16_t)newspd;
}

static uint16_t scalec2spd(zchn_t *ch, uint16_t spd)
{
    if (ch->ac2spd == C2FREQ) /* (most samples: spd * C2FREQ / C2FREQ) */
        return spd > 32767 ? 32767 : spd;
    uint32_t tmpspd = umul16(spd, C2FREQ);
    if ((tmpspd >> 16) >= ch->ac2spd)
        return 32767; /* (division overflow) */
    g_udiv_rem = 0;
    tmpspd = udiv32(tmpspd, ch->ac2spd);
    if (tmpspd > 32767)
        tmpspd = 32767;
    return (uint16_t)tmpspd;
}

void setspd(zchn_t *ch)
{
    ch->achannelused |= 128;

    bool amigalimits = !!(song.masterflags & 16);
    if (amigalimits) {
        if ((uint16_t)ch->aorgspd > (uint16_t)song.aspdmax)
            ch->aorgspd = song.aspdmax;
        if (ch->aorgspd < song.aspdmin)
            ch->aorgspd = song.aspdmin;
    }

    int16_t tmpspd = ch->aspd;
    if ((uint16_t)tmpspd > (uint16_t)song.aspdmax) {
        tmpspd = song.aspdmax;
        if (amigalimits)
            ch->aspd = tmpspd;
    }
    if (tmpspd == 0) {
        ch->m_stepi = 0;
        ch->m_stepf = 0;
        return;
    }
    if (tmpspd < song.aspdmin) {
        tmpspd = song.aspdmin;
        if (amigalimits)
            ch->aspd = tmpspd;
    }

    /* m_speed = (14317056 / tmpspd) / s3m_rate, 16.16 (st3play's sum, for our rate) */
    mix_set_step(ch, (uint16_t)tmpspd);
}

void setvol(zchn_t *ch)
{
    ch->achannelused |= 128;
    ch->m_vol = (uint8_t)(((uint8_t)ch->avol * song.useglobalvol) >> 8);
    s_mixvol(ch);
}

/* ---- digamg.c ---- */

static void doamiga(zchn_t *ch)
{
    /* instrument */
    if (ch->ins > 0) {
        ch->astartoffset = 0;
        if (ch->ins < MAX_INSTRUMENTS) { /* (st3play's safety check: so instrument 99 too) */
            ch->lastins = ch->ins;
            const s3m_ins_t *ins = &song.ins[ch->ins - 1];
            if (ins->type != 0) {
                if (ins->type == 1) { /* a sample */
                    ch->ac2spd = ins->c2spd;
                    ch->avol = CLAMP((int8_t)ins->vol, 0, 63);
                    ch->aorgvol = ch->avol;
                    setvol(ch);
                    ch->m_ins = ch->ins;
                    ch->m_lin = ins->lin;

                    if ((ins->flags & 1) && ins->lend != 0) { /* a loop (unrolled if under
                                                                * 500 bytes: s3m_load.c) */
                        ch->m_loop = ins->lbeg;
                        ch->m_end = ins->mend;
                    } else { /* no loop */
                        ch->m_end = ins->length + 32; /* (the GUS's fade out, ST3 has for both) */
                        ch->m_loop = 65535;
                    }
                } else { /* not a sample */
                    ch->lastins = 0;
                }
            }
        }
    }

    /* only with an instrument on the channel */
    if (ch->lastins == 0)
        return;

    if (ch->cmd == 'O' - 64) {
        if (ch->info == 0)
            ch->astartoffset = ch->astartoffset00;
        else
            ch->astartoffset00 = ch->astartoffset = (uint16_t)ch->info << 8;
    }

    /* note */
    if (ch->note != 255) {
        if (ch->note == 254) { /* ^^: end the sample */
            ch->m_pos = 1;
            ch->m_poslow = 0;
            ch->aspd = 0;
            setspd(ch);
            ch->avol = 0;
            setvol(ch);
            ch->m_end = 0;
            ch->m_loop = 65535;
            ch->asldspd = (int16_t)65535; /* (an ST3 label typo) */
        } else {
            /* restart the sample */
            if (ch->cmd != 'G' - 64 && ch->cmd != 'L' - 64) {
                ch->m_pos = ch->astartoffset;
                ch->m_poslow = 0;
            }

            /* the note's speed */
            ch->lastnote = ch->note;
            int16_t newspd = (int16_t)scalec2spd(ch, stnote2herz(ch->note));
            if (ch->aorgspd == 0 || (ch->cmd != 'G' - 64 && ch->cmd != 'L' - 64)) {
                ch->aspd = newspd;
                setspd(ch);
                ch->avibcnt = 0;
                ch->aorgspd = newspd; /* (the speed before vibrato etc.) */
            }
            ch->asldspd = newspd; /* the tone slide's (G/L) destination */
        }
    }

    /* volume */
    if (ch->vol != 255) {
        ch->avol = (int8_t)ch->vol;
        setvol(ch);
        ch->aorgvol = (int8_t)ch->vol;
    }
}

/* ---- digread.c ---- */

static void dorow(void)
{
    if (song.np_pat == 255) /* (no patterns in the song) */
        return;

    song.patmusicrand = (uint16_t)((((uint32_t)song.patmusicrand * 0xCDEF) >> 16) + 0x1727);

    if (song.musiccount == 0) {
        if (song.patterndelay > 0) {
            song.np_row--;
            docmd1();
            song.patterndelay--;
        } else {
            extern void donotes(void);
            donotes(); /* new notes */
            docmd1();  /* (also 0volcut) */
        }
    } else {
        docmd2(); /* effects only */
    }

    song.musiccount++;
    if (song.musiccount >= song.musicmax) {
        /* the next row */
        song.np_row++;
        if (song.jumptorow != -1) {
            song.np_row = song.jumptorow;
            song.jumptorow = -1;
        }
        if (song.np_row >= 64 || (song.patloopcount == 0 && song.breakpat > 0)) {
            /* the next pattern */
            if (song.breakpat == 255) {
                song.breakpat = 0;
                return;
            }
            song.breakpat = 0;
            if (song.jmptoord != -1) {
                song.np_ord = song.jmptoord;
                song.jmptoord = -1;
            }
            song.np_row = neworder(); /* (after a break, the break's row) */
        }
        song.musiccount = 0;
    }
}

void s3m_tick(void)
{
    dorow();
    /* (st3play's updateregs: what's left of it without the GUS and the AdLib) */
    zchn_t *ch = song.ch;
    for (uint8_t i = 0; i < ACHANNELS; i++, ch++)
        ch->achannelused &= 127;
}

static int16_t neworder(void)
{
    uint8_t patt;
    uint16_t numSep = 0;
    while (true) {
        song.np_ord++;
        patt = song.order[song.np_ord - 1];
        if (patt == 254) {
            /* (st3play's guard: an order list of separators only) */
            if (++numSep >= song.ordnum) {
                song.ended = true;
                return 0;
            }
            continue;
        }
        if (patt == 255) { /* restart the song */
            song.np_ord = 0;
            song.ended = true;
            if (song.order[0] == 255)
                return 0;
            continue;
        }
        break;
    }
    song.np_pat = patt;
    song.np_patoff = -1; /* (seek again) */
    song.np_row = song.startrow;
    song.startrow = 0;
    song.patmusicrand = 0;
    song.patloopstart = -1;
    song.jumptorow = -1;
    return song.np_row;
}

static void seekpat(void)
{
    /* find np_row in the pattern */
    if (song.np_patoff != -1)
        return;
    if (np_patseg != NULL) {
        int16_t j = 0;
        int16_t i = song.np_row;
        while (i > 0) {
            uint8_t dat = np_patseg[j++];
            if (dat == 0) {
                i--;
            } else {
                if (dat & 0x20)
                    j += 2;
                if (dat & 0x40)
                    j += 1;
                if (dat & 0x80)
                    j += 2;
            }
        }
        song.np_patoff = j;
    }
}

static uint8_t getnote1(void) /* (for the sample channels' notes) */
{
    uint8_t dat, channel;

    if (np_patseg == NULL)
        return 255;
    if (song.np_pat >= song.patnum) /* (st3play's guard) */
        return 255;

    int16_t i = song.np_patoff;
    while (true) {
        dat = np_patseg[i++];
        if (dat == 0) {
            song.np_patoff = i;
            return 255;
        }
        uint8_t tmpChannel = song.channel[dat & 0x1f];
        if (!(tmpChannel & 128) && tmpChannel < ACHANNELS) { /* (the channel is on) */
            channel = tmpChannel;
            break;
        }
        /* a channel off: skipped */
        if (dat & 32)
            i += 2;
        if (dat & 64)
            i += 1;
        if (dat & 128)
            i += 2;
    }

    zchn_t *ch = &song.ch[channel];
    if (dat & 32) { /* note and instrument */
        ch->note = np_patseg[i++];
        ch->ins = np_patseg[i++];
        if (ch->note != 255)
            ch->lastnote = ch->note;
        if (ch->ins > 0)
            ch->lastins = ch->ins;
    }
    if (dat & 64) /* volume */
        ch->vol = np_patseg[i++];
    if (dat & 128) { /* command and info */
        ch->cmd = np_patseg[i++];
        ch->info = np_patseg[i++];
    }
    song.np_patoff = i;
    return channel;
}

static void clearnotes(void)
{
    zchn_t *ch = song.ch;
    for (uint8_t i = 0; i < ACHANNELS; i++, ch++) {
        ch->note = 255;
        ch->vol = 255;
        ch->ins = 0;
        ch->cmd = 0;
        ch->info = 0;
    }
}

void donotes(void)
{
    clearnotes();
    np_patseg = song.np_pat < MAX_PATTERNS && song.patlin[song.np_pat]
                    ? far_map(song.patlin[song.np_pat])
                    : NULL;
    seekpat();
    while (true) {
        uint8_t channel = getnote1();
        if (channel == 255)
            break; /* the end of the row */
        donewnote(channel, false);
    }
}

static void donewnote(uint8_t channel, bool fromNoteDelayEfx)
{
    zchn_t *ch = &song.ch[channel];

    if (fromNoteDelayEfx) {
        ch->achannelused = 1 | 128;
    } else {
        if ((int8_t)ch->channelnum > song.lastachannelused)
            song.lastachannelused = (int8_t)(ch->channelnum + 1);
        ch->achannelused = 1;
        if (ch->cmd == 'S' - 64 && (ch->info & 0xf0) == 0xd0)
            return; /* a note delay: nothing yet */
    }

    if (ch->ins > 101) /* (101: ST3's instrument library) */
        ch->ins = 0;
    if (ch->vol != 255 && ch->vol > 63) /* the volume column */
        ch->vol = 63;
    if (ch->channelnum < PCM_CHANNELS)
        doamiga(ch);
    /* (the AdLib's channels: not played) */
}

/* ---- digcmd.c ---- */

typedef void (*effect_routine)(zchn_t *ch);

static void s_ret(zchn_t *ch);
static void s_setgliss(zchn_t *ch);
static void s_setfinetune(zchn_t *ch);
static void s_setvibwave(zchn_t *ch);
static void s_settrewave(zchn_t *ch);
static void s_setpanpos(zchn_t *ch);
static void s_stereocntr(zchn_t *ch);
static void s_patloop(zchn_t *ch);
static void s_notecut(zchn_t *ch);
static void s_notecutb(zchn_t *ch);
static void s_notedelay(zchn_t *ch);
static void s_notedelayb(zchn_t *ch);
static void s_patterdelay(zchn_t *ch);
static void s_setspeed(zchn_t *ch);
static void s_jmpto(zchn_t *ch);
static void s_break(zchn_t *ch);
static void s_volslide(zchn_t *ch);
static void s_slidedown(zchn_t *ch);
static void s_slideup(zchn_t *ch);
static void s_toneslide(zchn_t *ch);
static void s_vibrato(zchn_t *ch);
static void s_tremor(zchn_t *ch);
static void s_arp(zchn_t *ch);
static void s_vibvol(zchn_t *ch);
static void s_tonevol(zchn_t *ch);
static void s_retrig(zchn_t *ch);
static void s_tremolo(zchn_t *ch);
static void s_scommand1(zchn_t *ch);
static void s_scommand2(zchn_t *ch);
static void s_settempo(zchn_t *ch);
static void s_finevibrato(zchn_t *ch);
static void s_setgvol(zchn_t *ch);

/* S commands at a row's first tick (S0x, the filter, not done: see the top) */
static const effect_routine ssoncejmp[16] = {
    s_ret,        s_setgliss,   s_setfinetune, s_setvibwave, s_settrewave, s_ret,
    s_ret,        s_ret,        s_setpanpos,   s_ret,        s_stereocntr, s_patloop,
    s_notecut,    s_notedelay,  s_patterdelay, s_ret};

/* S commands at the other ticks */
static const effect_routine ssotherjmp[16] = {
    s_ret, s_ret, s_ret, s_ret, s_ret, s_ret, s_ret,        s_ret,
    s_ret, s_ret, s_ret, s_ret, s_notecutb, s_notedelayb, s_ret, s_ret};

/* commands at a row's first tick (Oxx: in doamiga) */
static const effect_routine soncejmp[27] = {
    s_ret,      s_setspeed, s_jmpto, s_break, s_volslide, s_slidedown, s_slideup,
    s_ret,      s_ret,      s_tremor, s_arp,  s_ret,      s_ret,       s_ret,
    s_ret,      s_ret,      s_ret,    s_retrig, s_ret,    s_scommand1, s_settempo,
    s_ret,      s_ret,      s_ret,    s_ret,  s_ret,      s_ret};

/* commands at the other ticks */
static const effect_routine sotherjmp[27] = {
    s_ret,      s_ret,      s_ret,     s_ret,         s_volslide, s_slidedown, s_slideup,
    s_toneslide, s_vibrato, s_tremor,  s_arp,         s_vibvol,   s_tonevol,   s_ret,
    s_ret,      s_ret,      s_ret,     s_retrig,      s_tremolo,  s_scommand2, s_ret,
    s_finevibrato, s_setgvol, s_ret,   s_ret,         s_ret,      s_ret};

static void s_ret(zchn_t *ch)
{
    (void)ch;
}

static void docmd1(void) /* commands done once (and 0vol cutting): tick 0 */
{
    uint8_t oldKxyLxxVolslideType = song.KxyLxxVolslideType;

    zchn_t *ch = song.ch;
    for (int8_t i = 0; i <= song.lastachannelused && i < ACHANNELS; i++, ch++) {
        if (ch->achannelused == 0)
            continue;

        if (song.masterflags & 8) { /* the "vol0 optimization" flag */
            if (ch->cmd != 0 || ch->avol != 0 || ch->vol != 255 || ch->ins != 0 || ch->note != 255) {
                ch->a0volcut = 3;
            } else {
                ch->a0volcut--;
                if (ch->a0volcut == 0) { /* shut the channel down */
                    ch->m_end = 0;
                    ch->m_pos = 65535;
                    ch->achannelused = 0;
                    continue;
                }
            }
        }

        if (ch->info > 0)
            ch->alastnfo = ch->info;

        if (ch->cmd > 0) {
            ch->achannelused |= 0x80;
            if (ch->cmd == 'D' - 64) {
                /* fix trigger D */
                ch->atrigcnt = 0;
                /* fix the speed if a tone slide hasn't finished */
                if (ch->aspd != ch->aorgspd) {
                    ch->aspd = ch->aorgspd;
                    setspd(ch);
                }
            } else {
                if (ch->cmd != 'I' - 64) {
                    ch->atremor = 0;
                    ch->atreon = true;
                }
                if (ch->cmd != 'H' - 64 && ch->cmd != 'U' - 64 && ch->cmd != 'K' - 64 &&
                    ch->cmd != 'R' - 64)
                    ch->avibcnt |= 128;
            }
            if (ch->cmd < 27) {
                song.KxyLxxVolslideType = 0;
                soncejmp[ch->cmd](ch);
            }
        } else {
            /* fix trigger 0 */
            ch->atrigcnt = 0;
            /* fix the speed if a tone slide hasn't finished */
            if (ch->aspd != ch->aorgspd) {
                ch->aspd = ch->aorgspd;
                setspd(ch);
            }
            if (!song.amigalimits && ch->cmd < 27) {
                song.KxyLxxVolslideType = 0;
                soncejmp[ch->cmd](ch);
            }
        }
    }

    song.KxyLxxVolslideType = oldKxyLxxVolslideType;
}

static void docmd2(void) /* commands done when not a new row: ticks > 0 */
{
    uint8_t oldKxyLxxVolslideType = song.KxyLxxVolslideType;

    zchn_t *ch = song.ch;
    for (int8_t i = 0; i <= song.lastachannelused && i < ACHANNELS; i++, ch++) {
        if (ch->achannelused != 0 && ch->cmd > 0) {
            ch->achannelused |= 0x80;
            if (ch->cmd < 27) {
                song.KxyLxxVolslideType = 0;
                sotherjmp[ch->cmd](ch);
            }
        }
    }

    song.KxyLxxVolslideType = oldKxyLxxVolslideType;
}

static void s_settempo(zchn_t *ch)
{
    if (!song.musiccount)
        settempo(ch->info);
}

static void settempo(uint8_t bpm)
{
    if (!song.gus && bpm <= 0x20)
        return; /* (ST3 with an SB: Txx <= 0x20 does nothing) */
    song.tempo = bpm;
    mix_set_tempo(bpm);
}

static void setspeed(uint8_t val)
{
    if (val > 0)
        song.musicmax = val;
}

static void s_setspeed(zchn_t *ch) /* A */
{
    setspeed(ch->info);
}

static void s_jmpto(zchn_t *ch) /* B */
{
    if (ch->info == 0xff) {
        song.breakpat = 255;
    } else {
        song.breakpat = 1;
        song.jmptoord = ch->info;
    }
}

static void s_break(zchn_t *ch) /* C */
{
    uint8_t hi = ch->info >> 4;
    uint8_t lo = ch->info & 0x0f;
    if (hi <= 9 && lo <= 9) {
        song.startrow = hi * 10 + lo;
        song.breakpat = 1;
    }
}

static void s_slideup(zchn_t *ch) /* F */
{
    if (ch->aorgspd == 0)
        return;
    GET_LAST_NFO
    if (song.musiccount > 0) {
        if (ch->info >= 0xe0)
            return; /* no fine slides here */
        ch->aspd -= (int16_t)ch->info << 2;
        if (ch->aspd < 0)
            ch->aspd = 0;
    } else {
        if (ch->info <= 0xe0)
            return; /* only fine slides here */
        if (ch->info <= 0xf0)
            ch->aspd -= ch->info & 0x0f;
        else
            ch->aspd -= (ch->info & 0x0f) << 2;
        if (ch->aspd < 0)
            ch->aspd = 0;
    }
    ch->aorgspd = ch->aspd;
    setspd(ch);
}

static void s_slidedown(zchn_t *ch) /* E */
{
    if (ch->aorgspd == 0)
        return;
    GET_LAST_NFO
    if (song.musiccount > 0) {
        if (ch->info >= 0xe0)
            return; /* no fine slides here */
        ch->aspd += (int16_t)ch->info << 2;
    } else {
        if (ch->info <= 0xe0)
            return; /* only fine slides here */
        if (ch->info <= 0xf0)
            ch->aspd += ch->info & 0x0f;
        else
            ch->aspd += (ch->info & 0x0f) << 2;
    }
    if ((uint16_t)ch->aspd > 32767)
        ch->aspd = 32767;
    ch->aorgspd = ch->aspd;
    setspd(ch);
}

static void s_vibvol(zchn_t *ch) /* K */
{
    song.KxyLxxVolslideType = 2;
    s_volslide(ch);
}

static void s_tonevol(zchn_t *ch) /* L */
{
    song.KxyLxxVolslideType = 1;
    s_volslide(ch);
}

static void s_volslide(zchn_t *ch) /* D */
{
    GET_LAST_NFO
    uint8_t infohi = ch->info >> 4;
    uint8_t infolo = ch->info & 0x0f;

    if (infolo == 0x0f) {
        if (infohi == 0)
            ch->avol -= infolo;
        else if (song.musiccount == 0)
            ch->avol += infohi;
    } else if (infohi == 0x0f) {
        if (infolo == 0)
            ch->avol += infohi;
        else if (song.musiccount == 0)
            ch->avol -= infolo;
    } else if (song.fastvolslide || song.musiccount > 0) {
        if (infolo == 0)
            ch->avol += infohi;
        else
            ch->avol -= infolo;
    } else {
        return; /* an illegal slide */
    }

    ch->avol = CLAMP(ch->avol, 0, 63);
    setvol(ch);

    if (song.KxyLxxVolslideType == 1)
        s_toneslide(ch);
    else if (song.KxyLxxVolslideType == 2)
        s_vibrato(ch);
}

static void s_toneslide(zchn_t *ch) /* G */
{
    uint8_t toneinfo;

    if (song.KxyLxxVolslideType == 1) { /* from Lxy (tone slide and volume slide) */
        toneinfo = ch->alasteff1;
    } else {
        if (ch->aorgspd == 0) {
            if (ch->asldspd == 0)
                return;
            ch->aorgspd = ch->asldspd;
            ch->aspd = ch->asldspd;
        }
        if (ch->info == 0)
            ch->info = ch->alasteff1;
        else
            ch->alasteff1 = ch->info;
        toneinfo = ch->info;
    }

    if (ch->aorgspd != ch->asldspd) {
        if (ch->aorgspd < ch->asldspd) {
            ch->aorgspd += (int16_t)toneinfo << 2;
            if ((uint16_t)ch->aorgspd > (uint16_t)ch->asldspd)
                ch->aorgspd = ch->asldspd;
        } else {
            ch->aorgspd -= (int16_t)toneinfo << 2;
            if (ch->aorgspd < ch->asldspd)
                ch->aorgspd = ch->asldspd;
        }
        if (ch->aglis)
            ch->aspd = (int16_t)roundspd(ch, (uint16_t)ch->aorgspd);
        else
            ch->aspd = ch->aorgspd;
        setspd(ch);
    }
}

/* The vibrato and tremolo waveforms (type: 0 sine, 1 ramp, 2 square, 3 random; +4 not reset
 * by a new note), at *cnt, which the random one moves on. */
static int16_t s_wave(uint8_t type, int16_t *cnt)
{
    int16_t c = *cnt;
    if (type & 4)
        c &= 0x7f;
    else if (c & 0x80)
        c = 0;
    int16_t dat;
    switch (type & 3) {
    case 1:
        dat = vibramp[c >> 1];
        break;
    case 2:
        dat = VIBSQU(c >> 1);
        break;
    case 3:
        dat = vibsin[c >> 1];
        c += song.patmusicrand & 0x1e;
        break;
    default:
        dat = vibsin[c >> 1];
    }
    *cnt = c;
    return dat;
}

static void s_vibrato(zchn_t *ch) /* H */
{
    uint8_t vibinfo;

    if (song.KxyLxxVolslideType == 2) { /* from Kxy (vibrato and volume slide) */
        vibinfo = ch->alasteff;
    } else {
        if (ch->info == 0)
            ch->info = ch->alasteff;
        if ((ch->info & 0xf0) == 0)
            ch->info = (ch->alasteff & 0xf0) | (ch->info & 0x0f);
        vibinfo = ch->alasteff = ch->info;
    }

    if (ch->aorgspd == 0)
        return;

    int16_t cnt = ch->avibcnt;
    int16_t dat = s_wave((ch->avibtretype & 0x0e) >> 1, &cnt);
    if (song.oldstvib)
        ch->aspd = ch->aorgspd + ((int16_t)(dat * (vibinfo & 0x0f)) >> 4);
    else
        ch->aspd = ch->aorgspd + ((int16_t)(dat * (vibinfo & 0x0f)) >> 5);
    setspd(ch);
    ch->avibcnt = (cnt + ((vibinfo >> 4) << 1)) & 126;
}

static void s_finevibrato(zchn_t *ch) /* U */
{
    if (ch->info == 0)
        ch->info = ch->alasteff;
    if ((ch->info & 0xf0) == 0)
        ch->info = (ch->alasteff & 0xf0) | (ch->info & 0x0f);
    ch->alasteff = ch->info;

    if (ch->aorgspd == 0)
        return;

    int16_t cnt = ch->avibcnt;
    int16_t dat = s_wave((ch->avibtretype & 0x0e) >> 1, &cnt);
    if (song.oldstvib)
        ch->aspd = ch->aorgspd + ((int16_t)(dat * (ch->info & 0x0f)) >> 6);
    else
        ch->aspd = ch->aorgspd + ((int16_t)(dat * (ch->info & 0x0f)) >> 7);
    setspd(ch);
    ch->avibcnt = (cnt + ((ch->info >> 4) << 1)) & 126;
}

static void s_tremolo(zchn_t *ch) /* R */
{
    GET_LAST_NFO
    if ((ch->info & 0xf0) == 0)
        ch->info = (ch->alastnfo & 0xf0) | (ch->info & 0x0f);
    ch->alastnfo = ch->info;

    if (ch->aorgvol <= 0)
        return;

    int16_t cnt = ch->avibcnt;
    int16_t dat = s_wave(ch->avibtretype >> 5, &cnt);
    dat = ch->aorgvol + (int8_t)((dat * (ch->info & 0x0f)) >> 7);
    dat = CLAMP(dat, 0, 63);
    ch->avol = (int8_t)dat;
    setvol(ch);
    ch->avibcnt = (cnt + ((ch->info & 0xf0) >> 3)) & 126;
}

static void s_tremor(zchn_t *ch) /* I */
{
    GET_LAST_NFO
    if (ch->atremor > 0) {
        ch->atremor--;
        return;
    }
    if (ch->atreon) { /* off */
        ch->atreon = false;
        ch->avol = 0;
        setvol(ch);
        ch->atremor = ch->info & 0x0f;
    } else { /* on */
        ch->atreon = true;
        ch->avol = ch->aorgvol;
        setvol(ch);
        ch->atremor = ch->info >> 4;
    }
}

static void s_arp(zchn_t *ch) /* J */
{
    GET_LAST_NFO
    uint8_t tick = song.musiccount % 3;
    int8_t noteadd = 0;
    if (tick == 1)
        noteadd = ch->info >> 4;
    else if (tick == 2)
        noteadd = ch->info & 0x0f;

    /* (an octave's overflow) */
    int8_t octa = (int8_t)(ch->lastnote & 0xf0);
    int8_t note = (int8_t)((ch->lastnote & 0x0f) + noteadd);
    while (note >= 12) {
        note -= 12;
        octa += 16;
    }
    ch->aspd = (int16_t)scalec2spd(ch, stnote2herz((uint8_t)(octa | note)));
    setspd(ch);
}

static void s_retrig(zchn_t *ch) /* Q */
{
    GET_LAST_NFO
    uint8_t infohi = ch->info >> 4;
    if ((ch->info & 0x0f) == 0 || (ch->info & 0x0f) > ch->atrigcnt) {
        ch->atrigcnt++;
        return;
    }
    ch->atrigcnt = 0;
    ch->m_pos = 0;
    if (retrigvoladd[infohi + 16] == 0)
        ch->avol += retrigvoladd[infohi];
    else
        ch->avol = (int8_t)(((int16_t)ch->avol * retrigvoladd[infohi + 16]) >> 4);
    ch->avol = CLAMP((int8_t)ch->avol, 0, 63);
    setvol(ch);
    ch->atrigcnt++;
}

static void s_scommand1(zchn_t *ch) /* S, tick 0 */
{
    GET_LAST_NFO
    ssoncejmp[ch->info >> 4](ch);
}

static void s_scommand2(zchn_t *ch) /* S, ticks > 0 */
{
    GET_LAST_NFO
    ssotherjmp[ch->info >> 4](ch);
}

static void s_patterdelay(zchn_t *ch) /* SEx */
{
    if (song.patterndelay == 0)
        song.patterndelay = ch->info & 0x0f;
}

static void s_notecut(zchn_t *ch) /* SCx */
{
    ch->anotecutcnt = ch->info & 0x0f;
}

static void s_notecutb(zchn_t *ch)
{
    if (ch->anotecutcnt > 0) {
        ch->anotecutcnt--;
        if (ch->anotecutcnt == 0) { /* the voice stops (pitch effects can bring it back) */
            ch->m_stepi = 0;
            ch->m_stepf = 0;
        }
    }
}

static void s_notedelay(zchn_t *ch) /* SDx */
{
    ch->anotedelaycnt = ch->info & 0x0f;
}

static void s_notedelayb(zchn_t *ch)
{
    if (ch->anotedelaycnt > 0) {
        ch->anotedelaycnt--;
        if (ch->anotedelaycnt == 0)
            donewnote(ch->channelnum, true);
    }
}

static void s_setgvol(zchn_t *ch) /* V */
{
    if (ch->info <= 64)
        setglobalvol((int8_t)ch->info);
}

static void s_setfinetune(zchn_t *ch) /* S2x: ST3.21 sets the c2spd but not the speed */
{
    ch->ac2spd = xfinetune_amiga[ch->info & 0x0f];
}

static void s_setvibwave(zchn_t *ch) /* S3x */
{
    ch->avibtretype = (ch->avibtretype & 0xf0) | ((ch->info << 1) & 0x0f);
}

static void s_settrewave(zchn_t *ch) /* S4x */
{
    ch->avibtretype = ((ch->info << 5) & 0xf0) | (ch->avibtretype & 0x0f);
}

static void s_stereocntr(zchn_t *ch) /* SAx: the SB Pro's sides (st3play: SA0 normal, SA1
                                      * swapped, SA4-SA7 centred) */
{
    if ((ch->info & 0x0f) <= 7) {
        ch->amixtype = ch->info & 0x0f;
        s3m_set_side(ch);
    }
}

static void s_patloop(zchn_t *ch) /* SBx */
{
    if ((ch->info & 0x0f) == 0) {
        song.patloopstart = song.np_row;
        return;
    }
    if (song.patloopcount == 0) {
        song.patloopcount = (ch->info & 0x0f) + 1;
        if (song.patloopstart == -1)
            song.patloopstart = 0; /* (the default loop start) */
    }
    if (song.patloopcount > 1) {
        song.patloopcount--;
        song.jumptorow = song.patloopstart;
        song.np_patoff = -1; /* (seek again) */
    } else {
        song.patloopcount = 0;
        song.patloopstart = song.np_row + 1;
    }
}

static void s_setgliss(zchn_t *ch) /* S1x */
{
    ch->aglis = ch->info & 0x0f;
}

static void s_setpanpos(zchn_t *ch) /* S8x */
{
    ch->apanpos = 0xf0 | (ch->info & 0x0f);
    s3m_set_side(ch);
}

/* ---- starting ---- */

void s3m_play(uint16_t rate)
{
    s3m_rate = rate;
    song.stereomode = !!(song.mastermul & 128);
    song.oldstvib = !!(song.flags & 1);
    song.ended = false;
    checkheader();
    initmodule();
    loadheaderpans();
    song.np_patoff = -1;
    song.np_ord = 0;
    neworder();
    song.musiccount = 0;
}

void s3m_goto_order(int16_t order)
{
    if (order < 0)
        order = 0;
    if (order >= (int16_t)song.ordnum)
        return;
    song.startrow = 0;
    song.np_ord = order;
    song.breakpat = 1;
    song.musiccount = song.musicmax; /* (st3play's zgotosong) */
}
