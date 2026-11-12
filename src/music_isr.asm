; The music's line interrupt (music.h), and what must be in main memory to drive it: the copper's
; DMA, and calls into the music's pages with them mapped (next_mem.h).
;
; The copper plays a frame's samples from its program's two halves (s3mplay's next_main.c), each
; written while it plays the other: the first half (the frame's top) at line 240, from the ring's
; slot g_mus_r when it is even, the second at g_mus_line2, half a frame earlier, when odd.  Then:
;   * at line 240, the sprites the game has finished with go up (video_next.c video_sprites_isr),
;     the controls are sampled (input_next.c input_sample: a tap between slow ticks kept), and a
;     frame of the AY's sound effects is due (sound_play.h: played with the mixing);
;   * the ring is mixed full again (music_engine.c mus_fill), with the music's pages mapped in
;     place of the game's (MMU0-3, and MMU6-7 for the samples), on a stack of its own in its data
;     page (MUS_STACK: the game's has little room), and the interrupts on, so that the next half's
;     goes out in time even if this mixing is long; that one (nested) does not mix.
; Everything the game had - its registers, the alternate set, its pages, the next register it
; had selected - is put back after.

        SECTION code_user

        PUBLIC  _music_isr, _mus_install, _mus_call
        PUBLIC  _g_mus_r, _g_mus_w, _g_mus_halves, _g_mus_late, _g_mus_line2, _g_mus_frames
        PUBLIC  _g_mus_half_bytes, _g_mus_src, _g_mus_off, _g_mus_fast
        PUBLIC  _g_sfx_q, _g_sfx_head, _g_sfx_due, _g_sfx_pcm, _g_sfx_reset, _g_mus_quiet
        EXTERN  _mus_fill, _video_sprites_isr, _input_sample

VOL_PAGE        equ 52          ; (next_mem.h)
SLOT_PAGE       equ 54
MUS_DATA_PAGE   equ 55
MUS_CODE_PAGE   equ 48
SLOT_HI         equ 0x20        ; (SLOT_ADDR, SLOT_SIZE 0x400: slot k at 0x2000 + k * 0x400)
LINE_TOP        equ 240         ; (the first half's line, and the sprites')
MUS_STACK       equ 0x6000      ; (next_mem.h: the top of MUS_DATA_PAGE)

_music_isr:
        push    af
        push    bc
        push    de
        push    hl
        push    ix
        push    iy
        ex      af, af'
        push    af
        exx
        push    bc
        push    de
        push    hl
        ld      bc, 0x243b
        in      a, (c)
        push    af                      ; (the next register the game had selected)

        ; this half: E = 0 the first (at line 240), 1 the second; the next line, the other's
        ld      a, (_g_mus_r)
        and     1
        ld      e, a
        ld      a, (_g_mus_line2)
        jr      z, isr_next
        ld      a, LINE_TOP
isr_next:
        nextreg 0x23, a

        ; slot g_mus_r to the copper, if mixed (else it plays the last frame's half again)
        ld      a, (_g_mus_w)
        ld      hl, _g_mus_r
        sub     (hl)
        jr      z, isr_late
        jp      m, isr_late
        ld      a, 0x51                 ; (MMU1 borrowed for the ring's page)
        out     (c), a
        inc     b
        in      a, (c)
        push    af
        nextreg 0x51, SLOT_PAGE
        ld      a, (hl)
        and     3
        add     a, a
        add     a, a
        add     a, SLOT_HI
        ld      h, a
        ld      l, 0
        ld      (_g_mus_src), hl
        ld      hl, 0
        bit     0, e
        jr      z, isr_first
        ld      hl, (_g_mus_half_bytes)
isr_first:
        ld      (_g_mus_off), hl
        push    de
        call    _mus_install
        pop     de
        pop     af
        nextreg 0x51, a
        jr      isr_sent
isr_late:
        ld      hl, (_g_mus_late)
        inc     hl
        ld      (_g_mus_late), hl
isr_sent:
        ld      hl, _g_mus_r
        inc     (hl)
        ld      a, (_g_mus_quiet)       ; (the clock stopped while the pack is read, or a song: music.h)
        or      a
        jr      nz, isr_counted
        bit     0, e                    ; (two at line 240, none at the second half's: music.h)
        jr      nz, isr_counted
        ld      hl, _g_mus_halves
        inc     (hl)
        inc     (hl)
isr_counted:

        ; at line 240, the sprites, the controls sampled, the sound effects' frame due
        bit     0, e
        jr      nz, isr_mix
        ld      hl, _g_sfx_due
        inc     (hl)
        ld      hl, _g_mus_frames
        inc     (hl)
        call    _video_sprites_isr
        call    _input_sample
isr_mix:

        ; the ring mixed full again, unless this interrupt came while doing so
        ld      a, (mus_busy)
        or      a
        jr      nz, isr_done
        inc     a
        ld      (mus_busy), a
        call    isr_reti                ; (this interrupt over for the interrupt controller)
        ld      hl, _mus_fill
        ld      a, MUS_CODE_PAGE
        call    mus_call_isr            ; (the interrupts on meanwhile)
        xor     a
        ld      (mus_busy), a

isr_done:
        pop     af
        ld      bc, 0x243b
        out     (c), a
        pop     hl
        pop     de
        pop     bc
        exx
        pop     af
        ex      af, af'
        pop     iy
        pop     ix
        pop     hl
        pop     de
        pop     bc
        pop     af
        ei
        reti

; The Next's hardware IM 2 is a daisy chain's: an interrupt is in service until a RETI, and until
; then it can't come again - so the next half's would wait for this one's mixing to end, and its
; half would play the last frame's again.  So a RETI to here before mixing.
isr_reti:
        reti

; _mus_call: the function at HL called with the music's pages mapped - the volume tables at
; 0x0000, its data at 0x4000, page A at 0x6000 (its code, or the loader's) - and the pages that
; were there (MMU0-3, MMU6-7) put back after.  For C: mus_call_c(page, fn) is in music_next.c.
; mus_call_isr: the same on the music's own stack, with the interrupts on (from the interrupt).
_mus_call:
        ld      e, 0
        jr      mus_call_go
mus_call_isr:
        ld      e, 1
mus_call_go:
        ex      af, af'
        ld      bc, 0x243b
        ld      d, 0x50
        call    mus_get                 ; MMU0
        push    af
        call    mus_get                 ; MMU1
        push    af
        call    mus_get                 ; MMU2
        push    af
        call    mus_get                 ; MMU3
        push    af
        ld      d, 0x56
        call    mus_get                 ; MMU6
        push    af
        call    mus_get                 ; MMU7
        push    af
        nextreg 0x50, VOL_PAGE
        nextreg 0x51, VOL_PAGE + 1
        nextreg 0x52, MUS_DATA_PAGE
        ex      af, af'
        nextreg 0x53, a
        bit     0, e
        jr      nz, mus_call_own
        ld      de, mus_back
        push    de
        jp      (hl)
mus_call_own:
        ld      (mus_sp), sp
        ld      sp, MUS_STACK
        ld      de, mus_back_own
        push    de
        ei
        jp      (hl)
mus_back_own:
        di
        ld      sp, (mus_sp)
mus_back:
        pop     af
        nextreg 0x57, a
        pop     af
        nextreg 0x56, a
        pop     af
        nextreg 0x53, a
        pop     af
        nextreg 0x52, a
        pop     af
        nextreg 0x51, a
        pop     af
        nextreg 0x50, a
        ret

; A = next register D (BC = 0x243b), and D on to the next
mus_get:
        out     (c), d
        inc     b
        in      a, (c)
        dec     b
        inc     d
        ret

; _mus_install: g_mus_half_bytes of a half's program from g_mus_src (mapped) to the copper's
; program at g_mus_off, by DMA (s3mplay's next_main.c s_install and s_dma_copper, after
; rainbowislands' sound.c).  The copper keeps running (from the top at each frame).
_mus_install:
        ld      hl, (_g_mus_off)
        ld      a, l
        nextreg 0x61, a
        ld      a, h
        or      0xc0                    ; (NR 0x62: restart at each frame)
        nextreg 0x62, a
        ld      hl, (_g_mus_src)
        ld      (sdma_src), hl
        ld      hl, (_g_mus_half_bytes)
        ld      (sdma_len), hl
        ld      bc, 0x243b              ; NR 0x60: the copper's data
        ld      a, 0x60
        out     (c), a
        ld      hl, sdma_prog
        ld      bc, 0x106b              ; 16 bytes to port 0x6B
        otir
        ret
sdma_prog:
        defb    0x83                    ; WR6: disable
        defb    0x7d                    ; WR0: A -> B, port A address and block length follow
sdma_src:
        defw    0
sdma_len:
        defw    0
        defb    0x54, 0x02              ; WR1: port A memory, incrementing; cycle length 2
        defb    0x68, 0x02              ; WR2: port B I/O, fixed; cycle length 2
        defb    0xad                    ; WR4: continuous mode, port B address follows
        defw    0x253b                  ; the next registers' data port
        defb    0x82                    ; WR5: stop at the end of the block
        defb    0xcf                    ; WR6: load
        defb    0x87                    ; WR6: enable

        SECTION bss_user

_g_mus_r:       defb 0                  ; the ring's halves sent (the next to send: & 3)
_g_mus_w:       defb 0                  ; and mixed (the next to mix)
_g_mus_halves:  defb 0                  ; half frames, counted (music.h)
_g_mus_frames:  defb 0                  ; frames, counted at line 240 (music.h)
_g_mus_line2:   defb 0                  ; the second half's line
_g_mus_fast:    defb 0                  ; FastMusic (mixer.c)
_g_mus_quiet:   defb 0                  ; bit 0 a song loading: not mixed; bit 1 the pack read (music.h)
mus_busy:       defb 0                  ; mixing (in an interrupt)
mus_sp:         defw 0                  ; (the game's stack, while on the music's)
_g_mus_late:    defw 0
_g_mus_half_bytes: defw 0               ; a half's program: 8 bytes a sample
_g_mus_src:     defw 0
_g_mus_off:     defw 0
_g_sfx_q:       defs 16                 ; (sound_play.h: SFX_QUEUE x 2)
_g_sfx_head:    defb 0
_g_sfx_due:     defb 0
_g_sfx_pcm:     defb 0

        SECTION data_user

_g_sfx_reset:   defb 1                  ; (the first frame sends every register: sound_play.h)
