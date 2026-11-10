;; input.c's keys_held in Z80 code.  The C in input.c is its specification, which the host build
;; runs.
;
; keys_held(p): a bit for each of player p's four controls (1 left, 2 right, 4 rotate, 8 drop)
; whose first or second key (g_keys[p][control][0..1]: a code row * 8 + bit, KEY_CODES or more
; for none) is down in g_key_rows.  Fastcall: p in L, the result in L.
;
; In bank 21, which stays mapped for the game and the menus.

        SECTION BANK_21

        PUBLIC  _keys_held
        EXTERN  _g_keys, _g_key_rows

        DEFC    KEY_CODES = 80

_keys_held:
        ld      a, l
        add     a, a
        add     a, a
        add     a, a                    ; (eight codes a player)
        ld      hl, _g_keys
        add     hl, a                   ; HL: the player's codes
        ld      d, 0                    ; D: the result
        ld      c, 1                    ; C: this code's control's bit
        ld      b, 8
key:
        ld      a, (hl)
        inc     hl
        cp      KEY_CODES
        jr      nc, next
        push    hl
        ld      e, a                    ; E: the code
        and     7
        ld      hl, s_bit
        add     hl, a
        ld      a, e
        ld      e, (hl)                 ; E: its bit's mask
        rrca
        rrca
        rrca
        and     0x1f                    ; its row
        ld      hl, _g_key_rows
        add     hl, a
        ld      a, (hl)
        and     e
        pop     hl
        jr      z, next
        ld      a, d
        or      c
        ld      d, a
next:
        bit     0, b                    ; (after a control's second code, the next control's bit)
        jr      z, same
        sla     c
same:
        djnz    key
        ld      l, d
        ret

s_bit:
        DEFB    0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80
