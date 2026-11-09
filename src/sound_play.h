/* The sound effects on the Next (the game's own calls are the original's, src/game/soundfx.h:
 * PlayStereoFrequency and the others, in sound_next.c).
 *
 * Most are played on the AY chips, as tables made from the original's samples (tools/sfx_ay.py,
 * in the build's sfx_data.h): a player's on a chip of its own, heard on its side only - the left
 * player's on AY 0, left; the right's on AY 1, right; the rest (PlayMono) on AY 2, both - each
 * chip's three channels for three at once.  The interrupt plays them, a frame each frame at line
 * 240, with the music's pages (sfx_engine.c, in MUS_CODE_PAGE).
 *
 * The two that the original plays with the music stopped (kLoss, kVictory, after ChooseMusic(-1))
 * are its samples, played by the music's engine through the DACs in the song's place
 * (music_engine.c), from far memory (next_mem.h SFX_PAGE).
 *
 * The requests, from the game to the interrupt, are in main memory (music_isr.asm). */
#ifndef SOUND_PLAY_H
#define SOUND_PLAY_H

#include <stdint.h>

#define SFX_QUEUE 8 /* (a power of 2) */
#define SFX_CHIP_MONO 2

/* AY effects asked for: g_sfx_q[n & (SFX_QUEUE - 1)] the n-th, which | chip << 5 then freq
 * (soundfx.c PlayStereoFrequency's); g_sfx_head counts them (mod 256), the player its own */
extern uint8_t g_sfx_q[SFX_QUEUE][2];
extern volatile uint8_t g_sfx_head;
/* Frames due for the AY effects: one more at each line 240 */
extern volatile uint8_t g_sfx_due;
/* The chips silenced by the game (music_halt): the player to send them all again */
extern volatile uint8_t g_sfx_reset;
/* A sample asked for: 1 + its number in the pack's SFX_PCM (0 kLoss, 1 kVictory); 0, none */
extern volatile uint8_t g_sfx_pcm;

#endif
