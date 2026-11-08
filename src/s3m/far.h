/* Far memory: the song (patterns and samples) by 21-bit linear address, in the Next's 8K pages
 * from FAR_FIRST_PAGE up; the host build has a plain array. */
#ifndef FAR_H
#define FAR_H

#include <stdint.h>

#define FAR_FIRST_PAGE 56 /* (candycrisis: ../next_mem.h) */
#define FAR_BASE ((uint32_t)FAR_FIRST_PAGE << 13)

#ifdef __Z88DK_ZXNEXT__
/* Maps the 16K from lin's page into MMU6-7 (0xc000-0xffff) and returns lin's address there:
 * good for at least 8K from lin. */
uint8_t *far_map(uint32_t lin) __z88dk_fastcall; /* (mix.asm) */
/* lin's page alone at MMU7 (0xe000-0xffff), for the overlay at MMU6 (next_mem.h): lin there */
uint8_t *far_map7(uint32_t lin) __z88dk_fastcall;
#else
extern uint8_t *g_far; /* (the host build's, from FAR_BASE) */
#define far_map(lin) (g_far + ((lin)-FAR_BASE))
#endif

/* The end of the far memory there is (the host build: as a 2MB Next's) */
extern uint32_t g_far_top;

#endif
