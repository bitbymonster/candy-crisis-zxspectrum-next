/* The data pack (pack.h), for the host build: pack.bin from the current directory, or
 * $CC_PACK. */
#include "pack.h"

#include <stdio.h>
#include <stdlib.h>

#include "assets.h"

static FILE *s_f;
uint8_t g_pack_full = 1;
uint8_t g_pack_stale;
uint8_t g_pack_levels = 12;

int pack_init(void)
{
    const char *path = getenv("CC_PACK");
    if (!path)
        path = "pack.bin";
    g_pack_full = getenv("CC_DEMO") == NULL; /* ($CC_DEMO: as if without candy.dat; pack.bin is whole) */
    g_pack_levels = g_pack_full ? 12 : DEMO_LEVELS;
    s_f = fopen(path, "rb");
    if (!s_f) {
        fprintf(stderr, "Cannot open %s (run from the build directory, or set CC_PACK)\n", path);
        return -1;
    }
    return 0;
}

void pack_seek(uint32_t offset)
{
    fseek(s_f, (long)offset, SEEK_SET);
}

void pack_read(void *dst, uint16_t n)
{
    if (fread(dst, 1, n, s_f) != n)
        fprintf(stderr, "pack.bin: short read\n");
}
