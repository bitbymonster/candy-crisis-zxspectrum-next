;; A 32-bit number as BCD digits, in Z80 assembly, for the port's drawing of numbers (draw.c's
;; panels, game.c's PortFormatInt on the Next).  The C in draw.c (bcd_u32, the host's) is its
;; specification; tools/z80_check.sh links this with the game's code (PortFormatInt).

        SECTION code_compiler
; bcd_u32(n): n (DEHL, fastcall) as ten BCD digits into g_bcd (5 bytes, the lowest two digits
; first: draw.c).  Each of n's 32 bits, from the top, shifted into the BCD number, which is
; doubled a byte at a time with DAA (the bit as the first carry): about 6000 cycles, where
; sdcc's ten 32-bit divisions by 10 took 50000.
        PUBLIC  _bcd_u32
_bcd_u32:
        ld      (bcd_n), hl
        ld      (bcd_n + 2), de
        xor     a
        ld      hl, _g_bcd
        ld      b, 5
bcd_clear:
        ld      (hl), a
        inc     hl
        djnz    bcd_clear
        ld      c, 32
bcd_bit:
        ld      hl, bcd_n               ; n shifted left: its top bit into the carry
        sla     (hl)
        inc     hl
        rl      (hl)
        inc     hl
        rl      (hl)
        inc     hl
        rl      (hl)
        ld      hl, _g_bcd              ; the BCD number doubled, and the bit added
        ld      b, 5
bcd_byte:
        ld      a, (hl)
        adc     a, a
        daa
        ld      (hl), a
        inc     hl
        djnz    bcd_byte
        dec     c
        jr      nz, bcd_bit
        ret


        SECTION bss_compiler
        PUBLIC  _g_bcd
_g_bcd: defs    5                       ; (the lowest two digits first)
bcd_n:  defs    4
