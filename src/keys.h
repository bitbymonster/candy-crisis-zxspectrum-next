/* The controls' keys, which the settings menu can change and the settings file (config.h) keeps
 * (from rainbowislands' keys.h).
 *
 * A key is a code: row * 8 + bit for the Spectrum's 8x5 matrix (row r read at port
 * (~(1 << r)) << 8 | 0xfe: CAPS Z X C V, A S D F G, Q W E R T, 1 2 3 4 5, 0 9 8 7 6, P O I U Y,
 * ENTER L K J H, SPACE SYMB M N B), and 64 + bit, 72 + bit for the Next's extended keys as
 * NR 0xB0 (RIGHT LEFT DOWN UP . , " ;) and NR 0xB1 (EXTEND CAPSLOCK GRAPH TRUE INV BREAK EDIT
 * DELETE) give them - read on their own, since video_init sets NR 0x68 bit 4 (they no longer
 * also press their Spectrum pairs: BREAK is not CAPS + SPACE, LEFT not CAPS + 5).
 *
 * Each player has four controls (left, right, rotate, drop: the original's), each up to two
 * keys, and a joystick port (Kempston or Mega Drive: 1 at port 0x1F, 2 at 0x37, or 0 none),
 * whose left and right move, up or fire rotates, down drops.  By default player 1 has E, T, R, A
 * and joystick 1, player 2 the cursor keys and joystick 2 - the same in a game of one player or
 * two.  candy.ini's keys= and keys2= (config.h) set them: the four controls' keys, by name, in
 * that order, the two of one joined by '+' (keys=E,T,R+SPACE,A); joystick=, joystick2= (0-2).
 *
 * The menus' controls (input_menu): the cursor keys, either player's controls (rotate up, drop
 * down) and joysticks; ENTER, SPACE or fire chooses, BREAK goes back.
 *
 * The tables and the reading are in main memory (input.c, input_next.c / input_sdl.c: the
 * music's interrupt samples the keys); the rest of this (keys.c) is the front end's, on the Next
 * in its bank. */
#ifndef KEYS_H
#define KEYS_H

#include <stdint.h>

#define PLAYERS 2
#define KEY_CONTROLS 4 /* left, right, rotate, drop */
#define KEY_LEFT 0
#define KEY_RIGHT 1
#define KEY_ROTATE 2
#define KEY_DROP 3
#define KEY_NONE 0xff
#define KEY_CODES 80
#define KEY_ENTER (6 * 8 + 0)
#define KEY_SPACE (7 * 8 + 0)
#define KEY_CUR_RIGHT (64 + 0)
#define KEY_CUR_LEFT (64 + 1)
#define KEY_CUR_DOWN (64 + 2)
#define KEY_CUR_UP (64 + 3)
#define KEY_BREAK (72 + 5)
#define KEY_DELETE (72 + 7)
#define KEY_CAPS 0
#define KEY_SYMB (7 * 8 + 1)

extern uint8_t g_keys[PLAYERS][KEY_CONTROLS][2];
extern uint8_t g_joystick[PLAYERS]; /* 0 none, 1 port 0x1F, 2 port 0x37 */

/* The keys down (as of the last input_read): the matrix's rows 0-7 (5 bits), NR 0xB0, NR 0xB1,
 * active high; and the joysticks' ports (0 if none: a port reading 0xFF) */
extern uint8_t g_key_rows[10];
extern uint8_t g_joy[2];

/* (each build its own: input_next.c, input_sdl.c) the keys and joysticks into g_key_rows and
 * g_joy: down now, or (on the Next) at any of the music's frames since the last */
void input_read(void);

/* (input.c) a key down, as of the last input_read */
uint8_t key_down(uint8_t code);

/* (input.c) a player's controls' keys down: bit k for control k (KEY_LEFT...) */
#ifdef __SDCC
uint8_t keys_held(uint8_t player) __z88dk_fastcall; /* (on the Next in Z80 code: input_asm.asm) */
#else
uint8_t keys_held(uint8_t player);
#endif

/* (keys.c) the menus' controls held now (input_read first): M_* */
#define M_UP 0x01
#define M_DOWN 0x02
#define M_LEFT 0x04
#define M_RIGHT 0x08
#define M_SELECT 0x10
#define M_BACK 0x20
uint8_t input_menu(void);

/* (keys.c) the default keys and joysticks, both players' */
void keys_init(void);
/* (keys.c) a player's default keys and joystick */
void keys_default(uint8_t player);
/* (keys.c) the first key down but BREAK, or KEY_NONE */
uint8_t keys_any(void);
/* (keys.c) a key's name into out (at most 8 characters, no 0 after): its length */
uint8_t key_name(uint8_t code, char *out);
/* (keys.c) candy.ini's keys= (player 0) or keys2= value (vlen characters at val): 0 if it is not
 * one, and nothing changed */
uint8_t keys_parse(uint8_t player, const char *val, uint8_t vlen);
/* (keys.c) the lines "keys=...", "keys2=...", "joystick=n", "joystick2=n" into out, those that
 * are not the default: their length (at most KEYS_TEXT) */
uint16_t keys_text(char *out);
#define KEYS_TEXT (2 * (6 + 4 * 18) + 2 * 12)

#endif
