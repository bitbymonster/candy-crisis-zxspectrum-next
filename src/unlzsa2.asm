; LZSA2 decompressor (raw blocks, forward), for the pictures and
; tiles in the data pack (tools/build_assets.py, src/pack.h).  In main memory.
;
; The size-optimized LZSA2 decompressor by spke & uniabis (lzsa's asm/z80/unlzsa2_small.asm,
; ver.07), translated from sjasmplus syntax for z88dk - otherwise as published, with
; self-modifying code.  LZSA is (c) 2019 Emmanuel Marty, https://github.com/emmanuel-marty/lzsa
;
;  This software is provided 'as-is', without any express or implied
;  warranty.  In no event will the authors be held liable for any damages
;  arising from the use of this software.
;
;  Permission is granted to anyone to use this software for any purpose,
;  including commercial applications, and to alter it and redistribute it
;  freely, subject to the following restrictions:
;
;  1. The origin of this software must not be misrepresented; you must not
;     claim that you wrote the original software. If you use this software
;     in a product, an acknowledgment in the product documentation would be
;     appreciated but is not required.
;  2. Altered source versions must be plainly marked as such, and must not be
;     misrepresented as being the original software.
;  3. This notice may not be removed or altered from any source distribution.
;
; (Altered: translated to z88dk's assembler syntax.)
;
; In:  HL = the compressed data, DE = where it unpacks.  Uses AF, BC, DE, HL, AF'.

SECTION code_user

PUBLIC unlzsa2

unlzsa2:
        ; in many places we assume that B = 0
        ; flag P in A' signals the need to re-load the nibble store
        xor a
        ld b, a
        ex af, af'
        jr ReadToken

CASE00x:
        ; token "00Z" stands for 5-bit offsets
        ; (read a nibble for offset bits 1-4 and use the inverted bit Z
        ; of the token as bit 0 of the offset; set bits 5-15 of the offset to 1)
        push af
        call ReadNibble_skipLDCA
        ld c, a
        pop af
        cp 0x20
        rl c
        jr SaveOffset

CASE0xx:
        dec b
        cp 0x40
        jr c, CASE00x

CASE01x:
        ; token "01Z" stands for 9-bit offsets
        ; (read a byte for offset bits 0-7 and use the inverted bit Z
        ; for bit 8 of the offset; set bits 9-15 of the offset to 1)
        cp 0x60
doRLB:
        rl b

OffsetReadC:
        ld c, (hl)
        inc hl

SaveOffset:
        ld (PrevOffset + 1), bc
        ld b, 0

MatchLen:
        and 0x07
        add a, 2
        cp 9
        call z, ExtendedCode

CopyMatch:
        ld c, a
        push hl                 ; BC = len, DE = dest, HL = -offset, SP -> [src]
PrevOffset:
        ld hl, 0                ; (the offset, written above)
        add hl, de
        ldir                    ; BC = 0, DE = dest
        pop hl                  ; HL = src

ReadToken:
        ld a, (hl)
        inc hl
        push af
        and 0x18
        jr z, NoLiterals

        rrca
        rrca
        rrca
        call pe, ExtendedCode

        ld c, a
        ldir

NoLiterals:
        pop af
        or a
        jp p, CASE0xx

CASE1xx:
        cp 0xc0
        jr c, CASE10x
        ; token "111" stands for repeat offsets
        ; (reuse the offset value of the previous match command)
        cp 0xe0
        jr nc, MatchLen

CASE110:
        ; token "110" stands for 16-bit offset
        ; (read a byte for offset bits 8-15, then another byte for offset bits 0-7)
        ld b, (hl)
        inc hl
        jr OffsetReadC

CASE10x:
        ; token "10Z" stands for 13-bit offsets
        ; (read a nibble for offset bits 9-12 and use the inverted bit Z
        ; for bit 8 of the offset, then read a byte for offset bits 0-7.
        ; set bits 13-15 of the offset to 1. substract 512 from the offset to get the final value)
        call ReadNibble
        ld b, a
        ld a, c
        cp 0xa0
        dec b
        jr doRLB

ExtendedCode:
        call ReadNibble
        inc a
        jr z, ExtraByte
        sub 0xf0 + 1
        add a, c
        ret
ExtraByte:
        ld a, 15
        add a, c
        add a, (hl)
        inc hl
        ret nc
        ld a, (hl)
        inc hl
        ld b, (hl)
        inc hl
        ret nz
        pop bc                  ; (the end: RET from ReadNibble returns from unlzsa2)

ReadNibble:
        ld c, a
ReadNibble_skipLDCA:
        xor a
        ex af, af'
        ret m
        ld a, (hl)
        or 0xf0
        ex af, af'
        ld a, (hl)
        inc hl
        or 0x0f
        rrca
        rrca
        rrca
        rrca
        ret
