/* The title menu: the original's GameStartMenu (level.c), the Next's way - no mouse.
 *
 * The original's picture (PICT_302: tools/build_assets.py menu_screen), its items lit as the
 * original lights the one under the mouse; the cursor keys, either player's controls or a
 * joystick move between them, ENTER, SPACE or fire chooses.  Blobs fall down both sides and
 * splat at the bottom, as the original's (without its game of catching them with the mouse).
 * The title's song plays (ChooseMusic(13)).
 *
 * On the Next in the front end's bank (far.h). */
#ifndef MENU_H
#define MENU_H

#include <stdint.h>

/* The items, in tools/build_assets.py MENU_RECTS' order */
#define MENU_TUTORIAL 0
#define MENU_1P 1
#define MENU_2P 2
#define MENU_SOLITAIRE 3
#define MENU_HISCORES 4
#define MENU_SETTINGS 5 /* (the original's "Controls", relettered "Settings": build_assets.py) */
#define MENU_QUIT 6
#define MENU_AGAIN 255 /* (TitleMenu's result: the menu again - from the start - after the download) */

/* The menu shown until an item is chosen: that item */
uint8_t TitleMenu(void);

/* (menu.c) the end of the demo (no candy.dat): what it has, and the rest to get, until a key */
void PortDemoEnd(void);
uint8_t PortDemoKey(void); /* (a key: 1 for ENTER, SPACE or fire; download.c's) */

/* (menu.c) a line of the demo's end and its download's screen: row, text (capitals; the font has
 * no lower case), bright (yellow) or not */
void PortDownloadText(uint8_t row, const char *text, uint8_t bright);

/* (menu.c) the start: the video, the pack, the settings, the music, the game's: nonzero if the
 * pack is not there; each game's start: the menu's item (or the test hooks', main.c g_start_level
 * ...) begun - nonzero for Quit */
uint8_t PortStartup(void);
uint8_t PortMenu(void);

#endif
