;; glow.c's glow_lut and glow_range in Z80 code (the Z80N's mul).  The C beside them in glow.c
;; (glow_lut, and OpponentGlow's loop for the host) is their specification, which the host build
;; runs.
;
; A table (32 bytes) gives the palette bytes' parts for the face's 8 levels of each channel:
;   [0..7]    red, as the bits it makes of the first byte: level << 5
;   [8..15]   green: level << 2
;   [16..23]  blue's high two bits: level >> 1
;   [24..31]  blue's low bit: level & 1 (the second byte)
; so an entry's two bytes are table[r] | table[8 + g] | table[16 + b], and table[24 + b].
;
; glow_lut(p): fills p->lut for the three channels (red, green, blue) and the 8 levels n of each:
; the level as 8 bits (n * 255 / 7), blended towards p->to[channel] by p->wg / 256 if wg is not
; 0, then towards the panic's yellow (255, 255, 181) by p->wp / 256 if wp is not 0, and back to 3
; bits ((v * 7 + 127) / 255).  A blend is c + ((to - c) * w >> 8), or c - (((c - to) * w + 255)
; >> 8): the same as (c * (256 - w) + to * w) >> 8.
; It also keeps the levels as they are after the glow's blend and before the panic's, 8 bits
; each, in p->mid[c * 8 + n] (MIDBUF), for glow_panic.
; Fastcall: p in HL (the struct in glow.c: lut[32], to[3], wg, wp, two bytes of scratch, src, n,
; tint, lutp, idxp, midp, mid[24]).  wg and wp are at most 192.
;
; glow_panic(p): p->lut as glow_lut makes it with p->wp, but from the 8-bit levels at p->midp
; (a glow's mid, kept) instead of from the screen's: the panic's blend and the back to 3 bits
; only.  Fastcall: p in HL.
;
; glow_range(p): the palette's next p->n entries (NR 0x40 and 0x43 set by the caller), two bytes
; each.  p->tint 0: from p->src as the screen's (the byte, and bit 0 of the next).  Else from the
; table at p->lutp, by p->idxp: three bytes an entry, each the low byte of the table's slot
; (SLOT) plus the index (0..23: red's, 8 + green's, 16 + blue's); the table is copied to the slot
; first, for the loop to need no base but a high byte.
; Fastcall: p in HL.  Uses the shadow registers (the music's interrupt keeps them).
;
; In bank 19, with glow.c.

        SECTION BANK_19

        PUBLIC  _glow_lut, _glow_range, _glow_panic

        DEFC    TO = 32
        DEFC    WG = 35
        DEFC    WP = 36
        DEFC    S_TO = 37
        DEFC    S_Y = 38
        DEFC    SRC = 39
        DEFC    N = 41
        DEFC    TINT = 42
        DEFC    LUTP = 43
        DEFC    IDXP = 45
        DEFC    MIDP = 47
        DEFC    MIDBUF = 49
        DEFC    SLOT = 0x3780           ; (glow.c TAB_SLOT: GLOW_TAB_PAGE at MMU1; 32-aligned)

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
        push    af                      ; (the level so far, kept for glow_panic)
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
        ld      de, MIDBUF
        add     hl, de
        pop     af
        ld      (hl), a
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
        ld      e, a                    ; (E: kept)
        ld      a, c
        add     a, a
        add     a, a
        add     a, a
        add     a, b
        ld      d, 0
        push    ix
        pop     hl
        add     hl, a                   ; HL: the table's byte c * 8 + n
        ld      a, c
        or      a
        ld      a, e
        jr      z, red
        dec     c
        jr      z, green
        inc     c                       ; (blue: the high bits at 16 + n, the low bit at 24 + n)
        srl     a
        ld      (hl), a
        ld      a, e
        and     1
        ld      de, 8
        add     hl, de
        ld      (hl), a
        jr      stored
red:
        rrca
        rrca
        rrca
        and     0xe0                    ; (level << 5)
        ld      (hl), a
        jr      stored
green:
        inc     c
        add     a, a
        add     a, a                    ; (level << 2)
        ld      (hl), a
stored:
        inc     b
        ld      a, b
        cp      8
        jr      c, level
        inc     c
        ld      a, c
        cp      3
        jp      c, chan
        pop     ix
        ret

_glow_panic:
        push    ix
        push    hl
        pop     ix
        exx
        ld      l, (ix + MIDP)
        ld      h, (ix + MIDP + 1)      ; HL': the levels
        push    ix
        pop     de                      ; DE': where the table goes
        exx
        ld      c, 0                    ; C: the channel
pchan:
        ld      a, c
        cp      2
        ld      a, 255
        jr      nz, pyel
        ld      a, 181
        exx
        ld      a, e                    ; (blue: first its 3-bit levels at 24 + n)
        add     a, 8
        ld      e, a
        jr      nc, pnc
        inc     d
pnc:
        exx
        ld      a, 181
pyel:
        ld      (ix + S_Y), a
        ld      b, 8
plevel:
        exx
        ld      a, (hl)
        inc     hl
        exx
        ld      l, (ix + WP)
        ld      h, (ix + S_Y)
        call    mix
        ld      d, a                    ; (down to 3 bits, as in glow_lut)
        ld      e, 7
        mul     d, e
        ld      hl, 127
        add     hl, de
        ld      e, h
        ld      d, 0
        add     hl, de
        inc     hl
        ld      a, h
        ld      e, a
        ld      a, c
        or      a
        ld      a, e
        jr      z, pred
        dec     c
        jr      z, pgreen
        inc     c
        jr      pstore                  ; (blue: the 3-bit level, split below)
pred:
        rrca
        rrca
        rrca
        and     0xe0
        jr      pstore
pgreen:
        inc     c
        add     a, a
        add     a, a
pstore:
        exx
        ld      (de), a
        inc     de
        exx
        djnz    plevel
        inc     c
        ld      a, c
        cp      3
        jp      c, pchan
        push    ix                      ; (blue's 3-bit levels at 24 + n: high bits to 16 + n, low bit stays)
        pop     hl
        ld      de, 24
        add     hl, de
        push    ix
        pop     de
        ld      a, 16
        add     a, e
        ld      e, a
        jr      nc, pnc2
        inc     d
pnc2:
        ld      b, 8
pfix:
        ld      a, (hl)
        ld      c, a
        and     1
        ld      (hl), a
        ld      a, c
        srl     a
        ld      (de), a
        inc     hl
        inc     de
        djnz    pfix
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

_glow_range:
        push    ix
        push    hl
        pop     ix
        ld      a, (ix + TINT)
        or      a
        jr      nz, tinted
        ld      e, (ix + SRC)
        ld      d, (ix + SRC + 1)       ; DE: the source
        ld      bc, 0x243b
        ld      a, 0x44
        out     (c), a                  ; (the palette's register selected for the run)
        ld      bc, 0x253b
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
        ld      l, (ix + LUTP)
        ld      h, (ix + LUTP + 1)
        ld      de, SLOT
        ld      bc, 32
        ldir                            ; (the table to its slot)
        ld      e, (ix + IDXP)
        ld      d, (ix + IDXP + 1)      ; DE: the indices
        ld      bc, 0x243b
        ld      a, 0x44
        out     (c), a                  ; (the palette's register selected for the run)
        ld      a, (ix + N)
        exx
        ld      bc, 0x253b              ; (shadow: the port, D' the partial byte, E' the count)
        ld      e, a
        exx
        ld      h, SLOT >> 8
entry:
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (hl)                 ; red
        exx
        ld      d, a
        exx
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (hl)                 ; green
        exx
        or      d
        ld      d, a
        exx
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (hl)                 ; blue's high bits
        exx
        or      d
        out     (c), a                  ; (the first byte)
        exx
        set     3, l                    ; (24 + the level: blue's low bit)
        ld      a, (hl)
        exx
        out     (c), a                  ; (the second)
        dec     e
        exx
        jr      nz, entry
        pop     ix
        ret

s_up3:
        DEFB    0, 36, 72, 109, 145, 182, 218, 255
