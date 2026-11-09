/* The player's settings, from a text file beside the game (from rainbowislands' config.h).
 *
 * candy.ini: lines of key=value, as the Next's own c:/machines/next/config.ini (spaces around
 * either are ignored; lines starting ';' or '#', and unknown keys, are skipped, and kept when
 * the file is written).
 *
 *   keys=..., keys2=...  each player's keys, joystick=n, joystick2=n their joystick ports
 *                 (keys.h; written by the controls menu, only those not the default)
 *
 * On the Next the file is read and written with NextZXOS's esxDOS API (pack_next.c pack_call),
 * from the current directory: the game's own, when it is started from the Browser.  The music
 * stops for it (video_frame starts it again).  In the front end's bank (far.h), its text too. */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

#define CONFIG_FILE "candy.ini"
#define CONFIG_MAX 1024 /* bytes of the file read: more, and it is not written over */

/* The default settings, then the file's (none if there is no file) */
void config_load(void);
/* The settings the menus change into the file, in place of those there (the rest kept as it
 * was): 1 if written */
uint8_t config_save(void);

#endif
