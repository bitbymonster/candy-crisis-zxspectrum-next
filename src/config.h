/* The player's settings, from a text file beside the game (from rainbowislands' config.h).
 *
 * candy.ini: lines of key=value, as the Next's own c:/machines/next/config.ini (spaces around
 * either are ignored; lines starting ';' or '#', and unknown keys, are skipped, and kept when
 * the file is written).
 *
 *   keys=..., keys2=...  each player's keys, joystick=n, joystick2=n their joystick ports
 *                 (keys.h; written by the settings menu, only those not the default)
 *   force_hz=50, force_hz=60  the Next's refresh rate set at the start (g_force_hz); without
 *                 it (or 0), the machine's left as it is (written by the settings menu if set)
 *   hiscore=SCORE NAME  the high scores, best first, ten lines (src/game/hiscore.c's table:
 *                 written once it is not the original's, at each new one and with the settings)
 *   combo=VALUE A B M G LV X R PLAYER GRID NAME  the best combo (hiscore.c's Combo, so written):
 *                 the numbers in decimal, the grid's 78 cells a hex digit each, by columns
 *
 * On the Next the file is read and written with NextZXOS's esxDOS API (pack_next.c pack_call),
 * from the current directory: the game's own, when it is started from the Browser.  The music
 * stops for it (video_frame starts it again).  In the front end's bank (far.h), its text too. */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

#define CONFIG_FILE "candy.ini"
#define CONFIG_MAX 1024 /* bytes of the file read: more, and it is not written over */

/* The refresh rate asked for (force_hz): 0 the machine's own, 50 or 60 (main.c; music_play.h
 * music_init sets it, music_set_hz changes it) */
extern uint8_t g_force_hz;

/* The default settings, then the file's (none if there is no file) */
void config_load(void);
/* (config.c) development builds' test settings (dev.h CC_DEV; 0 in a release's): the level the
 * one-player games start at (level=1-12; 0 the first), the end of the game's pictures at the
 * start (ending=1), before the menu */
extern uint8_t g_dev_level, g_dev_ending;
/* The settings the menus and the game change (the high scores) into the file, in place of those
 * there (the rest kept as it was): 1 if written */
uint8_t config_save(void);

#endif
