/* The demo's download of candy.dat (download.h; the library, lib/zxnet, does the networking and
 * its notes say why it works as it does): the module opened, candy.dat fetched a chunk at a time
 * into the scratch pages (MMU2-3, at 0x4000, as the pack's reads borrow them) and written to the
 * card beside the .nex, its header checked as the game's start does (pack_init).
 *
 * While a chunk is received the interrupts are off, and an esxDOS write of one holds them off
 * too (pack_call): the song is stopped, and the screen has only text, drawn between chunks.  The
 * video code puts MMU2 back to the game's code (CODE_MID_PAGE) after each tile it writes, so
 * the scratch pages are mapped again after every call the library's callbacks make into it.
 *
 * On the Next in bank 3 (the ending's), where the library is too (meson.build). */
#include "far.h" /* (first: the switchable banks) */

#include <stdint.h>
#include <string.h>

#include <arch/zxn.h>

#include "assets.h"
#include "download.h"
#include "download_cfg.h"
#include "menu.h"
#include "music_play.h"
#include "next_mem.h"
#include "pack.h"
#include "video.h"
#include "zxnet.h"

extern uint8_t g_pack_h1; /* (pack_next.c: candy.dat's handle, 0 if it is not open) */

#define BUF ((uint8_t *)0x4000) /* (the scratch pages: 16K, ZXNET_HEADROOM of it for the answer's header) */
#define BUF_SIZE 0x4000u
#define TOTAL (PACK_DATA_SIZE + PACK_DATA_HEADER) /* (candy.dat's size) */

/* the screen's rows (each text two tiles high) */
#define R_TITLE 5
#define R_STATUS 9
#define R_PERCENT 12
#define R_NOTE 15
#define R_KEY 21

/* ---- the card: esxDOS through pack_call (the ROM in; their code and data in 0x4000-0xffff) ---- */

static const char s_name[] = "candy.dat";
static const char s_mark[] = "candy.prt"; /* (P while a download is under way, D when it is whole: only then is a short candy.dat continued) */
static const char *s_np;
static uint8_t s_h, s_mode;
static uint8_t s_stat[11]; /* (F_FSTAT: '*', 0x81, attributes, time, date, size at +7) */
static const uint8_t *s_ptr;
static uint16_t s_n, s_wrote;

static void s_do_open(void) __naked
{
    __asm
        push ix
        ld ix, (_s_np)
        ld a, (_s_mode)     ; (write, with create or create and truncate)
        ld b, a
        ld a, 0x2a          ; the default drive
        rst 8
        .db 0x9a            ; F_OPEN
        jr nc, open_ok
        xor a
    open_ok:
        ld (_s_h), a
        pop ix
        ret
    __endasm;
}

static void s_do_write(void) __naked
{
    __asm
        push ix
        ld a, (_s_h)
        ld ix, (_s_ptr)
        ld bc, (_s_n)
        rst 8
        .db 0x9e            ; F_WRITE
        jr nc, write_ok
        ld bc, 0
    write_ok:
        ld (_s_wrote), bc
        pop ix
        ret
    __endasm;
}

/* F_READ of one byte into s_stat[0] */
static void s_do_read1(void) __naked
{
    __asm
        push ix
        ld a, (_s_h)
        ld ix, _s_stat
        ld bc, 1
        rst 8
        .db 0x9d            ; F_READ
        pop ix
        ret
    __endasm;
}

/* F_FSTAT of s_h into s_stat; F_SEEK of s_h to the size in s_stat (from the start) */
static void s_do_fstat(void) __naked
{
    __asm
        push ix
        ld a, (_s_h)
        ld ix, _s_stat
        rst 8
        .db 0xa1            ; F_FSTAT
        jr nc, fstat_ok
        ld hl, 0
        ld (_s_stat + 7), hl
        ld (_s_stat + 9), hl
    fstat_ok:
        pop ix
        ret
    __endasm;
}

static void s_do_seek(void) __naked
{
    __asm
        push ix
        ld de, (_s_stat + 7)
        ld bc, (_s_stat + 9)
        ld ix, 0            ; (IXL: from the start)
        ld a, (_s_h)
        rst 8
        .db 0x9f            ; F_SEEK
        pop ix
        ret
    __endasm;
}

static void s_do_close(void) __naked
{
    __asm
        push ix
        ld a, (_s_h)
        rst 8
        .db 0x9b            ; F_CLOSE
        pop ix
        ret
    __endasm;
}

