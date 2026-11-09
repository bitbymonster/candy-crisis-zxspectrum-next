; draw.c's two thirds: floor(2v / 3) for v from -768 to 767, exact, without a division.
; w = 2v + 1536 (0-3071, a multiple of 3 added: 1536 / 3 = 512); floor(w / 3) is
; w x 2731 / 8192 (2731 / 8192 is 1/24576 over a third: exact for w below 8192), the
; product (24 bits) made of the Z80N's 8x8 multiplies, and 512 taken off.
; (Checked against floor(2v / 3) for every v in the range.)

        SECTION code_user
        PUBLIC  _two_thirds

; int16_t two_thirds(int16_t v) __z88dk_fastcall: v in HL, the result in HL
_two_thirds:
        add     hl, hl
        ld      de, 1536
        add     hl, de          ; w: H 0-11
        ld      b, h
        ld      c, l
        ld      d, l
        ld      e, 0xab
        mul     d, e            ; L x 0xAB
        ld      l, d
        ld      h, 0            ; (its low byte below the 8 bits dropped)
        ld      d, c
        ld      e, 0x0a
        mul     d, e            ; L x 0x0A
        add     hl, de
        ld      d, b
        ld      e, 0xab
        mul     d, e            ; H x 0xAB
        add     hl, de
        ld      d, b
        ld      e, 0x0a
        mul     d, e            ; H x 0x0A, x 256
        ld      a, e
        add     a, h
        ld      h, a            ; the product / 256 (at most 32.8K)
        ex      de, hl
        ld      b, 5
        bsrl    de, b           ; / 8192 in all
        ex      de, hl
        ld      de, -512
        add     hl, de
        ret

