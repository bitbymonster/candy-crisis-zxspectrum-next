;; The computer player's board search, in Z80 assembly: the scoring (ai_score_cells) and the
;; chain test (ai_test).  The C in control.c is their specification, which the host build runs
;; (tools/logic_check.sh checks it against the original); tools/z80_check.sh checks these.
;; The board (g_ai_board: control.c's s_b) is at the start of a 256-byte page, its columns
;; PAD_DOWN long with a border of sentinels; the next page holds the chain test's marks, the
;; one after the cells of the cluster being looked at.  Both keep IX and IY (sdcc's frame
;; pointer; the library's).  (The third page's end, past the cells, holds control.c's s_prefix.)
;
; ai_score_cells: for each cell of the board, with its deduction (g_ai_deductions, [x][y] as
; words):
;   empty: g_ai_empties += deduction
;   gray:  g_ai_grays += deduction
;   blob:  k = 5 per neighbour of its colour above or below, 4 at the sides, 2 diagonally
;          above, 1 diagonally below and two above or below (the original's points / 10);
;          g_ai_blobs += 10 * k if a side or the cell four above is empty or it is in the top
;          four rows, else (10 * k) / 4
; ai_score_span: the same for a span of one column (g_ai_span_cell, g_ai_span_ded, its g_ai_span_n
; rows, the top four rows those whose count of rows to the span's end is at least
; g_ai_span_top), added to the sums.  Both, while g_ai_record is set, write there the running
; score (empties - grays + blobs) after each cell, and move it on.  (Two instructions of sc_span
; are set for each call: the top rows' count, sc_top, and sc_next's jump.)
; Keeps IX and IY (sdcc's frame pointer; the library's).

        SECTION code_compiler

        PUBLIC  _ai_score_cells, _ai_score_span, _ai_test
        EXTERN  _g_ai_board, _g_ai_deductions, _g_ai_empties, _g_ai_grays, _g_ai_blobs
        EXTERN  _g_ai_span_cell, _g_ai_span_ded, _g_ai_span_n, _g_ai_span_top, _g_ai_record

        DEFC    PAD_DOWN = 17           ; (kGridDown + 4)
        DEFC    FIRST = PAD_DOWN + 2    ; (cell 0, 0)
        DEFC    GRAY = 10               ; (kGray)

_ai_score_cells:
        push    ix
        ld      hl, 0
        ld      (_g_ai_empties), hl
        ld      (_g_ai_grays), hl
        ld      (_g_ai_blobs), hl
        call    sc_mode
        ld      a, 10                   ; (13 - y >= 10: y < 4)
        ld      (sc_top + 1), a
        ld      ix, (_g_ai_board)
        ld      bc, FIRST
        add     ix, bc
        ld      de, _g_ai_deductions
        ld      b, 6                    ; (columns)
sc_column:
        push    bc
        ld      b, 13                   ; (rows: 13 - y)
        call    sc_span
        ld      bc, 4                   ; (the next column: past the borders)
        add     ix, bc
        pop     bc
        djnz    sc_column
        pop     ix
        ret

_ai_score_span:
        push    ix
        call    sc_mode
        ld      a, (_g_ai_span_top)
        ld      (sc_top + 1), a
        ld      ix, (_g_ai_span_cell)
        ld      de, (_g_ai_span_ded)
        ld      a, (_g_ai_span_n)
        ld      b, a
        call    sc_span
        pop     ix
        ret

; sc_next's jump: to sc_record while g_ai_record is set
sc_mode:
        ld      hl, (_g_ai_record)
        ld      a, h
        or      l
        ld      hl, sc_after
        jr      z, sc_mode_set
        ld      hl, sc_record
sc_mode_set:
        ld      (sc_next + 1), hl
        ret

; B cells (at least 1) from IX down its column, their deductions from DE
sc_span:
sc_cell:
        ld      a, (ix+0)
        or      a
        jr      nz, sc_not_empty
        ld      hl, _g_ai_empties
        jr      sc_add
sc_not_empty:
        cp      GRAY
        jr      nz, sc_blob
        ld      hl, _g_ai_grays
sc_add:                                 ; (hl) += (de), de moves on
        ld      a, (de)
        add     a, (hl)
        ld      (hl), a
        inc     de
        inc     hl
        ld      a, (de)
        adc     a, (hl)
        ld      (hl), a
        inc     de
        jp      sc_next

sc_blob:
        ld      c, a                    ; (its colour)
        ld      l, 0                    ; (k)
        ld      a, (ix+1)               ; below
        cp      c
        jr      nz, sc_n1
        ld      a, l
        add     a, 5
        ld      l, a
sc_n1:
        ld      a, (ix-1)               ; above
        cp      c
        jr      nz, sc_n2
        ld      a, l
        add     a, 5
        ld      l, a
sc_n2:
        ld      a, (ix+PAD_DOWN)        ; right
        cp      c
        jr      nz, sc_n3
        ld      a, l
        add     a, 4
        ld      l, a
sc_n3:
        ld      a, (ix-PAD_DOWN)        ; left
        cp      c
        jr      nz, sc_n4
        ld      a, l
        add     a, 4
        ld      l, a
sc_n4:
        ld      a, (ix-PAD_DOWN-1)      ; above left
        cp      c
        jr      nz, sc_n5
        inc     l
        inc     l
sc_n5:
        ld      a, (ix+PAD_DOWN-1)      ; above right
        cp      c
        jr      nz, sc_n6
        inc     l
        inc     l
sc_n6:
        ld      a, (ix-PAD_DOWN+1)      ; below left
        cp      c
        jr      nz, sc_n7
        inc     l
sc_n7:
        ld      a, (ix+PAD_DOWN+1)      ; below right
        cp      c
        jr      nz, sc_n8
        inc     l
sc_n8:
        ld      a, (ix+2)               ; two below
        cp      c
        jr      nz, sc_n9
        inc     l
sc_n9:
        ld      a, (ix-2)               ; two above
        cp      c
        jr      nz, sc_n10
        inc     l
sc_n10:
        ld      h, 0
        add     hl, hl                  ; (k as a word index)
        push    de
        ex      de, hl
        ld      hl, sc_full             ; full: a side, or four above, empty, or y < 4
        ld      a, (ix-PAD_DOWN)
        or      a
        jr      z, sc_table
        ld      a, (ix+PAD_DOWN)
        or      a
        jr      z, sc_table
        ld      a, b
sc_top:
        cp      10                      ; (set: the rows to the span's end of the top four)
        jr      nc, sc_table
        ld      a, (ix-4)
        or      a
        jr      z, sc_table
        ld      hl, sc_quarter
sc_table:
        add     hl, de
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        ld      hl, (_g_ai_blobs)
        add     hl, de
        ld      (_g_ai_blobs), hl
        pop     de
        inc     de                      ; (past its deduction)
        inc     de

sc_next:
        jp      sc_after                ; (set: sc_record while recording)
sc_after:
        inc     ix
        dec     b                       ; (djnz: too far)
        jp      nz, sc_cell
        ret

sc_record:                              ; the running score at g_ai_record, which moves on
        push    de
        push    bc
        ld      hl, (_g_ai_empties)
        ld      bc, (_g_ai_grays)
        or      a
        sbc     hl, bc
        ld      bc, (_g_ai_blobs)
        add     hl, bc
        ex      de, hl
        ld      hl, (_g_ai_record)
        ld      (hl), e
        inc     hl
        ld      (hl), d
        inc     hl
        ld      (_g_ai_record), hl
        pop     bc
        pop     de
        jp      sc_after

; ai_test: the chains (as an int), the board left as they leave it.  Passes until none pops:
; each finds every cluster once (a flood fill, the cells to look at pushed on the Z80's stack),
; marks those of 4 or more (2 in the marks page), then empties them and the grays next to them,
; and lets the columns fall.
_ai_test:
        push    ix
        xor     a
        ld      (at_chains), a
at_pass:
        ld      a, (_g_ai_board + 1)    ; (the board's page)
        ld      (at_page), a
        inc     a                       ; (the marks, cleared)
        ld      h, a
        ld      l, 0
        ld      d, a
        ld      e, 1
        ld      (hl), 0
        ld      bc, PAD_DOWN * 8 - 1
        ldir
        xor     a
        ld      (at_popped), a
        ld      e, FIRST                ; (E: the cell)
        ld      b, 6
at_column:
        push    bc
        ld      b, 13
at_cell:
        ld      a, (at_page)
        ld      h, a
        ld      l, e
        ld      a, (hl)
        dec     a
        cp      7                       ; (a blob, 1-7?)
        jr      nc, at_skip
        inc     a
        ld      c, a                    ; (C: its colour)
        inc     h
        ld      a, (hl)                 ; (and not looked at yet?)
        or      a
        jr      nz, at_skip
        push    bc
        push    de
        call    at_flood                ; (A: the cluster's cells)
        cp      4
        jr      c, at_small
        ld      b, a                    ; (4 or more: marked 2)
        ld      a, (at_page)
        add     a, 2
        ld      h, a
        ld      l, 0
at_mark:
        ld      e, (hl)
        push    hl
        dec     h
        ld      l, e
        ld      (hl), 2
        pop     hl
        inc     l
        djnz    at_mark
        ld      a, 1
        ld      (at_popped), a
at_small:
        pop     de
        pop     bc
at_skip:
        inc     e
        djnz    at_cell
        ld      a, e                    ; (past the borders)
        add     a, 4
        ld      e, a
        pop     bc
        djnz    at_column

        ld      a, (at_popped)
        or      a
        jp      z, at_done

        ld      a, (at_page)            ; the clusters marked 2, and the grays next to them, emptied
        inc     a
        ld      h, a
        ld      l, FIRST
        ld      b, PAD_DOWN * 6
at_pop:
        ld      a, (hl)
        cp      2
        jr      nz, at_pop_next
        push    hl
        dec     h                       ; (the board)
        ld      (hl), 0
        ld      e, l
        dec     l
        ld      a, (hl)
        cp      GRAY
        jr      nz, at_g1
        ld      (hl), 0
at_g1:
        ld      l, e
        inc     l
        ld      a, (hl)
        cp      GRAY
        jr      nz, at_g2
        ld      (hl), 0
at_g2:
        ld      a, e
        sub     PAD_DOWN
        ld      l, a
        ld      a, (hl)
        cp      GRAY
        jr      nz, at_g3
        ld      (hl), 0
at_g3:
        ld      a, e
        add     a, PAD_DOWN
        ld      l, a
        ld      a, (hl)
        cp      GRAY
        jr      nz, at_g4
        ld      (hl), 0
at_g4:
        pop     hl
at_pop_next:
        inc     l
        djnz    at_pop
        ld      hl, at_chains
        inc     (hl)

        ld      a, (at_page)            ; the columns fall
        ld      h, a
        ld      l, FIRST + 12           ; (L: the cell read, C: the cell written, from the bottom)
        ld      d, 6
at_fall_column:
        ld      c, l
        ld      b, 13
at_fall:
        ld      a, (hl)
        or      a
        jr      z, at_fall_next
        ld      (hl), 0
        ld      e, l
        ld      l, c
        ld      (hl), a
        dec     c
        ld      l, e
at_fall_next:
        dec     l
        djnz    at_fall
        ld      a, l
        add     a, PAD_DOWN + 13
        ld      l, a
        dec     d
        jr      nz, at_fall_column
        jp      at_pass

at_done:
        ld      a, (at_chains)
        ld      l, a
        ld      h, 0
        pop     ix
        ret

; The cluster of colour C at cell L (marked in the marks page): its cells in the third page,
; their number in A.  The cells to look at are pushed on the stack, above a marker (H = 0xFF).
at_flood:
        ld      d, 0                    ; (D: the cells found)
        ld      a, (at_page)
        inc     a
        ld      h, a
        ld      (hl), 1
        ld      h, 0xff
        push    hl                      ; (the marker)
        ld      h, 0
        push    hl
at_flood_loop:
        pop     hl
        ld      a, h
        inc     a
        jr      z, at_flood_done
        ld      e, l                    ; (E: this cell, into the list)
        ld      a, (at_page)
        add     a, 2
        ld      h, a
        ld      l, d
        ld      (hl), e
        inc     d
        ld      a, (at_page)
        ld      b, a                    ; (B: the board's page)

        ld      a, e                    ; (each neighbour of its colour, not yet marked: marked, pushed)
        dec     a
        ld      l, a
        ld      h, b
        ld      a, (hl)
        cp      c
        jr      nz, at_f1
        inc     h
        ld      a, (hl)
        or      a
        jr      nz, at_f1
        inc     (hl)
        ld      h, 0
        push    hl
at_f1:
        ld      a, e
        inc     a
        ld      l, a
        ld      h, b
        ld      a, (hl)
        cp      c
        jr      nz, at_f2
        inc     h
        ld      a, (hl)
        or      a
        jr      nz, at_f2
        inc     (hl)
        ld      h, 0
        push    hl
at_f2:
        ld      a, e
        sub     PAD_DOWN
        ld      l, a
        ld      h, b
        ld      a, (hl)
        cp      c
        jr      nz, at_f3
        inc     h
        ld      a, (hl)
        or      a
        jr      nz, at_f3
        inc     (hl)
        ld      h, 0
        push    hl
at_f3:
        ld      a, e
        add     a, PAD_DOWN
        ld      l, a
        ld      h, b
        ld      a, (hl)
        cp      c
        jr      nz, at_f4
        inc     h
        ld      a, (hl)
        or      a
        jr      nz, at_f4
        inc     (hl)
        ld      h, 0
        push    hl
at_f4:
        jr      at_flood_loop
at_flood_done:
        ld      a, d
        ret

        SECTION bss_compiler
at_page:   DEFS 1
at_chains: DEFS 1
at_popped: DEFS 1

        SECTION rodata_compiler

sc_full:                                ; 10 * k
        DEFW    0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130
        DEFW    140, 150, 160, 170, 180, 190, 200, 210, 220, 230, 240, 250, 260
sc_quarter:                             ; (10 * k) / 4
        DEFW    0, 2, 5, 7, 10, 12, 15, 17, 20, 22, 25, 27, 30, 32
        DEFW    35, 37, 40, 42, 45, 47, 50, 52, 55, 57, 60, 62, 65
