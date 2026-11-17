/* The music, for the platform (the game's own calls are the original's, in src/game/music.h:
 * ChooseMusic, FastMusic...).
 *
 * On the Next, s3mplay's replayer and mixer (src/s3m/) play a song from the data pack (its
 * SONG_n assets) through the DACs, driven by the copper: the line interrupt sends it each half
 * frame's samples and mixes the next ones (music_isr.asm, music_engine.c), whatever the game is
 * doing, which gets the time left.  Memory: next_mem.h.  The same interrupt counts the half
 * frames, which is the game's clock (video_frame), and puts up the sprites at line 240.
 *
 * Once started (ChooseMusic), it runs to the end, a song or silence (ChooseMusic(-1)).  While
 * a song is loaded it is quiet (music_quiet), until video_frame (music_resume): the song is not
 * mixed, as its loader uses the mixer's pages, but the sound effects play on, the AY's and the
 * samples.  While the pack is read (pack_next.c: a screen, the settings) the song plays on, but
 * the half frames are not counted (music_hold, until video_frame), the game's clock stopped, so
 * that the game does not hurry after.  The interrupts are off only during each esxDOS call
 * (DivMMC is over the bottom 16K, where the interrupt maps its pages), so the pack is read a
 * little at a time (PACK_CHUNK): an interrupt held off long, the copper plays its last frame
 * again.
 *
 * The host build plays nothing yet (music_host.c). */
#ifndef MUSIC_PLAY_H
#define MUSIC_PLAY_H

#include <stdbool.h>
#include <stdint.h>

/* Once, before the game: the machine's timing */
void music_init(void);
/* The refresh rate made config.h's g_force_hz (or the machine's own, if 0), the song playing
 * started again at it (the settings menu) */
void music_set_hz(void);
/* Song WHICH is loaded and playing (not stopped by ChooseMusic(-1)) */
bool music_is_playing(short which);

#ifdef __Z88DK_ZXNEXT__
/* Running (the interrupt on): the half frames are counted */
extern uint8_t g_mus_running;
/* Half frames, counted by the interrupt while running (mod 256): two at a time, at line 240, so
 * that the game's ticks come due at the frame's start, just after the sprites go up and with a
 * whole frame to be done in.  (Counted at each half, a tick due at the second half's line began
 * after that half's mixing, with less than half a frame left before line 240: the menu missed
 * frames at the title song's rate - notes/progress.md, 2026-11-12) */
extern volatile uint8_t g_mus_halves;
/* Frames, counted by the interrupt at line 240 while running (mod 256) */
extern volatile uint8_t g_mus_frames;
/* A frame's raster lines */
extern uint16_t g_mus_lines;
extern bool g_mus_hz60;
/* Tenths of a game tick (a 60th of a second) a half frame: 5 at 60Hz, 6 at 50Hz */
extern uint8_t g_mus_tenths;
/* Halves the copper had to play again, as none was mixed in time */
extern uint16_t g_mus_late;

/* Quiet (above), for the pack's reads: a no-op if not running */
void music_quiet(void);
/* (pack_next.c) the game's clock stopped (not the song) until video_frame */
void music_hold(void);
/* Stopped (the copper, the interrupt; the AY's effects held), to start a song: a no-op if not
 * running */
void music_stop(void);
/* Not quiet; and running again after music_stop, where the song was (or not, if it was never
 * started) */
void music_resume(void);
#endif

#endif
