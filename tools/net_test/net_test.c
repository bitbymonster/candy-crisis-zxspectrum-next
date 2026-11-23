/* A prototype of the demo's download (notes/design.md "Demo"): fetch one file over HTTP through
 * the Next's ESP-01 WiFi module (UART 0) and write it to the SD card, a ranged request at a
 * time.  Not the game: a small .nex to learn what the real thing needs, on JNext (--esp) and on
 * hardware.
 *
 * Why a chunk at a time: the UART has a 512-byte receive FIFO and no flow control, so while the
 * SD card is written the module's bytes are lost.  Each request is for one chunk (an HTTP Range,
 * so the server must answer 206), received into RAM until the module closes the connection,
 * then written.  The same requests resume a download cut short.
 *
 * It talks AT commands to the module as NextZXOS's .HTTP does, leaving the UART's speed as
 * NextZXOS set it (the baud prescaler depends on the video timing, which NextZXOS knows).
 * Plain HTTP only: the module's TLS (old AT firmware) cannot do what a current server wants,
 * and JNext's emulation has none.
 *
 * Settings: tools/net_test/build.sh HOST PORT PATH FILE.
 * The result is on the screen, and in the file NT_OUT in the current folder.  The speed's
 * measured in frames (50 or 60 a second, so the figure printed is the module's rate only on a
 * 50Hz machine: the frames' rate is printed as well). */
#include <arch/zxn.h>
#include <errno.h>
#include <arch/zxn/esxdos.h>
#include <intrinsic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <z80.h>

#include "nt_config.h" /* (build.sh writes it: NT_HOST, NT_PORT, NT_PATH, NT_OUT, NT_CHUNK, NT_NOFAST) */

#define UART_TX 0x133b /* write: a byte; read: status (bit 0: a byte waits) */
#define UART_RX 0x143b /* read: a byte */
#define UART_SEL 0x153b

#define FRAMES (*(volatile uint16_t *)23672) /* (the ROM's interrupt counts: 50 or 60 a second) */

#define NT_RAW (NT_CHUNK + 1024u) /* (the chunk, and the answer's header before it) */
static uint8_t chunk[NT_RAW];
static uint16_t rx_c;
static uint16_t rx_ovp;
static uint8_t rx_ovn;
static uint8_t rx_c2, rx_outer, rx_ov; /* (rx_stream: its wait's counters, and the FIFO's overflow status, seen) */
static char hdr[400];
static char line[100];

/* ---- the module ---- */

/* The module's answer to dst, as fast as it sends it, up to max bytes, until "CLOSED" (its
 * end) has come, or nothing has for about rx_outer * 0.2 seconds.  Nothing is parsed in the loop:
 * the FIFO has 512 bytes and no flow control, and at 1-2Mbaud a byte comes every 140-280 cycles
 * (a C loop took far longer: it overflowed).  It is asm, ~125 cycles a byte, with interrupts off
 * (a routine of milliseconds would overflow it as well).  How many bytes came.  rx_ov is set if
 * the FIFO overflowed (its status bit clears on read: every poll looks). */
