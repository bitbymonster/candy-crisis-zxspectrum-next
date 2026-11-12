; The .nex's own loader (tools/nex_link.py builds the file round it).  NextZXOS loads only this
; - 16K bank 87, mapped at 0xc000 as the entry bank - and leaves the file open, its handle in
; C.  The file stays open for the game, which reads its data pack from it (src/pack.h): the
; handle is left at offset 3 of this bank (page 174, offset 3), beside the pack's offset in the
; file (offsets 4-7, filled in by tools/nex_link.py).  The rest of the file: the loading screen's palette (512 bytes: RRRGGGBB, then the lowest
; blue bit) and its pixels (320x256, by columns: 81920 bytes), then the game's 16K banks, in
; the order of the table below.  The picture goes into the game's text layer (16K banks
; 107-111, pages 214-223) and is shown at once; each bank is read through MMU4-5 (0x8000, out
; of the way of the ROM's interrupt, which uses bank 5 at 0x4000); then
; the memory map put back as NextZXOS leaves it for a .nex, and the game started from a few
; bytes in bank 5 - this page is bank 0's.  The picture fades in (8 steps of 2 frames) before the
; game loads behind it.  On a read error: a red border, and a stop.
; (From rainbowislands' tools/nex_stub.asm; there the file is closed and the picture is in
; banks 107-111.)

        org 0xc000

        jp start
handle:                         ; (offset 3: for the game)
        db 0
pack_offset:                    ; (offsets 4-7: tools/nex_link.py fills these in, and those below)
        dw 0, 0
game_sp:
        dw 0
game_pc:
        dw 0
count:
        db 0
banks:
        defs 112

start:
        ld sp, stack_top
        ld a, c
        ld (handle), a

        ld ix, buf              ; the palette (kept, for the fade)
        ld bc, 512
        call read
        xor a                   ; black, to start with
        ld (fade_k), a
        call fade_set

        ld e, 214               ; the picture, pages 214-223
pic:
        call read_bank
        ld a, e
        add a, 2
        ld e, a
        cp 224
        jr nz, pic

        nextreg 0x12, 107       ; Layer 2 there, 320x256 x 8 bits, unscrolled, unclipped
        nextreg 0x70, 0x10
        nextreg 0x16, 0
        nextreg 0x71, 0
        nextreg 0x17, 0
        nextreg 0x1c, 1
        nextreg 0x18, 0
        nextreg 0x18, 159
        nextreg 0x18, 0
        nextreg 0x18, 255
        nextreg 0x4a, 0         ; (black behind)
        ld bc, 0x123b
        ld a, 2
        out (c), a

        ld a, 1                 ; faded in: 8 steps, 2 frames each
fade:
        ld (fade_k), a
        call wait_frame
        call wait_frame
        call fade_set
        ld a, (fade_k)
        inc a
        cp 9
        jr nz, fade

        ld hl, banks            ; the game
        ld a, (count)
        ld d, a
game:
        ld a, (hl)
        inc hl
        add a, a
        ld e, a
        push hl
        call read_bank
        pop hl
        dec d
        jr nz, game

        nextreg 0x54, 4         ; bank 2 at 0x8000 again
        nextreg 0x55, 5
        ld hl, (game_sp)
        ld (go_sp + 1), hl
        ld hl, (game_pc)
        ld (go_pc + 1), hl
        ld hl, go
        ld de, 0x7f00
        ld bc, go_end - go
        ldir
        jp 0x7f00

go:                             ; (run at 0x7f00)
        nextreg 0x56, 0         ; bank 0 at 0xc000, over this
        nextreg 0x57, 1
go_sp:
        ld sp, 0
go_pc:
        jp 0
go_end:

; The picture's palette (buf) into Layer 2's second palette, in use (as the game's video_init
; finds the loading screen: its second screen, src/video_load_next.c s_l2), each component
; scaled by fade_k / 8
fade_set:
        nextreg 0x43, 0x54      ; (written with auto-increment)
        nextreg 0x40, 0
        ld hl, buf
        ld b, 0
fs_entry:
        push bc
        ld a, (hl)              ; RRRGGGBB
        inc hl
        ld c, a
        ld a, (hl)              ; the lowest blue bit
        inc hl
        and 1
        ld b, a
        ld a, c                 ; red: bits 7-5
        rlca
        rlca
        rlca
        and 7
        call scale
        rrca
        rrca
        rrca
        ld (fs_rg), a           ; (bits 7-5)
        ld a, c                 ; green: bits 4-2
        rrca
        rrca
        and 7
        call scale
        add a, a
        add a, a
        ld e, a
        ld a, (fs_rg)
        or e
        ld (fs_rg), a
        ld a, c                 ; blue: bits 1-0, then the 9th bit
        and 3
        add a, a
        or b
        call scale
        ld b, a
        srl a
        ld e, a
        ld a, (fs_rg)
        or e
        nextreg 0x44, a
        ld a, b
        and 1
        nextreg 0x44, a
        pop bc
        djnz fs_entry
        ret

; A (0-7) x fade_k / 8
scale:
        ld d, a
        ld a, (fade_k)
        ld e, a
        mul d, e
        ld a, e
        srl a
        srl a
        srl a
        ret

; until the raster is past line 192 (NR 0x1F, the line's low byte; 192 is in the border)
wait_frame:
        ld bc, 0x243b
        ld a, 0x1f
        out (c), a
        inc b
wf_to:
        in a, (c)
        cp 192
        jr nz, wf_to
wf_past:
        in a, (c)
        cp 192
        jr z, wf_past
        ret

; 16K of the file into pages E, E + 1 (D, E kept)
read_bank:
        push de
        ld a, e
        nextreg 0x54, a
        inc a
        nextreg 0x55, a
        ld ix, 0x8000
        ld bc, 0x4000
        call read
        pop de
        ret

; BC bytes of the file at IX
read:
        ld a, (handle)
        rst 8
        db 0x9d                 ; F_READ
        ret nc
        ld a, 2                 ; (red)
        out (0xfe), a
        di
        halt

fade_k:
        db 0
fs_rg:
        db 0
buf:
        defs 512
        defs 64
stack_top:
