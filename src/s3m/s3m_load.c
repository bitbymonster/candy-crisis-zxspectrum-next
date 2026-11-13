/* Loading an S3M (s3m_load.h): st3play's load.c and its checkins, with the patterns and
 * samples copied to far memory as they are read.
 *
 * Far memory, from FAR_BASE: the patterns' packed rows (each within the 16K that far_map
 * maps from its start), then the samples, 8-bit unsigned, each followed by SAMPLE_PAD bytes:
 * a looped sample's loop repeated from its end (as ST3 repeats 512 bytes of it), or the
 * fade to silence ST3 gives the end of an unlooped one, then silence.  So the data after a
 * loop's end is not kept: nothing plays it.  16-bit and stereo samples (not ST3's, but other
 * trackers save them) keep their high bytes and left channel.
 *
 * On the Next this is in the overlay (next_mem.h), called through next_main.c. */
#include "s3m_load.h"

#include <string.h>

#include "far.h"
#include "io.h"
#include "s3m.h"

#ifdef __Z88DK_ZXNEXT__
/* (candycrisis: in the loader's page at 0x6000, ../next_mem.h; far memory by the 8K at 0xe000) */
#pragma codeseg PAGE_49
#include "next_mem.h"
#define FAR(lin) far_map7(lin)
#define FAR_ROOM(lin) (0x2000 - ((uint16_t)(lin)&0x1fff))
/* (in SCRATCH, not main memory's BSS) */
#define s_buf ((uint8_t *)SCRATCH_ADDR)
#define s_insoff ((uint16_t *)(SCRATCH_ADDR + 0x100))
#define s_patoff ((uint16_t *)(SCRATCH_ADDR + 0x200))
#define s_guspos ((uint16_t *)(SCRATCH_ADDR + 0x300))
#define s_memseg ((uint32_t *)(SCRATCH_ADDR + 0x400))
typedef char s_fits[0x400 + MAX_INSTRUMENTS * 4 <= SCRATCH_SIZE ? 1 : -1];
#else
#define FAR(lin) far_map(lin)
#define FAR_ROOM(lin) 0x2000
static uint8_t s_buf[256];
static uint16_t s_insoff[MAX_INSTRUMENTS], s_patoff[MAX_PATTERNS];
static uint16_t s_guspos[MAX_INSTRUMENTS];
static uint32_t s_memseg[MAX_INSTRUMENTS];
#endif

uint32_t g_song_bytes;

#define RD16(p) ((uint16_t)((p)[0] | (uint16_t)(p)[1] << 8))
#define RD32(p) ((uint32_t)RD16(p) | (uint32_t)RD16((p) + 2) << 16)

static uint32_t s_lin; /* the next free far byte */
/* (candycrisis: a file prepared by tools/s3m_prep.py, "CC" at 0x36: its samples 8-bit unsigned,
 * cut at their loops' ends, their headers checked; song.used at 0x38) */
static bool s_prep;

/* n bytes from the file to far memory at s_lin */
static bool s_read_far(uint32_t n)
{
    while (n) {
        uint16_t k = n > 4096 ? 4096 : (uint16_t)n;
        if (k > FAR_ROOM(s_lin))
            k = FAR_ROOM(s_lin);
        if (io_read(FAR(s_lin), k) != k)
            return false;
        s_lin += k;
        n -= k;
    }
    return true;
}

/* n bytes between far memory and buf (put: to far memory) */
static void s_far_copy(uint32_t lin, uint8_t *buf, uint16_t n, bool put)
{
    while (n) {
        uint16_t k = n < FAR_ROOM(lin) ? n : FAR_ROOM(lin);
        if (put)
            memcpy(FAR(lin), buf, k);
        else
            memcpy(buf, FAR(lin), k);
        lin += k;
        buf += k;
        n -= k;
    }
}
#define s_far_get(lin, dst, n) s_far_copy(lin, dst, n, false)
#define s_far_put(lin, src, n) s_far_copy(lin, (uint8_t *)(src), n, true)