static uint16_t rx_stream(uint8_t *dst, uint16_t max) __naked
{
    (void)dst;
    (void)max;
    __asm
        pop af              ; (the return)
        pop hl              ; dst
        pop de              ; max
        push de
        push hl
        push af
        ld a, i
        push af             ; (P/V: whether interrupts were on)
        di
        push de             ; (max, for the count)
        ld a, d
        or e
        jp z, rc_done
    rc_poll:
        ld bc, 0x133b
        in a, (c)
        bit 2, a
        jr z, rc_n1
        ld (_rx_ov), a
        call rc_note
    rc_n1:
        rrca
        jr c, rc_hit
        ld a, 0xff
        ld (_rx_c), a       ; (waiting: 0.2 seconds a round, in polls, as the frames do not count with interrupts off)
        ld (_rx_c + 1), a
        ld a, (_rx_outer)
        ld (_rx_c2), a
    rc_wait:
        ld bc, 0x133b
        in a, (c)
        bit 2, a
        jr z, rc_n2
        ld (_rx_ov), a
        call rc_note
    rc_n2:
        rrca
        jr c, rc_hit
        push hl
        ld hl, (_rx_c)
        dec hl
        ld (_rx_c), hl
        ld a, h
        or l
        pop hl
        jr nz, rc_wait
        ld a, (_rx_c2)
        dec a
        ld (_rx_c2), a
        jp z, rc_done
        ld a, 0xff
        ld (_rx_c), a
        ld (_rx_c + 1), a
        jr rc_wait
    rc_hit:
        inc b               ; (0x143b)
        in a, (c)
        ld (hl), a
        inc hl
        dec de
        cp 0x44             ; "D": the end of CLOSED?
        jr z, rc_maybe
    rc_more:
        ld a, d
        or e
        jr nz, rc_poll
        jp rc_done
    rc_maybe:
        push hl
        dec hl
        dec hl
        ld a, (hl)
        cp 0x45             ; E
        jr nz, rc_no
        dec hl
        ld a, (hl)
        cp 0x53             ; S
        jr nz, rc_no
        dec hl
        ld a, (hl)
        cp 0x4f             ; O
        jr nz, rc_no
        dec hl
        ld a, (hl)
        cp 0x4c             ; L
        jr nz, rc_no
        dec hl
        ld a, (hl)
        cp 0x43             ; C
        jr nz, rc_no
        pop hl
        jp rc_done
    rc_no:
        pop hl
        jr rc_more
    rc_done:
        pop bc              ; max
        pop af              ; whether interrupts were on
        jp po, rc_off
        ei
    rc_off:
        ld h, b
        ld l, c
        or a
        sbc hl, de          ; max less what is left
        ret
    rc_note:                ; (the first overflow seen: where in the buffer; and how many polls saw one)
        push af
        ld a, (_rx_ovn)
        or a
        jr nz, rc_note2
        ld (_rx_ovp), hl
    rc_note2:
        inc a
        jr z, rc_note3
        ld (_rx_ovn), a
    rc_note3:
        pop af
        ret
    __endasm;
}

/* A byte from the module, or -1 after about `frames` frames of nothing.  Counted in polls, not
 * frames: while an answer comes the interrupts are off (see fetch), and then the frames do not
 * tick.  (A poll is ~100-150 cycles; RX_POLLS of them are a generous frame.) */
#define RX_POLLS 3000UL
static int rx_byte(uint16_t frames)
{
    uint32_t t = (uint32_t)frames * RX_POLLS;
    while (!(z80_inp(UART_TX) & 1))
        if (!--t)
            return -1;
    return z80_inp(UART_RX);
}

static void tx_byte(uint8_t b)
{
    while (z80_inp(UART_TX) & 2) /* (the transmit FIFO full) */
        ;
    z80_outp(UART_TX, b);
}

static void tx_str(const char *s)
{
    while (*s)
        tx_byte((uint8_t)*s++);
}

/* a long send in pieces, a frame between them: the module's UART (a 128-byte FIFO) can lose bytes
 * of a burst at 1-2Mbaud, and then waits for the rest of what CIPSEND promised */
static void tx_paced(const char *s)
{
    uint8_t n = 0;
    while (*s) {
        tx_byte((uint8_t)*s++);
        if (++n == 24 && *s) { /* (not after the last piece: the answer comes at once, and the FIFO holds 512 bytes) */
            n = 0;
            intrinsic_halt();
        }
    }
}

static void flush_rx(void)
{
    while (rx_byte(2) >= 0)
        ;
}

/* Wait for one of the strings (a, then b, then c; NULL for none) in the bytes the module sends,
 * for frames since the last byte: 1, 2, 3 for which, 0 if none came.  What came is left in line. */
static uint8_t wait_for(const char *a, const char *b, const char *c, uint16_t frames)
{
    uint8_t n = 0;
    int ch;
    while ((ch = rx_byte(frames)) >= 0) {
        if (n == sizeof(line) - 1) {
            memmove(line, line + 1, n - 1);
            n--;
        }
        line[n++] = (char)ch;
        line[n] = 0;
        if (a && strstr(line, a))
            return 1;
        if (b && strstr(line, b))
            return 2;
        if (c && strstr(line, c))
            return 3;
    }
    return 0;
}

