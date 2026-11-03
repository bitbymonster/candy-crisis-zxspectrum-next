/* LZSA2 raw blocks, unpacked on the host (lzsa2.c; on the Next, unlzsa2.asm) */
#ifndef LZSA2_H
#define LZSA2_H

#include <stdint.h>

void lzsa2_unpack(const uint8_t *src, uint8_t *out);

#endif
