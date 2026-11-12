;; Globals of the game's kept out of main memory (0x8000-0xbfff, where the stack needs its room):
;; here in bank 21, mapped at 0x4000 always, as sdcc puts a C file's uninitialised globals with
;; the rest of its kind.  Each is the C's own, declared there for the host build and the checks.

        SECTION BANK_21

        PUBLIC  _potentialCombo

; src/game/zap.c: Combo potentialCombo[2] (hiscore.h: 6 x 13 cells, 8 bytes, a long, a name of
; kNameLength 11: 101 bytes each)
_potentialCombo:
        defs    2 * 101
