; The .nex's own loader (tools/nex_link.py builds the file round it).  The file has the loading
; screen as the NEX format's own (256x192 Layer 2 with its palette, so that other programs can
; show it), which NextZXOS puts up first, in 16K banks 9-11 (pages 18-23); then it loads this
; - 16K bank 87, mapped at 0xc000 as the entry bank - and leaves the file open, its handle in
; C.  The file stays open for the game, which reads its data pack from it (src/pack.h): the
; handle is left at offset 3 of this bank (page 174, offset 3), beside the pack's offset in the
; file (offsets 4-7, filled in by tools/nex_link.py).  The rest of the file: the game's 16K
; banks, in the order of the table below.
; The picture is copied into the middle of the game's text layer's screen (320x256, by columns:
; 16K banks 107-111, pages 214-223), black round it, and shown there with its palette as Layer
; 2's second (where the game's video_init expects it); each bank is then read through MMU4-5
; (0x8000, out of the way of the ROM's interrupt, which uses bank 5 at 0x4000); then the memory
; map put back as NextZXOS leaves it for a .nex, and the game started from a few bytes in bank
; 5 - this page is bank 0's.  On a read error: a red border, and a stop.
; (From rainbowislands' tools/nex_stub.asm; there the file is closed.)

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
black:                          ; (offset 125: the picture's black)
        db 0
        defs 2
palette:                        ; (offset 128: the picture's, as NR 0x44 takes it)
        defs 512

start:
        ld sp, stack_top
        ld a, c
        ld (handle), a

        nextreg 0x43, 0x50      ; the palette into Layer 2's second, the first still shown
        nextreg 0x40, 0
        ld hl, palette
        ld bc, 512
pal:
        ld a, (hl)
        nextreg 0x44, a
        inc hl
        dec bc
        ld a, b
        or c
        jr nz, pal

        ld e, 214               ; pages 214-223 black
clear:
        ld a, e
        nextreg 0x54, a
        ld a, (black)
        ld hl, 0x8000
        ld (hl), a
        push de
        ld de, 0x8001
        ld bc, 0x1fff
        ldir
        pop de
        inc e
        ld a, e
        cp 224
        jr nz, clear

; The picture's pages (rows, 32 a page) into the screen's (columns, 32 a page), at (32, 32):
; picture column x goes to page 215 + x / 32
        ld c, 0                 ; the picture's page, 0-5
copy_page:
        ld a, c
        add a, 18
        nextreg 0x55, a         ; (at 0xa000)
        ld b, 0                 ; the 32 columns' group, 0-7
copy_group:
        ld a, b
        add a, 215
        nextreg 0x54, a         ; (at 0x8000)
        ld a, c                 ; E: the first row, 32 + 32 C
        inc a
        swapnib
        add a, a
        ld e, a
        ld a, b                 ; L: the first column, 32 B
        swapnib
        add a, a
        ld l, a
        ld d, 0x80
copy_column:
        push de
        push hl
        ld h, 0xa0
        ld ixl, 32
copy_pixel:
        ld a, (hl)
        ld (de), a
        inc h
        inc e
        dec ixl
        jr nz, copy_pixel
        pop hl
        pop de
        inc l
        inc d
        ld a, d
        cp 0xa0
        jr nz, copy_column
        inc b
        ld a, b
        cp 8
        jr nz, copy_group
        inc c
        ld a, c
        cp 6
        jr nz, copy_page

        call wait_frame         ; over to it: Layer 2 there, 320x256 x 8 bits, unscrolled,
        nextreg 0x43, 0x54      ; unclipped, its second palette
        nextreg 0x12, 107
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

; until the raster is at line 224 (NR 0x1F, the line's low byte: the first below the 320x256 picture)
wait_frame:
        ld bc, 0x243b
        ld a, 0x1f
        out (c), a
        inc b
wf_to:
        in a, (c)
        cp 224
        jr nz, wf_to
wf_past:
        in a, (c)
        cp 224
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

        defs 64
stack_top:
