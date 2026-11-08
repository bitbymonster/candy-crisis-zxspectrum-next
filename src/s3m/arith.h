/* 32-bit multiply and divide for the replayer and the mixer: on the Next in asm (mix.asm),
 * as sdcc's library takes thousands of cycles for each; in the host build, C's.
 *
 * udiv32(n, d) is the long division of g_udiv_rem:n by d (g_udiv_rem must be less than d,
 * and is normally 0): the quotient, with the remainder left in g_udiv_rem. */
#ifndef ARITH_H
#define ARITH_H

#include <stdint.h>

extern uint16_t g_udiv_rem;

#ifdef __Z88DK_ZXNEXT__
uint32_t umul16(uint16_t a, uint16_t b) __z88dk_callee;
uint32_t udiv32(uint32_t n, uint16_t d) __z88dk_callee;
#else
static inline uint32_t umul16(uint16_t a, uint16_t b)
{
    return (uint32_t)a * b;
}

static inline uint32_t udiv32(uint32_t n, uint16_t d)
{
    uint64_t x = (uint64_t)g_udiv_rem << 32 | n;
    g_udiv_rem = (uint16_t)(x % d);
    return (uint32_t)(x / d);
}
#endif

#endif
