; The AY's sound effects, a frame on (sfx_engine.c: sfx_frame calls this, with the effects' tables
; mapped).  For each chip, its three voices' frames (src/sfx_engine.c voice_t), each to its
; channel: the volume, the tone's period and the noise's, scaled by the voice's pitch; then only
; the registers that change written to the chip (each port write is slow: the Next's I/O waits).
; In asm as sdcc's code for it took about 13000 cycles a frame (notes/progress.md).

        SECTION PAGE_48

        PUBLIC  _sfx_chips, _sfx_v, _sfx_sent, _sfx_quiet

; a voice (sfx_engine.c voice_t, 10 bytes)
V_P     equ 0
V_POS   equ 2
V_STEP  equ 4
V_SCALE equ 6
V_LEN   equ 8
V_SIZE  equ 10

_sfx_chips:
        push    ix
        ld      ix, _sfx_v
        ld      hl, _sfx_sent
        ld      (c_sent), hl
        ld      hl, c_select
        ld      (c_sel), hl
        ld      hl, _sfx_quiet
        ld      (c_quiet), hl
chip:
        ld      (c_v), ix
        ; nothing playing, and silent already: nothing to do
        ld      a, (ix + V_LEN)
        or      (ix + V_SIZE + V_LEN)
        or      (ix + 2 * V_SIZE + V_LEN)
        jr      nz, chip_play
        ld      hl, (c_quiet)
        ld      a, (hl)
        or      a
        jp      nz, chip_next
chip_play:
        ; the registers as last sent (a silent channel's period, the noise's if none: kept)
        ld      hl, (c_sent)
        ld      de, regs
        ld      bc, 11
        ldir
        ld      a, (regs + 7)
        ld      (mix), a
        xor     a
        ld      (loudest), a
        ld      hl, regs
        ld      (regp), hl
        ld      hl, regs + 8
        ld      (volp), hl
        ld      a, 1
        ld      (kbit), a
voice:
        xor     a
        ld      (vol), a
        ld      a, (ix + V_LEN)
        or      a
        jp      z, voice_done
        ld      e, a
        ld      a, (ix + V_POS + 1)     ; the frame
        cp      e
        jr      c, voice_on
        ld      (ix + V_LEN), 0         ; (over)
        jp      voice_done
voice_on:
        ld      l, a                    ; its 3 bytes
        ld      h, 0
        ld      e, l
        ld      d, h
        add     hl, hl
        add     hl, de
        ld      e, (ix + V_P)
        ld      d, (ix + V_P + 1)
        add     hl, de
        ld      a, (hl)
        ld      (d0), a
        and     15
        ld      (vol), a
        ld      a, (kbit)               ; the channel's tone and noise off, to start
        ld      b, a
        add     a, a
        add     a, a
        add     a, a
        or      b
        ld      b, a
        ld      a, (mix)
        or      b
        ld      (mix), a
        inc     hl
        ld      e, (hl)                 ; (the period's bits 0-7)
        inc     hl
        ld      a, (hl)
        ld      (d2), a
        bit     7, a
        jr      nz, no_tone
        ld      a, (d0)                 ; (bits 8-11)
        rrca
        rrca
        rrca
        rrca
        and     15
        ld      d, a
        call    scaled
        ld      a, d
        or      e
        jr      nz, tone_ok
        inc     e
tone_ok:
        ld      hl, (regp)
        ld      (hl), e
        inc     hl
        ld      (hl), d
        ld      a, (kbit)               ; its tone on
        cpl
        ld      b, a
        ld      a, (mix)
        and     b
        ld      (mix), a
no_tone:
        ld      a, (d2)
        and     31
        jr      z, no_noise
        ld      e, a
        ld      a, (kbit)               ; its noise on
        add     a, a
        add     a, a
        add     a, a
        cpl
        ld      b, a
        ld      a, (mix)
        and     b
        ld      (mix), a
        ld      a, (loudest)            ; (one noise a chip: the loudest voice's)
        ld      b, a
        ld      a, (vol)
        cp      b
        jr      c, no_noise
        ld      (loudest), a
        ld      d, 0
        call    scaled
        ld      a, e
        or      a
        jr      nz, noise_ok
        inc     a
noise_ok:
        ld      (regs + 6), a
no_noise:
        ld      l, (ix + V_POS)         ; on a frame (or more, or less)
        ld      h, (ix + V_POS + 1)
        ld      e, (ix + V_STEP)
        ld      d, (ix + V_STEP + 1)
        add     hl, de
        ld      (ix + V_POS), l
        ld      (ix + V_POS + 1), h
voice_done:
        ld      hl, (volp)
        ld      a, (vol)
        ld      (hl), a
        inc     hl
        ld      (volp), hl
        ld      hl, (regp)
        inc     hl
        inc     hl
        ld      (regp), hl
        ld      de, V_SIZE
        add     ix, de
        ld      a, (kbit)
        add     a, a
        ld      (kbit), a
        cp      8
        jp      c, voice

        ld      a, (mix)
        ld      (regs + 7), a
        ld      a, (regs + 8)           ; silent?
        ld      hl, regs + 9
        or      (hl)
        inc     hl
        or      (hl)
        ld      hl, (c_quiet)
        ld      (hl), 0
        jr      nz, chip_send
        inc     (hl)
chip_send:
        ; the registers that changed, to the chip (selected first, once)
        ld      hl, regs
        ld      de, (c_sent)
        xor     a
        ld      (sel), a
        ld      (reg), a
send:
        ld      a, (de)
        cp      (hl)
        jr      z, send_next
        ld      a, (hl)
        ld      (de), a
        ld      a, (sel)
        or      a
        jr      nz, send_sel
        inc     a
        ld      (sel), a
        push    hl
        ld      hl, (c_sel)
        ld      a, (hl)
        pop     hl
        ld      bc, 0xfffd
        out     (c), a
send_sel:
        ld      a, (reg)
        ld      bc, 0xfffd
        out     (c), a
        ld      a, (hl)
        ld      b, 0xbf
        out     (c), a
send_next:
        inc     hl
        inc     de
        ld      a, (reg)
        inc     a
        ld      (reg), a
        cp      11
        jr      c, send

chip_next:
        ld      ix, (c_v)
        ld      de, 3 * V_SIZE
        add     ix, de
        ld      hl, (c_sent)
        ld      de, 11
        add     hl, de
        ld      (c_sent), hl
        ld      hl, (c_quiet)
        inc     hl
        ld      (c_quiet), hl
        ld      hl, (c_sel)
        inc     hl
        ld      (c_sel), hl
        ld      de, c_select + 3
        or      a
        sbc     hl, de
        jp      nz, chip
        pop     ix
        ret

; DE (12 bits) x the voice's scale (8.8, at most 1.0) >> 8, into DE
scaled:
        ld      a, (ix + V_SCALE + 1)
        or      a
        ret     nz                      ; (1.0)
        ld      b, (ix + V_SCALE)
        ld      l, d                    ; (the high byte, for later)
        ld      d, e
        ld      e, b
        mul     d, e                    ; low x scale
        ld      c, d                    ; (>> 8)
        ld      d, l
        ld      e, b
        mul     d, e                    ; high x scale
        ld      a, e
        add     a, c
        ld      e, a
        ret     nc
        inc     d
        ret

; the chips' selections (port 0xFFFD: 1 L R 1 1 1 N N, N 3 for AY 0, 2 AY 1, 1 AY 2): AY 0 heard
; on the left, AY 1 on the right, AY 2 both (sound_play.h)
c_select:       defb 0xdf, 0xbe, 0xfd

_sfx_v:         defs 9 * V_SIZE         ; (sfx_engine.c: the voices, three a chip)
_sfx_sent:      defs 3 * 11             ; each chip's registers 0-10 as last sent
_sfx_quiet:     defs 3                  ; and whether it is silent
regs:           defs 11
c_v:            defw 0
c_sent:         defw 0
c_sel:          defw 0
c_quiet:        defw 0
regp:           defw 0
volp:           defw 0
mix:            defb 0
loudest:        defb 0
kbit:           defb 0
vol:            defb 0
d0:             defb 0
d2:             defb 0
sel:            defb 0
reg:            defb 0