/* The sample channels with notes in the pattern at lin, to song.used */
static void s_scan_pattern(uint32_t lin)
{
    const uint8_t *p = FAR(lin);
    uint16_t room = FAR_ROOM(lin);
    uint8_t rows = 0, skip = 0;
    while (rows < 64) {
        if (!room) {
            p = FAR(lin);
            room = FAR_ROOM(lin);
        }
        uint8_t dat = *p++;
        room--;
        lin++;
        if (skip) {
            skip--;
            continue;
        }
        if (!dat) {
            rows++;
            continue;
        }
        uint8_t ch = song.channel[dat & 0x1f];
        if ((dat & 0x20) && ch < PCM_CHANNELS)
            song.used |= (uint16_t)1 << ch;
        skip = (dat & 0x20 ? 2 : 0) + (dat & 0x40 ? 1 : 0) + (dat & 0x80 ? 2 : 0);
    }
}

/* The sample's data from the file, at s_lin, as 8-bit unsigned */
static const char *s_read_sample(s3m_ins_t *ins, uint32_t offs, uint32_t file_size)
{
    bool bits16 = ins->flags & 4;
    uint32_t bytes = (uint32_t)ins->length << (bits16 ? 1 : 0);
    /* (st3play: clamp a length running past the end of the file; candycrisis: a prepared one's
     * clamped already, and its data cut at the loop's end) */
    if (!s_prep && offs + bytes > file_size) {
        bytes = offs < file_size ? file_size - offs : 0;
        ins->length = (uint16_t)(bytes >> (bits16 ? 1 : 0));
        if (ins->lbeg > ins->length)
            ins->lbeg = ins->length;
        if (ins->lend > ins->length)
            ins->lend = ins->length;
        if (ins->lend <= ins->lbeg)
            ins->flags &= 0xfe;
    }
    if (s_prep) { /* (candycrisis: as it is to be kept, but its pad) */
        if (!io_seek(offs))
            return "seek failed";
        ins->lin = s_lin;
        if (!s_read_far(ins->flags & 1 ? ins->lend : ins->length))
            return "read failed";
        goto pad;
    }
    if (!io_seek(offs))
        return "seek failed";
    ins->lin = s_lin;
    if (!bits16) {
        if (!s_read_far(ins->length))
            return "read failed";
    } else {
        for (uint16_t left = ins->length; left;) { /* (the high bytes) */
            uint16_t k = left > 128 ? 128 : left;
            if (io_read(s_buf, k * 2) != k * 2)
                return "read failed";
            for (uint16_t i = 0; i < k; i++)
                s_buf[i] = s_buf[i * 2 + 1];
            s_far_put(s_lin, s_buf, k);
            s_lin += k;
            left -= k;
        }
    }
    if (song.ffv == 1) { /* signed: to unsigned */
        for (uint32_t i = 0; i < ins->length; i += 256) {
            uint16_t k = ins->length - i > 256 ? 256 : (uint16_t)(ins->length - i);
            s_far_get(ins->lin + i, s_buf, k);
            for (uint16_t j = 0; j < k; j++)
                s_buf[j] ^= 0x80;
            s_far_put(ins->lin + i, s_buf, k);
        }
    }

    /* the pad */
pad:
    if (ins->flags & 1) { /* the loop, from its end: pad[i] = loop[i % looplen] */
        uint16_t len = ins->lend - ins->lbeg;
        uint32_t at = ins->lin + ins->lend;
        for (uint16_t i = 0; i < SAMPLE_PAD;) {
            uint16_t o = i % len;
            uint16_t k = len - o;
            if (k > 256)
                k = 256;
            if (k > SAMPLE_PAD - i)
                k = SAMPLE_PAD - i;
            s_far_get(ins->lin + ins->lbeg + o, s_buf, k);
            s_far_put(at + i, s_buf, k);
            i += k;
        }
    } else { /* st3play: the last sample faded to 0 (0x80) in steps of 4, then 0s.  (Unsigned:
              * sdcc got the int8_t version wrong) */
        uint8_t v = 0x80;
        if (ins->length)
            s_far_get(ins->lin + ins->length - 1, &v, 1);
        uint32_t at = ins->lin + ins->length;
        for (uint16_t i = 0; i < SAMPLE_PAD; i += 256) {
            for (uint16_t j = 0; j < 256; j++) {
                s_buf[j] = v;
                if (v > 0x80)
                    v = v >= 0x84 ? v - 4 : 0x80;
                else if (v < 0x80)
                    v = v <= 0x7c ? v + 4 : 0x80;
            }
            s_far_put(at + i, s_buf, 256);
        }
    }
    s_lin = ins->lin + (ins->flags & 1 ? ins->lend : ins->length) + SAMPLE_PAD;
    return 0;
}

