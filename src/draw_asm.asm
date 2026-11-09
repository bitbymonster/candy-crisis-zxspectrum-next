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


; draw.c DrawCleanSprites( int player, const MRect *myRect ): the sprites on player's board
; (draw_sprites[player], draw_sprite_count[player]) that meet myRect taken off the list, each
; replaced by the list's last, as the C (draw.c, the host's) does.  Meeting: s.left < m.right,
; m.left < s.right, s.top < m.bottom, m.top < s.bottom, signed: compared unsigned with the top
; bits flipped.  In sdcc's calling convention (the arguments on the stack, the caller's to take
; off); IX kept.

        PUBLIC  _DrawCleanSprites
        EXTERN  _draw_sprites, _draw_sprite_count

        DEFC    SPRITE = 10             ; (draw_local.h Sprite: MRect top, left, bottom, right; 2 bytes)

_DrawCleanSprites:
        push    ix
        ld      hl, 4
        add     hl, sp
        ld      b, (hl)                 ; B: the player
        inc     hl
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a                    ; HL: myRect
        ld      de, cs_m                ; its four, the top bits flipped
        ld      c, 4
cs_copy:
        ld      a, (hl)
        ld      (de), a
        inc     hl
        inc     de
        ld      a, (hl)
        xor     0x80
        ld      (de), a
        inc     hl
        inc     de
        dec     c
        jr      nz, cs_copy
        ld      hl, _draw_sprite_count
        ld      a, b
        add     hl, a
        ld      (cs_count), hl
        ld      d, b                    ; the player's list: x 320 (32 sprites of 10)
        ld      e, 160
        mul     d, e
        ex      de, hl
        add     hl, hl
        ld      de, _draw_sprites
        add     hl, de
        push    hl
        pop     ix                      ; IX: the sprite
        ld      c, 0                    ; C: its index
cs_next:
        ld      hl, (cs_count)
        ld      a, c
        cp      (hl)
        jr      nc, cs_done
        ; s.left < m.right
        ld      l, (ix + 2)
        ld      a, (ix + 3)
        xor     0x80
        ld      h, a
        ld      de, (cs_m + 6)
        or      a
        sbc     hl, de
        jr      nc, cs_keep
        ; m.left < s.right
        ld      e, (ix + 6)
        ld      a, (ix + 7)
        xor     0x80
        ld      d, a
        ld      hl, (cs_m + 2)
        or      a
        sbc     hl, de
        jr      nc, cs_keep
        ; s.top < m.bottom
        ld      l, (ix + 0)
        ld      a, (ix + 1)
        xor     0x80
        ld      h, a
        ld      de, (cs_m + 4)
        or      a
        sbc     hl, de
        jr      nc, cs_keep
        ; m.top < s.bottom
        ld      e, (ix + 4)
        ld      a, (ix + 5)
        xor     0x80
        ld      d, a
        ld      hl, (cs_m + 0)
        or      a
        sbc     hl, de
        jr      nc, cs_keep
        ; taken off: the last in its place (itself, if it is the last), the count one less
        ld      hl, (cs_count)
        dec     (hl)
        ld      d, (hl)                 ; (the new count: the last's index)
        ld      e, SPRITE
        mul     d, e
        ld      a, c                    ; HL: the list's start, from IX less index x 10
        push    de
        ld      d, a
        ld      e, SPRITE
        mul     d, e
        push    ix
        pop     hl
        or      a
        sbc     hl, de
        pop     de
        add     hl, de                  ; HL: the last
        push    ix
        pop     de                      ; DE: this one
        push    bc
        ld      bc, SPRITE
        ldir
        pop     bc
        jr      cs_next                 ; (this index again)
cs_keep:
        inc     c
        ld      de, SPRITE
        add     ix, de
        jr      cs_next
cs_done:
        pop     ix
        ret

        SECTION bss_user
cs_m:           defs    8               ; myRect's top, left, bottom, right, the top bits flipped
cs_count:       defw    0
