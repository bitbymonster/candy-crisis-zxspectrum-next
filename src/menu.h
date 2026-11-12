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

/* The menu shown until an item is chosen: that item */
uint8_t TitleMenu(void);

#endif