/* a command, and its "OK" (1), an "ERROR" or "FAIL" (2), or nothing (0) */
static uint8_t at(const char *cmd, uint16_t frames)
{
    flush_rx();
    tx_str(cmd);
    tx_str("\r\n");
    uint8_t r = wait_for("OK\r\n", "ERROR", "FAIL", frames);
    return r == 1 ? 1 : r ? 2 : 0;
}

/* ---- a ranged GET ---- */

/* The module's "+IPD,n:" before n bytes of the answer, or what ends it: n (0 or more), -1 nothing
 * for frames, -2 the connection closed, -3 an error */
static const char *s_why;

/* a number after a header's name (after the next skip character if there is one: "bytes a-b/total"
 * with '/'), 0 if it is not there */
static uint32_t header_num(const char *name, char skip)
{
    const char *p = strstr(hdr, name);
    if (!p)
        return 0;
    p += strlen(name);
    if (skip) {
        p = strchr(p, skip);
        if (!p)
            return 0;
        p++;
    }
    return strtoul(p, NULL, 10);
}

static uint8_t *s_body; /* (fetch's result: in chunk) */

/* The bytes from..from+len-1 of the file: how many, 0 on a failure (s_why says); they are at s_body.
 * *total is the whole file's size, from the answer's Content-Range.  The module's whole answer
 * (the "+IPD,n:" markers and all) is taken into chunk by rx_stream, with nothing else running;
 * the markers are taken out and the header read after. */
static uint16_t fetch(uint32_t from, uint16_t len, uint32_t *total)
{
    static char req[200];
    uint16_t got, raw = 0, hl = 0, i, p, q, n, ipds = 0;
    uint32_t content = 0;
    uint16_t f0, f1;
    uint8_t st1;

    sprintf(line, "AT+CIPSTART=\"TCP\",\"%s\",%u", NT_HOST, (unsigned)NT_PORT);
    if (at(line, 500) != 1) {
        s_why = "connect";
        return 0;
    }
    sprintf(req, "GET %s HTTP/1.1\r\nHost: %s\r\nRange: bytes=%lu-%lu\r\nConnection: close\r\n\r\n", NT_PATH,
            NT_HOST, (unsigned long)from, (unsigned long)from + len - 1);
    sprintf(line, "AT+CIPSEND=%u", (unsigned)strlen(req));
    flush_rx();
    tx_str(line);
    tx_str("\r\n");
    if (wait_for(">", "ERROR", NULL, 200) != 1) {
        s_why = "send";
        return 0;
    }
    rx_ov = 0;
    rx_ovn = 0;
    (void)z80_inp(UART_TX); /* (clears the overflow flag) */
    f0 = FRAMES;
    tx_paced(req);
    st1 = z80_inp(UART_TX); /* (what the FIFO shows when the request is out: bit 2 overflow, bit 3 3/4 full; the read clears the overflow, so it is added to rx_ov) */
    rx_ov |= st1 & 4;
    f1 = FRAMES - f0;
    rx_outer = 10; /* (a slow server: up to ~2 seconds before the answer starts) */
    got = rx_stream(chunk, NT_RAW);
    if ((rx_ov | z80_inp(UART_TX)) & 4) {
        static char ovw[100];
        sprintf(ovw, "FIFO overflow: got %u, first at %u, seen %u, req %u st %02x frames %u, ends %s", got,
                (unsigned)(rx_ovp - (uint16_t)chunk), rx_ovn, (unsigned)strlen(req), st1, f1,
                got >= 6 && !memcmp(chunk + got - 6, "CLOSED", 6) ? "CLOSED" : "other");
        s_why = ovw;
        return 0;
    }
    /* the markers out: "+IPD,n:" and n bytes, again and again */
    for (p = 0; p + 5 <= got;) {
        if (memcmp(chunk + p, "+IPD,", 5)) {
            p++;
            continue;
        }
        for (q = p + 5, n = 0; q < got && chunk[q] != ':'; q++)
            n = n * 10 + (chunk[q] - '0');
        if (q >= got)
            break;
        q++;
        if (n > got - q)
            n = got - q; /* (cut short: the lengths will not add up) */
        memmove(chunk + raw, chunk + q, n);
        raw += n;
        p = q + n;
        ipds++;
    }
    /* the header, now that nothing is coming */
    for (i = 0; i + 3 < raw && i < 400; i++)
        if (!memcmp(chunk + i, "\r\n\r\n", 4)) {
            hl = i + 4;
            break;
        }
    if (!hl) {
        s_why = got ? "no header" : "no answer";
        return 0;
    }
    memcpy(hdr, chunk, hl > sizeof(hdr) - 1 ? sizeof(hdr) - 1 : hl);
    hdr[hl > sizeof(hdr) - 1 ? sizeof(hdr) - 1 : hl] = 0;
    if (memcmp(hdr, "HTTP/1.1 206", 12) && memcmp(hdr, "HTTP/1.0 206", 12)) {
        s_why = "not a 206 (a server without ranges?)";
        return 0;
    }
    content = header_num("Content-Length: ", 0);
    *total = header_num("Content-Range: bytes ", '/');
    if (content > NT_CHUNK || raw != hl + content) {
        {
            static char shw[60];
            sprintf(shw, "short: raw %u hdr %u content %lu got %u", raw, hl, (unsigned long)content, got);
            s_why = shw;
        }
        return 0;
    }
    (void)ipds;
    /* the connection closes (the module says CLOSED, in what was read); if it did not, close it */
    if (got < 8 || memcmp(chunk + got - 6, "CLOSED", 6))
        at("AT+CIPCLOSE", 100);
    s_body = chunk + hl;
    return (uint16_t)content;
}

