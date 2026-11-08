; The mixer's inner loops for the Next (mixer.h; the host build's are in mixer.c and do the
; same sums), and far_map (far.h).  Memory: next_mem.h.

    SECTION PAGE_48             ; (candycrisis: the music's code page, next_mem.h)

    PUBLIC _mix_run
    PUBLIC _mix_fill
    PUBLIC _mix_out
    PUBLIC _far_map
    PUBLIC _mix_scan
    PUBLIC _umul16
    PUBLIC _udiv32
    EXTERN _g_udiv_rem
    PUBLIC _mix_channels

    EXTERN _g_run
    EXTERN _g_fill
    EXTERN _g_outp
    EXTERN _g_seg
    EXTERN _g_zchn_size
    EXTERN _g_maxn

POST_HI equ 0x40                ; (next_mem.h POST_ADDR)
ACC_HI  equ 0x48                ; (next_mem.h ACC_ADDR)

; a channel (s3m.h zchn_t: the mixer's fields)
ZC_INS    equ 0
ZC_VOL    equ 1
ZC_SIDE   equ 2
ZC_STEPI  equ 3
ZC_STEPF  equ 4
ZC_POS    equ 6
ZC_POSLOW equ 8
ZC_END    equ 10
ZC_LOOP   equ 12
ZC_LIN    equ 14

; g_seg (mixer.c)
SEG_CH    equ 0
SEG_S0    equ 2
SEG_N     equ 3
SEG_COUNT equ 4

; g_run (mixer.h mix_run_t)
RUN_SRC   equ 0
RUN_FRAC  equ 2
RUN_STEPF equ 4
RUN_STEPI equ 6
RUN_VOL   equ 7
RUN_N     equ 8
RUN_ACC   equ 9

BLOCK     equ 16                ; bytes of code a sample

; ---- mix_run: g_run.n samples from g_run.src, through volume table g_run.vol, added to the
; 16-bit sums at g_run.acc; src, frac and acc moved on.
;
; Unrolled: the code for MIX_HALF_MAX samples, entered n samples from its end.  For each:
;   HL  the sample's address (in 0xc000-0xffff), IX the position's fraction, DE the step's
;   fraction, BC its whole part;  HL' the sum, D' the volume table's page (0x00-0x3f, at
;   0x0000: next_mem.h), E' the sample.
; About 93 cycles a sample.
_mix_run:
    push ix
    ld a, (_g_run + RUN_N)
    ld e, a
    ld d, BLOCK
    mul d, e
    ld hl, mix_blocks_end
    or a
    sbc hl, de
    ld de, mix_done
    push de                     ; (where the blocks' ret goes)
    push hl                     ; (the first block, for the ret below)
    ld a, (_g_run + RUN_VOL)
    exx
    ld d, a
    ld hl, (_g_run + RUN_ACC)
    exx
    ld a, (_g_run + RUN_STEPI)
    ld c, a
    ld b, 0
    ld ix, (_g_run + RUN_FRAC)
    ld hl, (_g_run + RUN_SRC)
    ld de, (_g_run + RUN_STEPF)
    ret

mix_blocks:
    REPT 112                    ; (mixer.h MIX_HALF_MAX)
    ld a, (hl)                  ; the sample
    exx
    ld e, a
    ld a, (de)                  ; through the volume table: (s - 128) * vol + 128
    add a, (hl)                 ; added to the sum
    ld (hl), a
    inc l
    jr nc, ASMPC + 3
    inc (hl)
    inc l
    exx
    add ix, de                  ; the position's fraction
    adc hl, bc                  ; and the whole part
    ENDR
mix_blocks_end:
    ret

mix_done:
    ld (_g_run + RUN_SRC), hl
    ld (_g_run + RUN_FRAC), ix
    exx
    ld (_g_run + RUN_ACC), hl
    exx
    pop ix
    ret

; ---- mix_fill: g_fill.n sums of g_fill.value from g_fill.acc
_mix_fill:
    ld hl, (_g_fill)
    ld de, (_g_fill + 2)
    ld a, (_g_fill + 4)
    or a
    ret z
    ld b, a
fill_loop:
    ld (hl), e
    inc l
    ld (hl), d
    inc l
    djnz fill_loop
    ret

; ---- mix_out: g_outp.n sums from g_outp.acc, through the post table (the sum's 11 bits), to
; every 8th byte from g_outp.dst (the copper program's MOVs for one DAC)
_mix_out:
    push ix
    ld hl, (_g_outp)
    ld de, (_g_outp + 2)
    ld a, (_g_outp + 4)
    or a
    jr z, out_done
    ld ixl, a
out_loop:
    ld c, (hl)
    inc l
    ld a, (hl)
    inc l
    and 7
    or POST_HI
    ld b, a
    ld a, (bc)
    ld (de), a
    ld a, 8
    add de, a
    dec ixl
    jr nz, out_loop
out_done:
    pop ix
    ret

; ---- far_map(uint32_t lin) fastcall: lin's page and the next at MMU6-7; returns lin there
_far_map:
    ld a, h                     ; page = lin >> 13
    rlca
    rlca
    rlca
    and 7
    ld b, a
    ld a, e
    add a, a
    add a, a
    add a, a
    or b
    nextreg 0x56, a
    inc a
    nextreg 0x57, a
    ld a, h                     ; 0xc000 + (lin & 0x1fff)
    and 0x1f
    or 0xc0
    ld h, a
    ret

; (candycrisis: far_map7 is the loader's own, in its page: music_load.c)

; ---- the channels through a segment (mixer.c g_seg; the host build's C does the same) ----

; NZ if the channel at IX is playing: a sample, a step, and short of its end (mixer.c PLAYING).
; Keeps BC.
is_playing:
    ld a, (ix + ZC_INS)
    or a
    ret z
    ld a, (ix + ZC_STEPI)
    or (ix + ZC_STEPF)
    or (ix + ZC_STEPF + 1)
    ret z
    ld l, (ix + ZC_POS)
    ld h, (ix + ZC_POS + 1)
    ld e, (ix + ZC_END)
    ld d, (ix + ZC_END + 1)
    or a
    sbc hl, de
    sbc a, a                    ; (0xff and NZ if pos < end)
    ret

next_channel:
    ld de, (_g_zchn_size)
    add ix, de
    ret

; mix_scan: g_seg.count[side]: the channels playing at a volume
_mix_scan:
    push ix
    ld ix, (_g_seg + SEG_CH)
    xor a
    ld (_g_seg + SEG_COUNT), a
    ld (_g_seg + SEG_COUNT + 1), a
    ld (_g_seg + SEG_COUNT + 2), a
    ld b, 16                    ; (s3m.h PCM_CHANNELS)
scan_loop:
    call is_playing
    jr z, scan_next
    ld a, (ix + ZC_VOL)
    or a
    jr z, scan_next
    ld a, (ix + ZC_SIDE)
    ld hl, _g_seg + SEG_COUNT
    add hl, a
    inc (hl)
scan_next:
    call next_channel
    djnz scan_loop
    pop ix
    ret

; mix_channels: each channel playing mixed through the segment (at volume 0, moved on)
_mix_channels:
    push ix
    ld ix, (_g_seg + SEG_CH)
    ld a, 16
    ld (ch_left), a
chan_loop:
    call is_playing
    jr z, chan_next
    ld a, (ix + ZC_VOL)
    or a
    call nz, mix_one
    ld a, (ix + ZC_VOL)
    or a
    call z, skip_one
chan_next:
    call next_channel
    ld hl, ch_left
    dec (hl)
    jr nz, chan_loop
    pop ix
    ret

; The channel at IX mixed: in runs of at most g_maxn[stepi] (the most a run may read past the
; end: SAMPLE_PAD), each from the sample's far address mapped at MMU6-7
mix_one:
    ld a, (_g_seg + SEG_S0)
    add a, a
    ld l, a
    ld a, (ix + ZC_SIDE)
    add a, ACC_HI
    ld h, a
    ld (_g_run + RUN_ACC), hl
    ld a, (ix + ZC_VOL)
    ld (_g_run + RUN_VOL), a
    ld a, (ix + ZC_STEPI)
    ld (_g_run + RUN_STEPI), a
    cp 24
    jr c, mix_one_maxn
    ld a, 23
mix_one_maxn:
    ld hl, _g_maxn
    add hl, a
    ld a, (hl)
    ld (ch_maxn), a
    ld l, (ix + ZC_STEPF)
    ld h, (ix + ZC_STEPF + 1)
    ld (_g_run + RUN_STEPF), hl
    ld l, (ix + ZC_POSLOW)
    ld h, (ix + ZC_POSLOW + 1)
    ld (_g_run + RUN_FRAC), hl
    ld l, (ix + ZC_POS)
    ld h, (ix + ZC_POS + 1)
    ld (ch_pos), hl
    ld a, (_g_seg + SEG_N)
    ld (ch_rem), a
run_loop:
    ld a, (ch_maxn)             ; k = min(rem, maxn)
    ld b, a
    ld a, (ch_rem)
    cp b
    jr c, run_k
    ld a, b
run_k:
    ld (_g_run + RUN_N), a
    ld (ch_k), a
    ld hl, (ch_pos)             ; A:HL = the far address of pos
    ld e, (ix + ZC_LIN)
    ld d, (ix + ZC_LIN + 1)
    add hl, de
    ld a, (ix + ZC_LIN + 2)
    adc a, 0
    ld e, a                     ; page = lin >> 13 at MMU6, and the next at MMU7
    ld a, h
    rlca
    rlca
    rlca
    and 7
    ld d, a
    ld a, e
    add a, a
    add a, a
    add a, a
    or d
    nextreg 0x56, a
    inc a
    nextreg 0x57, a
    ld a, h
    and 0x1f
    or 0xc0
    ld h, a
    ld (_g_run + RUN_SRC), hl
    ld (ch_src0), hl
    call _mix_run
    ld hl, (_g_run + RUN_SRC)   ; pos moved on as far as src
    ld de, (ch_src0)
    or a
    sbc hl, de
    ld de, (ch_pos)
    add hl, de
    ld (ch_pos), hl
    ld a, (ch_k)                ; rem -= k
    ld b, a
    ld a, (ch_rem)
    sub b
    ld (ch_rem), a
    call at_end
    jr nc, run_more
    jr nz, run_more             ; (wrapped into the loop)
    ld a, (ch_rem)              ; stopped: silence for the rest
    or a
    jr z, run_done
    ld (_g_run + RUN_N), a
    xor a
    ld (_g_run + RUN_STEPI), a
    ld h, a
    ld l, a
    ld (_g_run + RUN_STEPF), hl
    ld hl, silent_sample
    ld (_g_run + RUN_SRC), hl
    call _mix_run
    jr run_done
run_more:
    ld a, (ch_rem)
    or a
    jp nz, run_loop
run_done:
    ld hl, (ch_pos)
    ld (ix + ZC_POS), l
    ld (ix + ZC_POS + 1), h
    ld hl, (_g_run + RUN_FRAC)
    ld (ix + ZC_POSLOW), l
    ld (ix + ZC_POSLOW + 1), h
    ret

; The channel at IX at volume 0: pos.frac += n * step, then as at_end
skip_one:
    ld a, (_g_seg + SEG_N)
    ld d, a
    ld e, (ix + ZC_STEPF)
    mul d, e                    ; n * the fraction's low byte
    ld l, (ix + ZC_POSLOW)
    ld h, (ix + ZC_POSLOW + 1)
    add hl, de
    ld a, 0
    adc a, a
    ld c, a                     ; C:HL = frac + that
    ld a, (_g_seg + SEG_N)
    ld d, a
    ld e, (ix + ZC_STEPF + 1)
    mul d, e                    ; + n * the high byte, << 8
    ld a, h
    add a, e
    ld h, a
    ld a, c
    adc a, d
    ld c, a
    ld (ix + ZC_POSLOW), l
    ld (ix + ZC_POSLOW + 1), h
    ld a, (_g_seg + SEG_N)
    ld d, a
    ld e, (ix + ZC_STEPI)
    mul d, e                    ; pos += n * stepi + the carry out of frac
    ld l, (ix + ZC_POS)
    ld h, (ix + ZC_POS + 1)
    add hl, de
    jr c, skip_over
    ld b, 0
    add hl, bc
    jr nc, skip_pos
skip_over:
    ld hl, 0xffff               ; (past 64K: as far as it goes)
skip_pos:
    ld (ch_pos), hl
    call at_end
    ld hl, (ch_pos)
    ld (ix + ZC_POS), l
    ld (ix + ZC_POS + 1), h
    ret

; ch_pos at the channel's end (at IX): wrapped back into the loop, or the channel stopped.
; NC: short of the end;  C and NZ: wrapped;  C and Z: stopped (mixer.c s_wrap)
at_end:
    ld hl, (ch_pos)
    ld e, (ix + ZC_END)
    ld d, (ix + ZC_END + 1)
    or a
    sbc hl, de
    ret c
    ld l, (ix + ZC_LOOP)        ; the loop: none if 65535 (or no length)
    ld h, (ix + ZC_LOOP + 1)
    ld a, h
    and l
    inc a
    jr z, at_end_stop
    ex de, hl
    or a
    sbc hl, de                  ; len = end - loop
    jr z, at_end_stop
    ex de, hl                   ; DE = len
    ld hl, (ch_pos)
    ld c, (ix + ZC_END)
    ld b, (ix + ZC_END + 1)
at_end_wrap:
    or a
    sbc hl, de
    push hl
    or a
    sbc hl, bc
    pop hl
    jr nc, at_end_wrap          ; (while pos >= end)
    ld (ch_pos), hl
    or 1                        ; NZ
    scf
    ret
at_end_stop:
    xor a
    ld (ix + ZC_STEPI), a
    ld (ix + ZC_STEPF), a
    ld (ix + ZC_STEPF + 1), a
    scf                         ; C, Z
    ret

;---- umul16(a, b) __z88dk_callee: the 32-bit product, from Z80N multiplies (arith.h)
_umul16:
    pop bc                      ; (the return address)
    pop hl
    pop de
    push bc
    ld (mul_a), hl
    ld (mul_b), de
    ld d, l                     ; al * bl
    mul d, e
    ld (mul_r), de
    ld hl, 0
    ld (mul_r + 2), hl
    ld a, (mul_a)               ; + al * bh << 8
    ld d, a
    ld a, (mul_b + 1)
    ld e, a
    mul d, e
    call mul_add8
    ld a, (mul_a + 1)           ; + ah * bl << 8
    ld d, a
    ld a, (mul_b)
    ld e, a
    mul d, e
    call mul_add8
    ld a, (mul_a + 1)           ; + ah * bh << 16
    ld d, a
    ld a, (mul_b + 1)
    ld e, a
    mul d, e
    ld hl, (mul_r + 2)
    add hl, de
    ex de, hl
    ld hl, (mul_r)
    ret
mul_add8:                       ; mul_r += DE << 8
    ld hl, (mul_r + 1)
    add hl, de
    ld (mul_r + 1), hl
    ret nc
    ld hl, mul_r + 3
    inc (hl)
    ret

;---- udiv32(n, d) __z88dk_callee: g_udiv_rem:n / d, the remainder to g_udiv_rem (arith.h).
; Restoring division, a bit at a time: DEHL the dividend, the quotient shifted in behind it;
; HL' the remainder, BC' d.
_udiv32:
    pop bc                      ; (the return address)
    pop hl
    pop de
    exx
    pop bc
    ld hl, (_g_udiv_rem)
    exx
    push bc
    ld b, 32
ud_loop:
    add hl, hl
    rl e
    rl d
    exx
    adc hl, hl
    jr c, ud_over
    sbc hl, bc                  ; (no carry here)
    jr nc, ud_one
    add hl, bc
    exx
    djnz ud_loop
    jr ud_done
ud_over:
    or a
    sbc hl, bc
ud_one:
    exx
    inc l
    djnz ud_loop
ud_done:
    exx
    ld (_g_udiv_rem), hl
    exx
    ret

    SECTION PAGE_48
silent_sample:
    defb 0x80

    SECTION PAGE_48
ch_left:  defs 1
ch_maxn:  defs 1
ch_rem:   defs 1
ch_k:     defs 1
ch_pos:   defs 2
ch_src0:  defs 2
mul_a:    defs 2
mul_b:    defs 2
mul_r:    defs 4
