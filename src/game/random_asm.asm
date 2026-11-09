;; random.c's generator in Z80N assembly (its multiplications with mul, not sdcc's 32-bit library
;; calls): the C in random.c is its specification, which the host build runs; tools/z80_check.sh
;; checks this against the original.  In random.c's bank (22) on the Next.
;
; port_random(): internalRandomSeed = internalRandomSeed * 1103515245 + 12345 (mod 2^32), and
; (internalRandomSeed >> 16) & 0x7fff in HL (random.c internalRandom).
;
; port_random_before(what): ( port_random() * what ) >> 15 in HL, for what 0..32767
; (random.c RandomBefore).  Fastcall: what in HL.
;
; The seed's low 32 bits of s * m, s = sH:sL and m = 0x41C6:0x4E6D in 16-bit halves: sL * 0x4E6D
; in full, and the low 16 bits of sH * 0x4E6D and of sL * 0x41C6 added to its high half.  Each
; 8 x 8 product: mul d, e (DE = D * E).  HL holds the low half, BC the high.

        SECTION BANK_22

        PUBLIC  _port_random, _port_random_before
        EXTERN  _internalRandomSeed

        DEFC    S0 = _internalRandomSeed
        DEFC    S1 = _internalRandomSeed + 1
        DEFC    S2 = _internalRandomSeed + 2
        DEFC    S3 = _internalRandomSeed + 3

_port_random:
        ; sL * 0x4E6D: s0 * 0x6D, then (s0 * 0x4E + s1 * 0x6D) << 8, then s1 * 0x4E << 16
        ld      a, (S0)
        ld      d, a
        ld      e, 0x6d
        mul     d, e
        ex      de, hl                  ; HL = s0 * 0x6D
        ld      bc, 0
        ld      a, (S0)
        ld      d, a
        ld      e, 0x4e
        mul     d, e
        call    mid                     ; (C:H) += DE
        ld      a, (S1)
        ld      d, a
        ld      e, 0x6d
        mul     d, e
        call    mid
        ld      a, (S1)
        ld      d, a
        ld      e, 0x4e
        mul     d, e
        call    high                    ; BC += DE
        ; + the low 16 bits of sH * 0x4E6D: s2 * 0x6D, and the low bytes of s2 * 0x4E, s3 * 0x6D
        ; to the high byte
        ld      a, (S2)
        ld      d, a
        ld      e, 0x6d
        mul     d, e
        call    high
        ld      a, (S2)
        ld      d, a
        ld      e, 0x4e
        mul     d, e
        ld      a, b
        add     a, e
        ld      b, a
        ld      a, (S3)
        ld      d, a
        ld      e, 0x6d
        mul     d, e
        ld      a, b
        add     a, e
        ld      b, a
        ; + the low 16 bits of sL * 0x41C6: s0 * 0xC6, and the low bytes of s0 * 0x41, s1 * 0xC6
        ld      a, (S0)
        ld      d, a
        ld      e, 0xc6
        mul     d, e
        call    high
        ld      a, (S0)
        ld      d, a
        ld      e, 0x41
        mul     d, e
        ld      a, b
        add     a, e
        ld      b, a
        ld      a, (S1)
        ld      d, a
        ld      e, 0xc6
        mul     d, e
        ld      a, b
        add     a, e
        ld      b, a
        ; + 12345
        ld      de, 12345
        add     hl, de
        jr      nc, no_carry
        inc     bc
no_carry:
        ld      (S0), hl
        ld      (S2), bc
        ld      h, b
        ld      l, c
        res     7, h
        ret

; (C:H) += DE, the carry into B
mid:
        ld      a, h
        add     a, e
        ld      h, a
        ld      a, c
        adc     a, d
        ld      c, a
        ret     nc
        inc     b
        ret

; BC += DE
high:
        ld      a, c
        add     a, e
        ld      c, a
        ld      a, b
        adc     a, d
        ld      b, a
        ret

_port_random_before:
        push    hl                      ; (what)
        call    _port_random
        pop     de
        ; r * w, 32 bits (both under 0x8000: r = rh:rl, w = wh:wl), into BC:HL
        ld      b, h                    ; (r)
        ld      c, l
        push    de                      ; (w)
        ld      a, c
        ld      d, a                    ; rl * wl
        mul     d, e
        ex      de, hl                  ; HL = rl * wl
        ex      (sp), hl                ; HL = w, the product kept
        push    hl
        ld      d, b                    ; rh * wh
        ld      e, h
        mul     d, e
        ld      (rh_wh), de
        pop     hl
        push    hl
        ld      d, b                    ; rh * wl
        ld      e, l
        mul     d, e
        ld      (rh_wl), de
        pop     hl
        ld      d, c                    ; rl * wh
        ld      e, h
        mul     d, e
        ld      hl, (rh_wl)
        add     hl, de                  ; the middle (17 bits: the carry)
        ld      a, 0
        adc     a, a
        ex      de, hl                  ; DE = the middle
        pop     hl                      ; HL = rl * wl
        ld      bc, (rh_wh)
        ; BC:HL = rh*wh << 16 + middle << 8 + rl*wl
        push    af
        ld      a, h
        add     a, e
        ld      h, a
        ld      a, c
        adc     a, d
        ld      c, a
        jr      nc, bf_nc
        inc     b
bf_nc:
        pop     af
        add     a, b                    ; (the middle's 17th bit, to bit 24)
        ld      b, a
        ; >> 15: (BC:HL << 1) >> 16
        add     hl, hl
        rl      c
        rl      b
        ld      h, b
        ld      l, c
        ret

        SECTION bss_compiler
rh_wh:  defw    0
rh_wl:  defw    0
