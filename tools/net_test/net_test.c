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

#include "nt_config.h" /* (build.sh writes it: NT_HOST, NT_PORT, NT_PATH, NT_OUT, NT_CHUNK) */

#define UART_TX 0x133b /* write: a byte; read: status (bit 0: a byte waits) */
#define UART_RX 0x143b /* read: a byte */
#define UART_SEL 0x153b

#define FRAMES (*(volatile uint16_t *)23672) /* (the ROM's interrupt counts: 50 or 60 a second) */

static uint8_t chunk[NT_CHUNK];
static char hdr[400];
static char line[100];

/* ---- the module ---- */

static int rx_byte(uint16_t frames)
{
    uint16_t t = FRAMES;
    while (!(z80_inp(UART_TX) & 1))
        if ((uint16_t)(FRAMES - t) > frames)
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
static int next_ipd(uint16_t frames)
{
    static const char ipd[] = "+IPD,";
    uint8_t m = 0, c = 0, e = 0;
    int ch, n;
    while ((ch = rx_byte(frames)) >= 0) {
        if (ch == ipd[m])
            m++;
        else
            m = ch == '+';
        if (m == 5) {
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

/* The bytes from..from+len-1 of the file into chunk: how many, 0 on a failure (s_why says).
 * *total is the whole file's size, from the answer's Content-Range. */
static uint16_t fetch(uint32_t from, uint16_t len, uint32_t *total)
{
    static char req[200];
    uint16_t body = 0, hl = 0, i;
    uint32_t content = 0;
    uint8_t got_hdr = 0;
    int n, b;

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
    tx_str(req);
    for (;;) {
        n = next_ipd(300);
        if (n < 0)
            break;
        for (i = 0; i < n; i++) {
            if ((b = rx_byte(100)) < 0) {
                s_why = "data stopped";
                return 0;
            }
            if (!got_hdr) {
                if (hl < sizeof(hdr) - 1)
                    hdr[hl++] = (char)b;
                hdr[hl] = 0;
                if (hl >= 4 && !memcmp(hdr + hl - 4, "\r\n\r\n", 4)) {
                    got_hdr = 1;
                    if (memcmp(hdr, "HTTP/1.1 206", 12) && memcmp(hdr, "HTTP/1.0 206", 12)) {
                        s_why = "not a 206 (a server without ranges?)";
                        return 0;
                    }
                    content = header_num("Content-Length: ", 0);
                    *total = header_num("Content-Range: bytes ", '/');
                }
            } else {
                if (body < NT_CHUNK)
                    chunk[body] = (uint8_t)b;
                body++;
            }
        }
        if (got_hdr && body >= content)
            break;
    }
    if (!got_hdr || body != content) {
        s_why = got_hdr ? "short" : "no answer";
        return 0;
    }
    /* the connection closes (the module says CLOSED); if it does not, close it */
    if (!wait_for("CLOSED", NULL, NULL, 30))
        at("AT+CIPCLOSE", 100);
    return body;
}

/* ---- the program ---- */

static void fail(const char *what)
{
    printf("\nFAILED: %s\n", what);
    for (;;)
        intrinsic_halt();
}

int main(void)
{
    uint32_t total = 0, off = 0;
    uint16_t n, tries, t0, retry = 0;
    uint8_t h;

    intrinsic_ei(); /* (the ROM's interrupt counts FRAMES, the timeouts' clock) */
    ZXN_NEXTREG(0x07, 3); /* 28MHz */
    printf("net test: %s:%d%s\n", NT_HOST, NT_PORT, NT_PATH);
    z80_outp(UART_SEL, 0); /* the module's UART */
    flush_rx();
    for (tries = 0; tries < 5 && at("AT", 50) != 1; tries++)
        ;
    if (tries == 5)
        fail("the module does not answer AT");
    at("ATE0", 50);
    at("AT+CIPMUX=0", 50);
    at("AT+CIPCLOSE", 50); /* (one left open by an earlier run) */
    flush_rx();
    tx_str("AT+CIFSR\r\n");
    wait_for("OK\r\n", "ERROR", NULL, 100);
    printf("module: %s\n", strstr(line, "STAIP") ? "has an address" : "no address (WiFi not set up?)");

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
            printf("\x16\x08\x00retry %u: %s    ", retry, s_why);
            continue;
        }
        retry = 0;
        if (esx_f_write(h, chunk, n) != n)
            fail("the write to the SD card");
        off += n;
        printf("\x16\x06\x00%lu / %lu    ", (unsigned long)off, (unsigned long)total); /* (AT 6,0: in place) */
    } while (off < total);
    esx_f_close(h);
    t0 = FRAMES - t0;
    printf("\x16\x0a\x00" "DONE %lu bytes, %u frames (%u bytes a frame)\n", (unsigned long)off, t0, t0 ? (unsigned)(off / t0) : 0);
    for (;;)
        intrinsic_halt();
}
