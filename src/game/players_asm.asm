;; players.c's test of a column for DropBlobs, in Z80 assembly.  The C in players.c
;; (drop_column) is its specification, which the host build runs (tools/logic_check.sh checks it
;; against the original); tools/z80_check.sh checks this.
;
; drop_column(g): of the column whose grid is at g (fastcall: HL; y = 0 first) and whose suction
; is at g_drop_suction, for y = 1 to kGridDown - 1: bit 0 set if a cell is empty with one that
; is not above it (a gap, where DropBlobs moves a blob down), bit 1 if a suction is a jiggle's
; (kJiggle1 to kJiggle8, which DropBlobs steps on).  The result in L.

        SECTION code_compiler

        PUBLIC  _drop_column
        EXTERN  _g_drop_suction

        DEFC    DOWN = 13               ; (kGridDown)
        DEFC    JIGGLE1 = 28            ; (kJiggle1)
        DEFC    JIGGLES = 8             ; (kJiggle1 to kJiggle8: kInDoubt - kJiggle1)

_drop_column:
        ld      de, (_g_drop_suction)
        inc     de                      ; (its y = 1)
        ld      c, 0
        ld      b, DOWN - 1
        ld      a, (hl)                 ; A: the cell above (y - 1)
        inc     hl
dc_cell:
        or      a
        jr      z, dc_no_gap            ; (nothing above)
        ld      a, (hl)
        or      a
        jr      nz, dc_no_gap
        set     0, c
dc_no_gap:
        ld      a, (de)
        sub     JIGGLE1
        cp      JIGGLES
        jr      nc, dc_no_jiggle
        set     1, c
dc_no_jiggle:
        ld      a, (hl)
        inc     hl
        inc     de
        djnz    dc_cell
        ld      l, c
        ret