static uint8_t s_mark_get(void)
{
    s_np = s_mark;
    s_mode = 0x01; /* read, the file must be there */
    pack_call(s_do_open);
    s_stat[0] = 0;
    if (s_h) {
        pack_call(s_do_read1);
        pack_call(s_do_close);
        s_h = 0;
    }
    return s_stat[0] == 'P';
}

static void s_mark_set(uint8_t c)
{
    s_np = s_mark;
    s_mode = 0x0e;
    pack_call(s_do_open);
    if (s_h) {
        s_stat[0] = c;
        s_ptr = s_stat;
        s_n = 1;
        pack_call(s_do_write);
        pack_call(s_do_close);
        s_h = 0;
    }
}

/* ---- the screen ---- */

static uint16_t s_last_percent;
static char s_line[40];

/* the scratch pages at 0x4000: after anything that may have mapped the game's code there */
static void s_map(void)
{
    ZXN_NEXTREGA(0x52, SCRATCH_PAGE);
    ZXN_NEXTREGA(0x53, SCRATCH_PAGE + 1);
}

/* (the text is copied to the stack first: menu.c's function is in bank 18, mapped over this bank
 * while it runs, and so cannot read this bank's strings) */
static void s_say(uint8_t row, const char *text, uint8_t bright)
{
    char t[36];
    uint8_t n;
    for (n = 0; text[n] && n < sizeof(t) - 1; n++)
        t[n] = text[n];
    t[n] = 0;
    PortDownloadText(row, t, bright);
    s_map();
}

/* (the same, without s_map: the offer's page keeps the game's code at 0x4000) */
static void s_plain(uint8_t row, const char *text, uint8_t bright)
{
    char t[40];
    uint8_t n;
    for (n = 0; text[n] && n < sizeof(t) - 1; n++)
        t[n] = text[n];
    t[n] = 0;
    PortDownloadText(row, t, bright);
}

static void s_percent(uint32_t done)
{
    uint16_t d = (uint16_t)(done >> 12), t = (uint16_t)(TOTAL >> 12);
    uint16_t p = (uint16_t)(d * 50u) / (t / 2);
    char *c = s_line;
    if (p > 100)
        p = 100;
    if (p == s_last_percent)
        return;
    s_last_percent = p;
    if (p >= 100)
        *c++ = '1';
    if (p >= 10)
        *c++ = (char)('0' + (p / 10) % 10);
    *c++ = (char)('0' + p % 10);
    memcpy(c, " PERCENT", 9);
    s_say(R_PERCENT, s_line, 1);
}

/* ---- the library's callbacks ---- */

static uint8_t s_write(const uint8_t *data, uint16_t n)
{
    s_ptr = data;
    s_n = n;
    pack_call(s_do_write);
    s_map();
    return s_wrote == n;
}

static uint8_t s_progress(uint32_t done, uint32_t total)
{
    (void)total;
    s_percent(done);
    return 0;
}

/* ---- the download ---- */

static void s_fail(const char *what, const char *more)
{
    s_say(R_STATUS, what, 1);
    s_say(R_NOTE, more ? more : "", 0);
}

uint8_t download_wifi(void)
{
    uint8_t r;
    music_stop();
    r = zxnet_open(115200UL);
    zxnet_close();
    return r == ZXNET_OK;
}

