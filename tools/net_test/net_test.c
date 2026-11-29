/* MIT licence (tools/net_test/LICENSE).
 * A test program for lib/zxnet: download one file over HTTP through the Next's ESP-01 module and
 * write it to the SD card (notes/design.md "Demo").  A small .nex, for JNext (--esp) and hardware.
 *
 * Settings: tools/net_test/build.sh OUT.nex HOST PORT PATH FILE [CHUNK].
 * The result is on the screen, and in the file NT_OUT in the current folder; the border shows the
 * progress.  The "bytes a second" figure is wrong on hardware (the frame counter stops while the
 * module is sending): time a run by hand. */
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>
#include <errno.h>
#include <intrinsic.h>
#include <stdint.h>
#include <stdio.h>
#include <z80.h>

#include "nt_config.h" /* (build.sh writes it: NT_HOST, NT_PORT, NT_PATH, NT_OUT, NT_CHUNK, NT_BAUD, NT_START, NT_NOFAST) */
#include "zxnet.h"

#define FRAMES (*(volatile uint16_t *)23672)

static uint8_t buf[NT_CHUNK + ZXNET_HEADROOM];
static uint16_t dots;
static uint8_t h; /* (the file) */

static uint8_t write_chunk(const uint8_t *data, uint16_t n)
{
    return esx_f_write(h, (void *)data, n) == n;
}

void nt_mark(void) /* (a place for a JNext script to log the time at: on execute @_nt_mark) */
{
    __asm
    __endasm;
}

static uint8_t progress(uint32_t done, uint32_t total)
{
    z80_outp(0xfe, (uint8_t)(done >> 14) & 7); /* (the border changes colour a chunk) */
    if (!NT_QUIET && !(++dots & 15)) /* (a line every 16 chunks: the console would ask "scroll?" when full) */
        printf("%lu / %lu\n", (unsigned long)done, (unsigned long)total);
    return 0;
}

static void note(const char *text)
{
    printf("%s\n", text);
}

static void fail(const char *what)
{
    zxnet_close();
    printf("\nFAILED: %s\n", what);
    for (;;)
        intrinsic_halt();
}

int main(void)
{
    zxnet_job job;
    uint16_t t0;
    uint8_t r;

    intrinsic_ei(); /* (the ROM's interrupt counts FRAMES, the library's timeouts' clock) */
    ZXN_NEXTREG(0x07, 3); /* 28MHz */
    printf("net test %s %s: %s:%d%s\n", __DATE__, __TIME__, NT_HOST, NT_PORT, NT_PATH);
    r = zxnet_open(NT_NOFAST ? 115200UL : NT_BAUD);
    if (r == ZXNET_NO_MODULE)
        fail("the module does not answer AT");
    printf("module: %s\nbaud: %lu\n", r == ZXNET_OK ? "has an address" : "no address (WiFi not set up?)",
           (unsigned long)zxnet_baud());
    nt_mark();
    h = esx_f_open(NT_OUT, ESX_MODE_W | ESX_MODE_OPEN_CREAT_TRUNC);
    if (errno)
        fail("cannot create " NT_OUT);
    if (NT_START)
        esx_f_seek(h, NT_START, ESX_SEEK_SET);
    job.host = NT_HOST;
    job.port = NT_PORT;
    job.path = NT_PATH;
    job.buf = buf;
    job.bufsize = sizeof(buf);
    job.write = write_chunk;
    job.start = NT_START;
    job.total = 0;
    job.progress = progress;
    job.note = note;
    t0 = FRAMES;
    r = zxnet_download(&job);
    esx_f_close(h);
    nt_mark();
    if (r != ZXNET_OK)
        fail(zxnet_why());
    t0 = FRAMES - t0;
    printf("frames: connect %lu, request %lu, card %lu\n", zxnet_stats.connect, zxnet_stats.request,
           zxnet_stats.card);
    {
        uint8_t hz = (ZXN_READ_REG(0x05) & 4) ? 60 : 50;
        printf("DONE %lu bytes, %u frames at %uHz: %lu bytes a second\n", (unsigned long)job.start, t0, hz,
               t0 ? (unsigned long)(job.start - NT_START) * hz / t0 : 0UL);
    }
    zxnet_close();
    for (;;)
        intrinsic_halt();
}
