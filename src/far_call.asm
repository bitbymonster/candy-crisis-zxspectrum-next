; Calls into the game's switchable code banks (src/game/far.h, tools/far_stubs.py; the Next build
; only).  The code of some files is in banks mapped at 0xc000 (MMU6-7) only while it runs; each
; of their functions is reached through a stub (far_stubs.asm, made by the build) that puts the
; bank's first page in A and the function's address in HL and jumps here.
;
; far_call maps the bank, calls the function with the caller's arguments where they were (on the
; stack, above a return address: here, far_return's), and far_return maps back the bank that was
; there, keeping the function's result (L, HL or DEHL), and returns to the caller.  The callers'
; return addresses and the pages that were mapped are kept on a stack of their own (far_stack),
; so that calls can nest: a function in one bank calling one in another, or in its own.
; far_page is the first page mapped at 0xc000 now (main.c sets it with the first mapping).

        SECTION code_user

        PUBLIC  far_call, _far_page

far_call:
        ex      de, hl                  ; (DE: the function)
        pop     hl                      ; (HL: the caller's return address)
        ex      af, af'             ; (A': the bank wanted)
        ld      bc, (far_sp)
        ld      a, l
        ld      (bc), a
        inc     bc
        ld      a, h
        ld      (bc), a
        inc     bc
        ld      a, (_far_page)
        ld      (bc), a                 ; (the bank that was)
        inc     bc
        ld      (far_sp), bc
        ex      af, af'
        ld      (_far_page), a
        nextreg 0x56, a
        inc     a
        nextreg 0x57, a
        ld      hl, far_return
        push    hl
        ex      de, hl
        jp      (hl)

far_return:                             ; (HL, DE: the result, kept)
        push    hl
        ld      hl, (far_sp)
        dec     hl
        ld      a, (hl)                 ; (the bank that was, mapped again)
        ld      (_far_page), a
        nextreg 0x56, a
        inc     a
        nextreg 0x57, a
        dec     hl
        ld      b, (hl)
        dec     hl
        ld      c, (hl)                 ; (BC: the caller's return address)
        ld      (far_sp), hl
        pop     hl
        push    bc
        ret

        SECTION data_user

_far_page:
        DEFB    0
far_sp:
        DEFW    far_stack

        SECTION bss_user

far_stack:
        DEFS    3 * 24                  ; (calls nested 24 deep)
