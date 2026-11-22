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

#define NT_RAW (NT_CHUNK + 512u) /* (the chunk, and the answer's header before it) */
static uint8_t chunk[NT_RAW];
static uint16_t rx_c;
static uint8_t rx_ov; /* (rx_copy: the frame its wait began, and the FIFO's overflow flag, seen) */
static char hdr[400];
static char line[100];

/* ---- the module ---- */

/* n bytes from the module to dst, as fast as it sends them (the FIFO has 512 bytes and no flow
 * control: at 1-2Mbaud a byte comes every 140-280 cycles, so this is asm; each byte is about
 * 113 cycles).  Gives up after about 0.2 seconds without a byte (counted in polls: it runs with interrupts off); how many came.  rx_ov is set if the
 * FIFO overflowed (the status bit clears on read: every poll looks). */
static uint16_t rx_copy(uint8_t *dst, uint16_t n) __naked
{
    (void)dst;
    (void)n;
    __asm
        pop af              ; (the return)
        pop hl              ; dst
        pop de              ; n
        push de
        push hl
        push af
        ld a, i
        push af             ; (P/V: whether interrupts were on)
        di                  ; (an interrupt routine of milliseconds would overflow the FIFO)
        push de             ; (n, for the count)
        ld a, d
        or e
        jr z, rc_done
    rc_poll:
        ld bc, 0x133b
        in a, (c)
        bit 2, a
        jr z, rc_n1
        ld (_rx_ov), a
    rc_n1:
        rrca
        jr c, rc_hit
        ld a, 0xff
        ld (_rx_c), a       ; (waiting: about 0.2 seconds, in polls, as the frames do not count with interrupts off)
        ld (_rx_c + 1), a
    rc_wait:
        ld bc, 0x133b
        in a, (c)
        bit 2, a
        jr z, rc_n2
        ld (_rx_ov), a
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
        jr rc_done
    rc_hit:
        inc b               ; (0x143b)
        in a, (c)
        ld (hl), a
        inc hl
        dec de
        ld a, d
        or e
        jr nz, rc_poll
    rc_done:
        pop bc              ; n
        pop af              ; (whether interrupts were on)
        jp po, rc_off
        ei
    rc_off:
        ld h, b
        ld l, c
        or a
        sbc hl, de          ; n less what is left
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
        if (++n == 24) {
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
static uint8_t pre[40];  /* what the module sends before the first "+IPD" of an answer (a diagnosis) */
static uint16_t pre_n;
static uint8_t pre_on;

static int next_ipd(uint16_t frames)
{
    static const char ipd[] = "+IPD,";
    uint8_t m = 0, c = 0, e = 0;
    int ch, n;
    while ((ch = rx_byte(frames)) >= 0) {
        if (pre_on) {
            if (pre_n < sizeof(pre))
                pre[pre_n] = (uint8_t)ch;
            pre_n++;
        }
        if (ch == ipd[m])
            m++;
        else
            m = ch == '+';
        if (m == 5) {
            pre_on = 0;
            n = 0;
            while ((ch = rx_byte(frames)) >= 0 && ch != ':')
                if (ch >= '0' && ch <= '9')
                    n = n * 10 + (ch - '0');
            return ch < 0 ? -1 : n;
        }
        c = ch == "CLOSED"[c] ? c + 1 : ch == 'C';
        if (c == 6)
            return -2;
        e = ch == "ERROR"[e] ? e + 1 : ch == 'E';
        if (e == 5)
            return -3;
    }
    return -1;
}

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

static uint16_t fetch_do(uint32_t from, uint16_t len, uint32_t *total);
static uint16_t fetch(uint32_t from, uint16_t len, uint32_t *total)
{
    uint16_t r = fetch_do(from, len, total);
    intrinsic_ei();
    return r;
}

static uint8_t *s_body; /* (fetch's result: in chunk) */

/* The bytes from..from+len-1 of the file: how many, 0 on a failure (s_why says); they are at s_body.
 * *total is the whole file's size, from the answer's Content-Range.  The answer's bytes go
 * straight into chunk, header and all (the header is parsed after, as the FIFO is not waited for). */
static uint16_t fetch_do(uint32_t from, uint16_t len, uint32_t *total)
{
    static char req[200];
    uint16_t raw = 0, hl = 0, i, got;
    uint32_t content = 0;
    int n;
    uint16_t ov_raw = 0, ov_n = 0, ipds = 0;
    uint8_t st[4] = {0, 0, 0, 0};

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
    pre_n = 0;
    pre_on = 1;
    (void)z80_inp(UART_TX); /* (clears the overflow flag) */
    tx_paced(req);
    /* From here to the end of the answer the interrupts are off: an interrupt routine of a few
     * milliseconds (NextZXOS's, as the hardware showed) while the answer comes overflows the
     * 512-byte FIFO, and the slow parts (the "+IPD,n:" markers, in C) must not be hit by one. */
    intrinsic_di();
    for (;;) {
        n = next_ipd(300);
        if (n < 0)
            break;
        if ((uint16_t)n > NT_RAW - raw) {
            s_why = "answer too big";
            return 0;
        }
        if (ipds < 4)
            st[ipds] = z80_inp(UART_TX); /* (the FIFO's state as the copy begins; the overflow flag clears) */
        got = rx_copy(chunk + raw, (uint16_t)n);
        raw += got;
        if (rx_ov && !ov_raw) {
            ov_raw = raw;
            ov_n = (uint16_t)n;
        }
        ipds++;
        if (got != (uint16_t)n) {
            s_why = "data stopped";
            return 0;
        }
    }
    if ((rx_ov | z80_inp(UART_TX)) & 4) {
        static char ovw[220];
        uint8_t k, m = pre_n < sizeof(pre) ? (uint8_t)pre_n : sizeof(pre);
        sprintf(ovw, "FIFO overflow (raw %u, ipds %u, first at %u n %u, last %d, st %02x %02x %02x %02x, ov %02x) before the first packet %u bytes: ", raw, ipds, ov_raw, ov_n, n, st[0], st[1], st[2], st[3], rx_ov, pre_n);
        for (k = 0; k < m; k++)
            ovw[strlen(ovw) + 1] = 0, ovw[strlen(ovw)] = pre[k] >= 32 && pre[k] < 127 ? (char)pre[k] : '.';
        s_why = ovw;
        return 0;
    }
    /* the header, now that nothing is coming (while the answer comes the FIFO has no time for it) */
    for (i = 0; i + 3 < raw && i < 400; i++)
        if (!memcmp(chunk + i, "\r\n\r\n", 4)) {
            hl = i + 4;
            break;
        }
    if (!hl) {
        s_why = "no answer";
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
        s_why = "short";
        return 0;
    }
    /* the connection closes (the module says CLOSED); if it does not, close it */
    if (n != -2 && !wait_for("CLOSED", NULL, NULL, 30))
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
    static const uint32_t rates[] = {115200UL, 2000000UL, 1152000UL, 576000UL};
    uint8_t i;
    if (s_baud == 115200UL)
        return;
    for (i = 0; i < 4; i++)
        if (answers(rates[i])) {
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
    static const uint32_t rates[] = {1152000UL, 2000000UL, 576000UL};
    uint8_t i;
    for (i = NT_FIRST; i < 3; i++) {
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

static void fail(const char *what)
{
    restore_baud();
    printf("\nFAILED: %s\n", what);
    for (;;)
        intrinsic_halt();
}

int main(void)
{
    uint32_t total = 0, off = 0;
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
        if (!(++dots & 15)) /* (a line every 16 chunks: the console would ask "scroll?" when full) */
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
