/* tools/s3m_prep.py --check: the game's S3M loader (src/s3m/s3m_load.c), on the host, on one file:
 * its song_t and the far memory it filled, written to a file, to compare a prepared song's with
 * its original's.  Usage: s3m_load_dump FILE.s3m OUT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "s3m.h"
#include "io.h"
#include "far.h"
song_t song;
uint8_t *g_far;
uint32_t g_far_top;
static FILE *s_f;
static const char *s_name;
bool io_open(const char *n) { (void)n; s_f = fopen(s_name, "rb"); return s_f != NULL; }
void io_close(void) { fclose(s_f); }
uint16_t io_read(void *d, uint16_t n) { return (uint16_t)fread(d, 1, n, s_f); }
bool io_seek(uint32_t p) { return fseek(s_f, p, SEEK_SET) == 0; }
uint32_t io_size(void) { long c = ftell(s_f); fseek(s_f, 0, SEEK_END); long n = ftell(s_f); fseek(s_f, c, SEEK_SET); return n; }
#include "s3m_load.c"
int main(int argc, char **argv)
{
    s_name = argv[1];
    g_far_top = 224UL << 13;
    g_far = calloc(1, g_far_top - FAR_BASE);
    const char *e = s3m_load("");
    if (e) { fprintf(stderr, "%s\n", e); return 1; }
    FILE *o = fopen(argv[2], "wb");
    /* (the instruments, less their far addresses compared by content below) */
    fwrite(&song, sizeof song, 1, o);
    fwrite(g_far, 1, s_lin - FAR_BASE, o);
    fclose(o);
    return 0;
}
