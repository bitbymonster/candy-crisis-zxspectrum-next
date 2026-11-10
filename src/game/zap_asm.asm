;; zap.c's scan for the cells KillBlobs draws, in Z80 assembly.  The C in zap.c (s_next_dying) is
;; its specification, which the host build runs (tools/logic_check.sh checks it against the
;; original); tools/z80_check.sh checks this.
;
; zap_next_dying(i): the first cell from i (x * kGridDown + y) of the board at g_zap_grid, with
; its suction at g_zap_suction, that is a blob in its death (kBlob..kBlob7, kInDeath) or a gray
; dying (kGray, kGrayBlink1); CELLS if none.  Fastcall: i in L, the result in L.

        SECTION code_compiler

        PUBLIC  _zap_next_dying
        EXTERN  _g_zap_grid, _g_zap_suction

        DEFC    CELLS = 78              ; (kGridAcross * kGridDown)
        DEFC    GRAY = 10               ; (kGray)
        DEFC    IN_DEATH = 37           ; (kInDeath)
        DEFC    GRAY_BLINK1 = 1         ; (kGrayBlink1)

_zap_next_dying:
        ld      a, l
        cp      CELLS
        jr      nc, none
        ld      b, a                    ; B: the cell
        ld      e, a
        ld      d, 0
        ld      hl, (_g_zap_suction)
        add     hl, de
        push    hl
        ld      hl, (_g_zap_grid)
        add     hl, de
        ex      de, hl                  ; DE: its grid's byte
        pop     hl                      ; HL: its suction's
cell:
        ld      a, (de)
        cp      GRAY
        jr      z, gray
        dec     a                       ; (kBlob..kBlob7: 0..6)
        cp      7
        jr      nc, next
        ld      a, (hl)
        cp      IN_DEATH
        jr      z, found
        jr      next
gray:
        ld      a, (hl)
        cp      GRAY_BLINK1
        jr      z, found
next:
        inc     de
        inc     hl
        inc     b
        ld      a, b
        cp      CELLS
        jr      c, cell
found:
        ld      l, b
        ret
none:
        ld      l, CELLS
        ret

;; KillBlobs's record of what each dying cell shows (zap.c: g_kill_shown, g_kill_tick), in bank
;; 21 with its code: main memory has no room.  0xff: not known.

        SECTION BANK_21

        PUBLIC  _g_kill_shown, _g_kill_tick

_g_kill_shown:
        DEFS    2 * CELLS, 0xff
_g_kill_tick:
        DEFS    2 * 2, 0