/* ---- the program ---- */

/* ---- the speed ---- */

/* The UART's prescaler is Fsys / baud (Fsys from the video timing, NR 0x11; 17 bits, 0x153b and
 * 0x143b: ports.txt).  Not readable, so the prescaler is set from the baud wanted. */
static const uint32_t fsys[8] = {28000000UL, 28571429UL, 29464286UL, 30000000UL,
                                 31000000UL, 32000000UL, 33000000UL, 27000000UL};
static uint32_t s_baud = 0; /* (0: as NextZXOS left it) */

static void set_baud(uint32_t baud)
{
    uint32_t p = (fsys[ZXN_READ_REG(0x11) & 7] + baud / 2) / baud;
    z80_outp(UART_SEL, 0x10 | (uint8_t)((p >> 14) & 7)); /* (the ESP's, the high bits) */
    z80_outp(UART_RX, (uint8_t)(p & 0x7f));
    z80_outp(UART_RX, (uint8_t)(0x80 | ((p >> 7) & 0x7f)));
    s_baud = baud;
}

/* answers at this baud (0: as it is)? */
static uint8_t answers(uint32_t baud)
{
    uint8_t t;
    if (baud)
        set_baud(baud);
    for (t = 0; t < 3; t++)
        if (at("AT", 25) == 1)
            return 1;
    return 0;
}

/* The module's back at 115200, as NextZXOS expects it. */
static void restore_baud(void)
{
    static const uint32_t rates[] = {115200UL, 2000000UL, 1152000UL, 921600UL, 576000UL, 460800UL, NT_BAUD + 0UL};
    uint8_t i;
    if (s_baud == 115200UL)
        return;
    for (i = 0; i < 7; i++)
        if (rates[i] && answers(rates[i])) {
            if (rates[i] != 115200UL) {
                tx_str("AT+UART_CUR=115200,8,1,0,0\r\n");
                wait_for("OK\r\n", NULL, NULL, 50);
            }
            set_baud(115200UL);
            return;
        }
}

/* the fastest of these that the module takes: its baud, or 0 for what it was */
static uint32_t speed_up(void)
{
#if NT_BAUD
    static const uint32_t rates[] = {NT_BAUD};
#define NT_RATES 1
#else
    static const uint32_t rates[] = {1152000UL, 2000000UL, 576000UL};
#define NT_RATES 3
#endif
    uint8_t i;
    for (i = NT_FIRST; i < NT_RATES; i++) {
        sprintf(line, "AT+UART_CUR=%lu,8,1,0,0", (unsigned long)rates[i]);
        if (at(line, 50) != 1)
            continue;
        if (answers(rates[i]))
            return rates[i];
        if (!answers(115200UL)) /* (the module is lost at the new rate? look for it) */
            return 0;
    }
    return 0;
}

void nt_mark(void) /* (a place for a JNext script to log the time at: on execute @_nt_mark) */
{
    __asm
    __endasm;
}

/* After a chunk failed the module may still be sending, or hold the connection open (it allows one:
 * the next AT+CIPSTART would be refused, "connect"): let it finish, close it, and check it answers. */
static void recover(void)
{
    uint8_t i;
    for (i = 0; i < 30; i++) /* (about 0.6 seconds of whatever is still coming, thrown away) */
        flush_rx();
    (void)at("AT+CIPCLOSE", 100);
    flush_rx();
    (void)at("AT", 100);
}

static void fail(const char *what)
{
    restore_baud();
    printf("\nFAILED: %s\n", what);
    for (;;)
        intrinsic_halt();
}

int main(void)
{
    uint32_t total = 0, off = NT_START;
    uint16_t n, tries, t0, retry = 0, dots = 0;
    uint8_t h;

    intrinsic_ei(); /* (the ROM's interrupt counts FRAMES, the timeouts' clock) */
    ZXN_NEXTREG(0x07, 3); /* 28MHz */
    printf("net test %s %s: %s:%d%s\n", __DATE__, __TIME__, NT_HOST, NT_PORT, NT_PATH);
    z80_outp(UART_SEL, 0); /* the module's UART */
    flush_rx();
    for (tries = 0; tries < 5 && at("AT", 50) != 1; tries++)
        ;
    if (tries == 5 && !answers(115200UL)) /* (as NextZXOS leaves it, and then as it should be) */
        fail("the module does not answer AT");
    at("ATE0", 50);
    at("AT+CIPMUX=0", 50);
    at("AT+CIPCLOSE", 50); /* (one left open by an earlier run) */
    flush_rx();
    tx_str("AT+CIFSR\r\n");
    wait_for("OK\r\n", "ERROR", NULL, 100);
    printf("module: %s\n", strstr(line, "STAIP") ? "has an address" : "no address (WiFi not set up?)");

    if (!NT_NOFAST) {
        uint32_t b = speed_up();
        printf("baud: %lu\n", b ? (unsigned long)b : 115200UL);
    }
    nt_mark();
    h = esx_f_open(NT_OUT, ESX_MODE_W | ESX_MODE_OPEN_CREAT_TRUNC);
    if (errno)
        fail("cannot create " NT_OUT);
    t0 = FRAMES;
    do {
        n = fetch(off, NT_CHUNK, &total);
        if (!n) {
            if (++retry > 5) {
                esx_f_close(h);
                fail(s_why);
            }
            printf("retry %u: %s\n", retry, s_why);
            recover();
            if (retry == 4 && s_baud != 115200UL) {
                printf("back to 115200\n");
                restore_baud();
            }
            continue;
        }
        retry = 0;
        if (esx_f_write(h, s_body, n) != n)
            fail("the write to the SD card");
        off += n;
        z80_outp(0xfe, (uint8_t)(off >> 14) & 7); /* (the border changes colour a chunk: progress without the console) */
        if (!NT_QUIET && !(++dots & 15)) /* (a line every 16 chunks: the console would ask "scroll?" when full) */
            printf("%lu / %lu\n", (unsigned long)off, (unsigned long)total);
    } while (off < total);
    esx_f_close(h);
    nt_mark();
    t0 = FRAMES - t0;
    {
        uint8_t hz = (ZXN_READ_REG(0x05) & 4) ? 60 : 50;
        printf("DONE %lu bytes, %u frames at %uHz: %lu bytes a second\n", (unsigned long)off, t0, hz,
               t0 ? (unsigned long)off * hz / t0 : 0UL);
    }
    restore_baud();
    for (;;)
        intrinsic_halt();
}
