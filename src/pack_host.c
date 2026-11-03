/* The data pack (pack.h), for the host build: pack.bin from the current directory, or
 * $CC_PACK. */
#include "pack.h"

#include <stdio.h>
#include <stdlib.h>

static FILE *s_f;

int pack_init(void)
{
    const char *path = getenv("CC_PACK");
    if (!path)
        path = "pack.bin";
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
