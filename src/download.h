/* The demo's download of candy.dat over the ESP-01 WiFi module (lib/zxnet; notes/design.md
 * "Demo"), offered by menu.c (PortOfferDownload, the settings page).  Next build only; in bank 3 with the library. */
#ifndef DOWNLOAD_H
#define DOWNLOAD_H

#include <stdint.h>

/* The whole download and its screen (the text on the tilemap, over what is there): 1 if candy.dat
 * is now on the card and the pack is complete (g_pack_full), else 0 with the reason shown.  The
 * song is stopped meanwhile (the receive runs with the interrupts off) and left stopped. */
uint8_t download_candy(void);

/* Whether the WiFi can be used: the module answers and has an address (at its own baud, closed
 * again).  The song is stopped, as for the download. */
uint8_t download_wifi(void);

/* The offer, on a screen loaded and its yellow set (menu.c): the WiFi checked, the offer made, and
 * if taken the download, each with its keys.  1 if the whole game is there now.  settings: the
 * title for the settings page's (else the game's, wanting the next level) */
uint8_t download_ask(uint8_t settings);

#endif
