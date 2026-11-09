/* What draw.c shares with draw_column.c (in a bank of its own on the Next: main memory is full) */
#ifndef DRAW_LOCAL_H
#define DRAW_LOCAL_H

#include <stdint.h>

/* floor(2v / 3) (draw.c; on the Next draw_asm.asm) */
#ifdef __SDCC
int16_t two_thirds( int16_t v ) __z88dk_fastcall;
#else
int16_t two_thirds( int16_t v );
#endif
/* A board's sprites this tick (draw.c: its sprite surface, drawn there; DrawCleanSprites) */
#define SPRITES_A_BOARD 32
typedef struct { MRect r; uint8_t pattern, pal; } Sprite;
extern Sprite draw_sprites[2][SPRITES_A_BOARD];
extern uint8_t draw_sprite_count[2];
/* Where SurfaceDrawBoard last drew on each board's sprite surface this frame (draw.c) */
extern MRect draw_redrawn[2];
extern uint8_t draw_redrawing[2];
/* The texts over the boards (draw_column.c): the chain score shown this tick, the round's texts
 * shown; player p's sprites from sprite n on (the next free one returned); none shown, and their
 * colours set (at a screen's loading) */
extern uint8_t draw_zap_shown[2], draw_win_shown[2];
uint8_t draw_text_sprites( uint8_t p, uint8_t n );
/* The scorch over the charred blobs (draw_column.c): from sprite n on, the next free returned */
uint8_t draw_scorch_sprites( uint8_t n );
void draw_text_init( void );
/* A blob's palette (draw.c) */
uint8_t draw_blob_pal( int blob, int charred );

#endif
