; The blobs of a bouncing column (src/game/grays.c Bounce) as tiles, in Z80N code: the loop there
; and draw_column.c DrawColumnBlob for each, which in C cost ~5K cycles a blob.  The C is the
; specification (the host build runs it; tools/screen_check.py compares the two pictures).
;
; draw_column_tiles(): dc_count blobs, from the column's cell at dc_grid (dc_suction, dc_charred
; the same cell's) upwards, the first's rect's top dc_top (24-pixel board coordinates), each next
; one kBlobVertSize up less dc_gain hundredths of a pixel (dc_frac the hundredths so far): each
; cell's
;   kGray            the gray's tiles (dc_tile_gray + dc_blink * 4), palette dc_pal_grays
;   kBlob..kBlob7    the blob's (dc_tile_blob + state * 4), state its suction, but kSquish for
;                    kNoSuction while dc_gain > 300 - or, dc_mode 1 (victory.c DropLosers), its
;                    suction & kUpDown, kDying if that is 0; its colour's palette, + dc_pal_charred while
;                    its charring is strong (draw.c draw_blob_pal)
;   else             nothing
; at its rect's top snapped to the tile grid: tile row (dc_row_add + two_thirds(top - 24)) >> 3
; of the column whose row 0 entry is at dc_entry (in bank 5, mapped at 0x4000 meanwhile).  The
; top for the next cell up in HL.  First, dc_clear_rows rows of two tiles blank from the entry at
; dc_clear (draw_column.c: SurfaceDrawBoard's clearing).  (TILE_BLANK, palette 0: both bytes 0.)
;
; In bank 21 with its variables, which must be above 0x6000 (it maps bank 5 over 0x4000-0x5fff):
; tools/check_next_map.py checks.

        SECTION BANK_21

        PUBLIC  _draw_column_tiles, _draw_column_tiles_end, _draw_falling_grays_end
        PUBLIC  _dc_grid, _dc_suction, _dc_charred, _dc_count, _dc_blink, _dc_gain, _dc_top
        PUBLIC  _dc_frac, _dc_entry, _dc_tile_blob, _dc_tile_gray, _dc_row_add, _dc_pal_grays
        PUBLIC  _dc_pal_charred, _dc_clear, _dc_clear_rows, _dc_mode
        EXTERN  _two_thirds

        DEFC    GRAY = 10               ; (kGray)
        DEFC    SQUISH = 17             ; (kSquish)
        DEFC    UP_DOWN = 5             ; (kUpDown)
        DEFC    DYING = 16              ; (kDying)
        DEFC    COLS2 = 80              ; (a tile row's entries: TILEMAP_COLS * 2)

_draw_column_tiles:
        ld      bc, 0x243b              ; (MMU2 as it was, for after)
        ld      a, 0x52
        out     (c), a
        inc     b
        in      a, (c)
        ld      (mmu2), a
        nextreg 0x52, 10                ; bank 5's first page: the tilemap
        ld      a, (_dc_clear_rows)
        or      a
        jr      z, cleared
        ld      b, a
        ld      hl, (_dc_clear)
        ld      de, COLS2 - 3
        xor     a
clear:
        ld      (hl), a
        inc     hl
        ld      (hl), a
        inc     hl
        ld      (hl), a
        inc     hl
        ld      (hl), a
        add     hl, de
        djnz    clear
cleared:
        ld      a, (_dc_count)
        or      a
        jp      z, done
blob:
        ld      hl, (_dc_grid)
        ld      a, (hl)
        cp      GRAY
        jr      nz, colour
        ld      a, (_dc_blink)          ; a gray
        ld      l, a
        ld      h, 0
        add     hl, hl
        add     hl, hl
        ld      de, (_dc_tile_gray)
        add     hl, de
        ld      (tile), hl
        ld      a, (_dc_pal_grays)
        jr      draw
colour:
        dec     a
        cp      7
        jp      nc, next                ; (not a blob: nothing drawn)
        ld      (pal), a                ; (its colour's palette)
        ld      hl, (_dc_charred)       ; charred strongly: (c & 0x0F) && (c & 0xF0) >= 0x60
        ld      a, (hl)
        ld      b, a
        and     0x0f
        jr      z, not_charred
        ld      a, b
        and     0xf0
        cp      0x60
        jr      c, not_charred
        ld      a, (_dc_pal_charred)
        ld      b, a
        ld      a, (pal)
        add     a, b
        ld      (pal), a
not_charred:
        ld      hl, (_dc_suction)
        ld      b, (hl)
        ld      a, (_dc_mode)
        or      a
        jr      z, bounce_state
        ld      a, b                    ; (DropLosers: suction & kUpDown, or kDying)
        and     UP_DOWN
        jr      nz, state
        ld      a, DYING
        jr      state
bounce_state:
        ld      a, b
        or      a
        jr      nz, state
        ld      hl, (_dc_gain)          ; (kNoSuction: squished while gain > 300)
        ld      de, 301
        or      a
        sbc     hl, de
        jr      c, state
        ld      a, SQUISH
state:
        ld      l, a
        ld      h, 0
        add     hl, hl
        add     hl, hl
        ld      de, (_dc_tile_blob)
        add     hl, de
        ld      (tile), hl
        ld      a, (pal)
draw:
        add     a, a                    ; (the palette, to the attribute's top 4 bits)
        add     a, a
        add     a, a
        add     a, a
        ld      (pal), a
        ; the entry: dc_entry + row * COLS2
        ld      hl, (_dc_top)
        ld      de, -24
        add     hl, de
        call    _two_thirds
        ld      a, (_dc_row_add)
        add     a, l                    ; (at most 44 + 176: a byte)
        rrca
        rrca
        rrca
        and     0x1f
        ld      d, a
        ld      e, COLS2
        mul     d, e
        ld      hl, (_dc_entry)
        add     hl, de                  ; HL: the top left tile's entry
        ; its four tiles: t, t + 1 the top, t + 2, t + 3 below
        ld      de, (tile)
        ld      a, (pal)
        ld      b, a
        ld      (hl), e
        inc     hl
        ld      a, d
        or      b
        ld      (hl), a
        inc     hl
        inc     de
        ld      (hl), e
        inc     hl
        ld      a, d
        or      b
        ld      (hl), a
        inc     de
        ld      a, COLS2 - 3
        add     hl, a
        ld      (hl), e
        inc     hl
        ld      a, d
        or      b
        ld      (hl), a
        inc     hl
        inc     de
        ld      (hl), e
        inc     hl
        ld      a, d
        or      b
        ld      (hl), a
next:
        ; the next cell up, and its rect's top: kBlobVertSize up, less gain hundredths
        ld      hl, (_dc_grid)
        dec     hl
        ld      (_dc_grid), hl
        ld      hl, (_dc_suction)
        dec     hl
        ld      (_dc_suction), hl
        ld      hl, (_dc_charred)
        dec     hl
        ld      (_dc_charred), hl
        ld      hl, (_dc_top)
        ld      de, -24
        add     hl, de
        ld      a, (_dc_gain)           ; (gain at most 400: frac + gain fits 16 bits)
        ld      e, a
        ld      a, (_dc_gain + 1)
        ld      d, a
        ld      a, (_dc_frac)
        add     de, a                   ; DE: frac + gain
frac:
        ld      a, d                    ; while it is 100 or more, a pixel
        or      a
        jr      nz, frac_sub
        ld      a, e
        cp      100
        jr      c, frac_done
frac_sub:
        ex      de, hl
        ld      bc, -100
        add     hl, bc
        ex      de, hl
        inc     hl
        jr      frac
frac_done:
        ld      (_dc_frac), a
        ld      (_dc_top), hl
        ld      hl, _dc_count
        dec     (hl)
        jp      nz, blob
done:
        ld      a, (mmu2)
        nextreg 0x52, a
        ld      hl, (_dc_top)
        ret

_dc_grid:       defw    0
_dc_suction:    defw    0
_dc_charred:    defw    0
_dc_gain:       defw    0
_dc_top:        defw    0
_dc_entry:      defw    0
_dc_tile_blob:  defw    0
_dc_tile_gray:  defw    0
_dc_count:      defb    0
_dc_blink:      defb    0
_dc_frac:       defb    0
_dc_row_add:    defb    0
_dc_pal_grays:  defb    0
_dc_pal_charred: defb   0
_dc_clear:      defw    0
_dc_clear_rows: defb    0
_dc_mode:       defb    0
tile:           defw    0
pal:            defb    0
mmu2:           defb    0
_draw_column_tiles_end:

; draw_falling_grays(): fg_count grays falling in a column, from fg_rect (its rect's top: the
; first one's bottom) upwards, as grays.c DropGrays draws them: each rect kBlobVertSize up, then
; CleanSpriteArea( fg_player, rect ) (draw_asm.asm DrawCleanSprites) and SurfaceDrawAlpha( rect,
; kGray, kLight, kGrayNoBlink ) on the sprite surface: a sprite added (draw.c s_draw,
; s_add_sprite: pattern fg_pattern, palette fg_pal, none past SPRITES_A_BOARD) - or, if the board's
; picture has been drawn on the sprite surface this frame (draw.c s_redrawn: within it, tiles),
; draw.c's own way (DrawGrayChunk).  fg_rect is left at the last one's.  The cleaning only if
; fg_clean (draw_column.c: if not, it would take nothing off).

        PUBLIC  _draw_falling_grays, _fg_rect, _fg_player, _fg_count, _fg_pattern, _fg_pal, _fg_clean
        EXTERN  _DrawCleanSprites, _DrawGrayChunk, _draw_redrawing, _draw_sprites, _draw_sprite_count

        DEFC    SPRITES_A_BOARD = 32

_draw_falling_grays:
        ld      a, (_fg_count)
        or      a
        ret     z
fg_loop:
        ld      hl, (_fg_rect)          ; up a blob: top - 24, bottom its top + 24
        ld      de, -24
        add     hl, de
        ld      (_fg_rect), hl
        ld      de, 24
        add     hl, de
        ld      (_fg_rect + 4), hl
        ld      a, (_fg_clean)
        or      a
        jr      z, fg_cleaned
        ld      hl, _fg_rect            ; DrawCleanSprites( player, &rect )
        push    hl
        ld      hl, (_fg_player)
        push    hl
        call    _DrawCleanSprites
        pop     hl
        pop     hl
fg_cleaned:
        ld      hl, _draw_redrawing     ; the board drawn on the sprite surface: draw.c's way
        ld      a, (_fg_player)
        add     hl, a
        ld      a, (hl)
        or      a
        jr      z, fg_sprite
        ld      hl, 0                   ; DrawGrayChunk( player, &rect, kGrayNoBlink )
        push    hl
        ld      hl, _fg_rect
        push    hl
        ld      hl, (_fg_player)
        push    hl
        call    _DrawGrayChunk
        pop     hl
        pop     hl
        pop     hl
        jr      fg_next
fg_sprite:
        ld      hl, _draw_sprite_count
        ld      a, (_fg_player)
        add     hl, a
        ld      a, (hl)
        cp      SPRITES_A_BOARD
        jr      nc, fg_next             ; (the list full)
        inc     (hl)
        ld      d, a                    ; the new one: draw_sprites[player][count]
        ld      e, 10
        mul     d, e
        ld      hl, _draw_sprites
        add     hl, de
        ld      a, (_fg_player)
        or      a
        jr      z, fg_p0
        ld      de, 320
        add     hl, de
fg_p0:
        ex      de, hl
        ld      hl, _fg_rect
        ld      bc, 8
        ldir
        ex      de, hl
        ld      a, (_fg_pattern)
        ld      (hl), a
        inc     hl
        ld      a, (_fg_pal)
        ld      (hl), a
fg_next:
        ld      hl, _fg_count
        dec     (hl)
        jr      nz, fg_loop
        ret

_fg_rect:       defs    8               ; (MRect: top, left, bottom, right)
_fg_player:     defw    0
_fg_count:      defb    0
_fg_pattern:    defb    0
_fg_pal:        defb    0
_fg_clean:      defb    0
_draw_falling_grays_end:
