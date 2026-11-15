;; glow.c's glow_lut in Z80 code (the Z80N's mul).  The C beside it in glow.c (s_build) is its
;; specification, which the host build runs.
;
; glow_lut(p): fills p->lut[channel * 8 + n], for the three channels (red, green, blue) and the
; face's 8 levels n of each: the level as 8 bits (n * 255 / 7), blended towards p->to[channel] by
; p->wg / 256 if wg is not 0, then towards the panic's yellow (255, 255, 181) by p->wp / 256 if
; wp is not 0, and back to 3 bits ((v * 7 + 127) / 255).  A blend is c + ((to - c) * w >> 8), or
; c - (((c - to) * w + 255) >> 8): the same as (c * (256 - w) + to * w) >> 8.
; Fastcall: p in HL (the struct in glow.c: lut[24], to[3], wg, wp, then two bytes of scratch, src, n,
; tint, two more bytes of scratch, and lutp: the table glow_range reads, which is p->lut or one
; kept elsewhere).
; wg and wp are at most 192.  In bank 19, with glow.c.

        SECTION BANK_19

        PUBLIC  _glow_lut, _glow_range

        DEFC    TO = 24
        DEFC    WG = 27
        DEFC    WP = 28
        DEFC    S_TO = 29
        DEFC    S_Y = 30
        DEFC    SRC = 31
        DEFC    N = 33
        DEFC    TINT = 34
        DEFC    S_B = 35
        DEFC    S_G = 36
        DEFC    LUTP = 37

_glow_lut:
        push    ix
        push    hl
        pop     ix                      ; IX: the struct
        ld      c, 0                    ; C: the channel
chan:
        push    ix
        pop     hl
        ld      de, TO
        add     hl, de
        ld      e, c
        ld      d, 0
        add     hl, de
        ld      a, (hl)
        ld      (ix + S_TO), a          ; (this channel's glow colour)
        ld      a, c
        cp      2
        ld      a, 255
        jr      nz, yel
        ld      a, 181
yel:
        ld      (ix + S_Y), a           ; (and its panic colour)
        ld      b, 0                    ; B: the level
level:
        ld      hl, s_up3
        ld      a, b
        add     hl, a
        ld      a, (hl)                 ; A: the level as 8 bits
        ld      l, (ix + WG)
        inc     l
        dec     l
        jr      z, no_wg
        ld      h, (ix + S_TO)
        call    mix
no_wg:
        ld      l, (ix + WP)
        inc     l
        dec     l
        jr      z, no_wp
        ld      h, (ix + S_Y)
        call    mix
no_wp:
        ld      d, a                    ; (down to 3 bits: x = v * 7 + 127, (x + 1 + (x >> 8)) >> 8)
        ld      e, 7
        mul     d, e
        ld      hl, 127
        add     hl, de
        ld      e, h
        ld      d, 0
        add     hl, de
        inc     hl
        ld      a, h                    ; A: the 3-bit result
        push    af
        ld      a, c
        add     a, a
        add     a, a
        add     a, a
        add     a, b
        ld      e, a
        ld      d, 0
        push    ix
        pop     hl
        add     hl, de
        pop     af
        ld      (hl), a
        inc     b
        ld      a, b
        cp      8
        jr      c, level
        inc     c
        ld      a, c
        cp      3
        jr      c, chan
        pop     ix
        ret

; A: a colour, H: the colour to blend towards, L: the weight.  Result in A; B and C kept.
mix:
        cp      h
        jr      nc, down
        ld      e, a                    ; to > c
        ld      a, h
        sub     e
        ld      d, a                    ; D: to - c
        ld      a, e                    ; A: c
        ld      e, l
        mul     d, e
        add     a, d                    ; + the product's high byte
        ret
down:
        push    af                      ; to <= c
        sub     h
        ld      d, a                    ; D: c - to
        ld      e, l
        mul     d, e
        ld      a, e
        add     a, 255                  ; (carry if the product's low byte is not 0)
        ld      a, d
        adc     a, 0                    ; A: (the product + 255) >> 8
        ld      d, a
        pop     af
        sub     d
        ret

; glow_range(p): the palette's next p->n entries (NR 0x40 and 0x43 set by the caller) from p->src,
; two bytes each as the screen's: written as they are if p->tint is 0, else as the lut's levels
; (red, green and blue, from p->lutp, made from hi >> 5, (hi >> 2) & 7 and ((hi & 3) << 1 | lo & 1)).
; Fastcall: p in HL.
_glow_range:
        push    ix
        push    hl
        pop     ix
        ld      e, (ix + SRC)
        ld      d, (ix + SRC + 1)       ; DE: the source
        ld      bc, 0x243b
        ld      a, 0x44
        out     (c), a                  ; (the palette's register selected for the run)
        ld      bc, 0x253b
        ld      a, (ix + TINT)
        or      a
        jr      nz, tinted
raw:
        ld      a, (de)
        inc     de
        out     (c), a
        ld      a, (de)
        inc     de
        and     1
        out     (c), a
        dec     (ix + N)
        jr      nz, raw
        pop     ix
        ret
tinted:
        ld      a, (de)
        inc     de
        ld      l, a                    ; L: hi
        ld      a, (de)
        inc     de
        and     1
        ld      h, a                    ; H: lo & 1
        push    hl
        ld      a, l                    ; blue: lut[2][(hi & 3) << 1 | lo & 1]
        and     3
        add     a, a
        or      h
        add     a, 16
        ld      l, (ix + LUTP)
        ld      h, (ix + LUTP + 1)
        add     hl, a
        ld      a, (hl)
        ld      (ix + S_B), a
        pop     hl
        push    hl
        ld      a, l                    ; green: lut[1][(hi >> 2) & 7]
        rrca
        rrca
        and     7
        add     a, 8
        ld      l, (ix + LUTP)
        ld      h, (ix + LUTP + 1)
        add     hl, a
        ld      a, (hl)
        ld      (ix + S_G), a
        pop     hl
        ld      a, l                    ; red: lut[0][hi >> 5]
        rlca
        rlca
        rlca
        and     7
        ld      l, (ix + LUTP)
        ld      h, (ix + LUTP + 1)
        add     hl, a
        ld      a, (hl)
        rrca
        rrca
        rrca
        and     0xe0                    ; (r << 5)
        ld      l, a
        ld      a, (ix + S_G)
        add     a, a
        add     a, a
        or      l
        ld      l, a
        ld      a, (ix + S_B)
        srl     a
        or      l
        out     (c), a                  ; (r << 5 | g << 2 | b >> 1)
        ld      a, (ix + S_B)
        and     1
        out     (c), a
        dec     (ix + N)
        jr      nz, tinted
        pop     ix
        ret

s_up3:
        DEFB    0, 36, 72, 109, 145, 182, 218, 255