const char *s3m_load(const char *name)
{
    memset(&song, 0, sizeof(song));
    memset(song.order, 255, sizeof(song.order));
    g_song_bytes = 0;
    if (!io_open(name))
        return "can't open the file";
    const char *err = "not an S3M";
    uint32_t file_size = io_size();

    if (io_read(s_buf, 0x60) != 0x60 || memcmp(s_buf + 0x2c, "SCRM", 4) != 0)
        goto fail;
    s_prep = s_buf[0x36] == 'C' && s_buf[0x37] == 'C'; /* (candycrisis) */
    if (s_prep)
        song.used = RD16(s_buf + 0x38); /* (candycrisis: else scanned, below) */
    memcpy(song.name, s_buf, 28);
    song.name[28] = 0;
    song.ordnum = RD16(s_buf + 0x20);
    song.insnum = RD16(s_buf + 0x22);
    song.patnum = RD16(s_buf + 0x24);
    song.flags = RD16(s_buf + 0x26);
    song.cwtv = RD16(s_buf + 0x28);
    song.ffv = RD16(s_buf + 0x2a);
    song.globalvol0 = s_buf[0x30];
    song.initspeed = s_buf[0x31];
    song.inittempo = s_buf[0x32];
    song.mastermul = s_buf[0x33];
    song.defaultpan252 = s_buf[0x35];
    memcpy(song.channel, s_buf + 0x40, 32);
    err = "too many orders, samples or patterns";
    if (song.ordnum > MAX_ORDERS || song.insnum > MAX_INSTRUMENTS || song.patnum > MAX_PATTERNS)
        goto fail;

    bool st3 = (song.cwtv >> 12) == 1;
    if (song.cwtv == 0x1300)
        song.flags |= 64; /* (fast volume slides) */
    if (song.ffv == 1 && song.mastermul <= 7) {
        static const uint8_t mm[8] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x7f};
        song.mastermul = mm[song.mastermul];
    }
    if (song.mastermul == 2)
        song.mastermul = 0x20;
    if (song.mastermul == 2 + 16)
        song.mastermul = 0x20 + 128;

    err = "read failed";
    if (io_read(song.order, song.ordnum) != song.ordnum ||
        io_read(s_insoff, song.insnum * 2) != song.insnum * 2 ||
        io_read(s_patoff, song.patnum * 2) != song.patnum * 2)
        goto fail;
    if (song.defaultpan252 == 252 && io_read(song.defaultpan, 32) != 32)
        goto fail;
    /* (the parapointers are little-endian, as the Z80 and the host are) */

    /* the instruments' headers */
    uint8_t samples = 0;
    uint16_t gusposOR = 0;
    for (uint8_t i = 0; i < song.insnum; i++) {
        s3m_ins_t *ins = &song.ins[i];
        if (!io_seek((uint32_t)s_insoff[i] << 4) || io_read(s_buf, 0x50) != 0x50)
            goto fail;
        ins->type = s_buf[0];
        s_memseg[i] = ((uint32_t)s_buf[13] << 16 | RD16(s_buf + 14)) << 4;
        uint32_t length = RD32(s_buf + 16), lbeg = RD32(s_buf + 20), lend = RD32(s_buf + 24);
        ins->vol = s_buf[28];
        ins->flags = s_buf[31];
        uint32_t c2spd = RD32(s_buf + 32);
        s_guspos[i] = RD16(s_buf + 40);
        if (ins->type != 1)
            continue;
        samples++;
        gusposOR |= s_guspos[i];
        /* st3play's checkins */
        if (length == 0)
            ins->flags &= 0xfe;
        if (ins->vol > 64)
            ins->vol = 64;
        if (c2spd > 65535)
            c2spd = 65535;
        if (length > 64000)
            length = 64000;
        if (lend == lbeg)
            ins->flags &= 0xfe;
        if (lend < lbeg)
            lend = lbeg + 1;
        if (lbeg > length)
            lbeg = length;
        if (lend > length)
            lend = length;
        if (lend == lbeg) /* (a loop clamped to nothing: st3play would stick at its end) */
            ins->flags &= 0xfe;
        ins->length = (uint16_t)length;
        ins->lbeg = (uint16_t)lbeg;
        ins->lend = (uint16_t)lend;
        ins->c2spd = (uint16_t)c2spd;
    }

    /* the patterns */
    s_lin = FAR_BASE;
    err = "read failed";
    for (uint8_t i = 0; i < song.patnum; i++) {
        if (!s_patoff[i])
            continue;
        if (!io_seek((uint32_t)s_patoff[i] << 4) || io_read(s_buf, 2) != 2)
            goto fail;
        uint16_t len = RD16(s_buf);
        if (len < 2)
            continue;
        len -= 2;
        if ((s_lin & 0x1fff) + len + 1 > 0x4000)
            s_lin = (s_lin + 0x1fff) & ~(uint32_t)0x1fff; /* (all within far_map's 16K) */
        err = "out of memory";
        if (s_lin + len + 1 > g_far_top)
            goto fail;
        song.patlin[i] = s_lin;
        err = "read failed";
        if (!s_read_far(len))
            goto fail;
        *FAR(s_lin) = 0; /* (a row end, should the data be cut short) */
        s_lin++;
    }

    /* the sample channels with notes */
    for (uint8_t i = 0; i < song.patnum && !s_prep; i++) /* (candycrisis: s3m_prep.py's, if prepared) */
        if (song.patlin[i])
            s_scan_pattern(song.patlin[i]);

    /* the samples */
    for (uint8_t i = 0; i < song.insnum; i++) {
        s3m_ins_t *ins = &song.ins[i];
        if (ins->type != 1 || !s_memseg[i])
            continue;
        err = "out of memory";
        if (s_lin + ins->length + SAMPLE_PAD > g_far_top)
            goto fail;
        err = s_read_sample(ins, s_memseg[i], file_size);
        if (err)
            goto fail;
    }
    for (uint8_t i = 0; i < song.insnum; i++) /* (no data: not played) */
        if (song.ins[i].type == 1 && !song.ins[i].lin)
            song.ins[i].type = 0;
    for (uint8_t i = 0; i < song.insnum; i++) {
        /* (st3play's doamiga: a loop under 500 bytes played as if unrolled to under 500) */
        s3m_ins_t *ins = &song.ins[i];
        uint16_t lend = ins->lend;
        if (lend <= 500 && lend != ins->lbeg) {
            int16_t a = (int16_t)(ins->lbeg - lend); /* -looplen */
            do {
                lend -= a;
            } while (lend < 500);
            lend += a;
        }
        ins->mend = lend;
    }

    /* st3play's guess at the sound card it was made with: an SB Pro if saved by ST3 with
     * guspos 0 or 1 in every sample (and some trackers pretend to be ST3.20) */
    song.gus = true;
    if (st3 && song.cwtv == 0x1320 && gusposOR == 0)
        st3 = false;
    if (st3 && samples >= 2 && gusposOR <= 1)
        song.gus = false;

    g_song_bytes = s_lin - FAR_BASE;
    io_close();
    return 0;

fail:
    io_close();
    return err;
}