uint8_t download_candy(void)
{
    zxnet_job job;
    uint8_t r, ok = 0, resume;

    music_stop();
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    s_map();
    s_say(R_TITLE, "DOWNLOADING THE REST", 1);
    s_say(R_STATUS, "STARTING THE WIFI MODULE", 0);
    r = zxnet_open(0);
    if (r == ZXNET_NO_MODULE) {
        s_fail("NO WIFI MODULE ANSWERS", "IS AN ESP IN THE NEXT");
        goto out;
    }
    if (r == ZXNET_NO_ADDRESS) {
        s_fail("THE WIFI IS NOT SET UP", "USE THE WIFI SETUP IN NEXTZXOS");
        goto out;
    }
    /* candy.dat as it is now closed; the part of an earlier try (candy.prt says P) is continued,
     * anything else (another version's, or whole) made new */
    resume = !g_pack_full && s_mark_get();
    if (g_pack_h1) {
        s_h = g_pack_h1;
        pack_call(s_do_close);
        g_pack_h1 = 0;
    }
    s_mark_set('P');
    s_np = s_name;
    s_mode = 0x0a; /* write, open or create */
    pack_call(s_do_open);
    if (s_h) {
        memset(s_stat, 0, sizeof(s_stat));
        pack_call(s_do_fstat);
        if (!resume || *(uint32_t *)(s_stat + 7) >= TOTAL) {
            pack_call(s_do_close);
            s_h = 0;
            s_mode = 0x0e; /* write, create, truncate */
            pack_call(s_do_open);
            memset(s_stat, 0, sizeof(s_stat));
        } else
            pack_call(s_do_seek);
    }
    if (!s_h) {
        s_fail("CANNOT WRITE CANDY.DAT", "IS THE CARD FULL OR LOCKED");
        goto out;
    }
    s_say(R_STATUS, *(uint32_t *)(s_stat + 7) ? "CONTINUING CANDY.DAT" : "FETCHING CANDY.DAT", 0);
    s_last_percent = 0xffff;
    memset(&job, 0, sizeof(job));
    job.host = DOWNLOAD_HOST;
    job.port = DOWNLOAD_PORT;
    job.path = DOWNLOAD_PATH;
    job.buf = BUF;
    job.bufsize = BUF_SIZE;
    job.write = s_write;
    job.progress = s_progress;
    job.start = *(uint32_t *)(s_stat + 7);
    job.total = TOTAL; /* (the size it must be: a chunk saying another is retried) */
    r = zxnet_download(&job);
    pack_call(s_do_close);
    s_h = 0;
    if (r != ZXNET_OK) {
        s_fail("THE DOWNLOAD FAILED", zxnet_why());
        goto out;
    }
    if (job.total != TOTAL) {
        s_fail("THE SERVER HAS ANOTHER FILE", "NOT THIS VERSION");
        goto out;
    }
    pack_init(); /* (opened again, its header checked) */
    if (!g_pack_full) {
        s_fail("CANDY.DAT IS NOT THIS VERSION", "");
        goto out;
    }
    s_mark_set('D');
    s_say(R_STATUS, "DONE", 1);
    s_say(R_PERCENT, "THE WHOLE GAME IS HERE", 0);
    ok = 1;
out:
    zxnet_close();
    ZXN_NEXTREGA(0x52, CODE_MID_PAGE);
    ZXN_NEXTREGA(0x53, CODE_MID_PAGE + 1);
    return ok;
}

/* the offer's page: the lines at rows 8 to 14, 19 and 21 (the font has no ',' ':' or '/') */
static void s_page(const char *a, const char *b, const char *c, const char *d, const char *e)
{
    s_plain(8, a, 0);
    s_plain(10, b, 0);
    s_plain(12, c, 0);
    s_plain(14, "", 0);
    s_plain(19, d, 1);
    s_plain(21, e, 0);
}

uint8_t download_ask(uint8_t settings)
{
    s_plain(4, settings ? "THE GAME NEEDS A 4MB DATA FILE" : "THE NEXT LEVEL NEEDS A 4MB DATA FILE", 1);
    s_page("CHECKING THE WIFI", "", "", "", "");
    if (!download_wifi()) {
        s_page("WIFI IS NOT AVAILABLE HERE", "DOWNLOAD FROM", "BITBY.MONSTER/CANDY", "PRESS ENTER FOR A QR CODE",
               "ANY OTHER KEY TO RETURN TO MENU");
        if (PortDemoKey()) { /* (the code, to scan from another device: any key ends it) */
            video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
            video_load_screen(ASSET_SCREEN_QR, 0);
            PortDemoKey();
        }
        return 0;
    }
    s_page(g_pack_stale ? "YOUR DATA FILE NEEDS TO BE UPDATED" : "THE REST OF THE GAME NEEDS MORE DATA",
           "WHICH CAN BE DOWNLOADED SEPARATELY", "", "PRESS ENTER OR SPACE TO START NOW",
           "ANY OTHER KEY TO RETURN TO THE MENU");
    s_plain(14, "WIFI DOWNLOAD TAKES A FEW MINUTES", 0);
    if (!PortDemoKey())
        return 0;
    (void)download_candy(); /* (its result is on the screen) */
    s_plain(23, "PRESS ANY KEY", 0);
    PortDemoKey();
    return g_pack_full;
}
