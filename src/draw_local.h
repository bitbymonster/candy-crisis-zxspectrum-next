/* What draw.c shares with draw_column.c (in a bank of its own on the Next: main memory is full) */
#ifndef DRAW_LOCAL_H
#define DRAW_LOCAL_H

#include <stdint.h>

/* floor(2v / 3) (draw.c; on the Next draw_asm.asm) */
#ifdef __SDCC
int16_t two_thirds( int16_t v ) __z88dk_fastcall;
#else
int16_t two_thirds( int16_t v );
#endif
/* A blob's palette (draw.c) */
uint8_t draw_blob_pal( int blob, int charred );

#endif
