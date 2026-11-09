/* The port's display (src/game/draw.h): what the game's code draws, on the Next's layers
 * (video.h).  The original draws into SDL surfaces at rects in 24-pixel board coordinates; here,
 * at two thirds of that (16-pixel blobs):
 *
 *   a board's surface (playerSurface)           tiles: the board's blobs and grays, snapped to
 *                                               the 8-pixel grid (half a cell is 8 pixels)
 *   a board's sprite surface (playerSpriteSurface)  a list of sprites, as the original's surface
 *                                               holds what moves over the board: drawn there,
 *                                               cleaned away by CleanSpriteArea; and begun
 *                                               again each tick (DrawBeginTick), as everything
 *                                               the original draws there is an animation it
 *                                               draws again each tick.  But where the
 *                                               original drew the board's picture on that surface
 *                                               (a column bouncing, a losing board falling: it
 *                                               then draws the column's blobs again there), the
 *                                               tiles are cleared and those blobs drawn as tiles,
 *                                               snapped to the grid
 *   the falling pair, the next windows          sprites of their own
 *   the score, the stage                        the original's digits, as tiles
 *   the gray monitor                            tiles
 *
 * Not yet (each "(not yet)"): the hint glow, the shadows, the bomb's blast, the floating chain
 * scores, the opponent, the texts of a round won. */
#include <string.h>

#include "main.h"
#include "gworld.h"
#include "graphics.h"
#include "blitter.h"
#include "score.h"
#include "level.h"

#include "assets.h"
#include "video.h"
#include "draw_local.h"

static char s_tokens[8];
struct SDL_Surface *g_drawSurface;
SDL_Surface *playerSurface[2] = { (SDL_Surface *)&s_tokens[0], (SDL_Surface *)&s_tokens[1] };
SDL_Surface *playerSpriteSurface[2] = { (SDL_Surface *)&s_tokens[2], (SDL_Surface *)&s_tokens[3] };
SDL_Surface *blastSurface = (SDL_Surface *)&s_tokens[4];
SDL_Surface *blastMaskSurface = (SDL_Surface *)&s_tokens[5];

static const int16_t s_board_x[2] = { BOARD0_X, BOARD1_X };
#define BOARD_ROW0 ((BOARD0_Y - TILE_Y0) / 8)   /* (the board's top tile row) */

/* ---- the surface drawn into (the original's SDLU_AcquireSurface, SDLU_ReleaseSurface) ---- */

static SDL_Surface *s_acquired[8];
static uint8_t s_depth;

void DrawAcquire( SDL_Surface *s )
{
	if( s_depth < 8 )
		s_acquired[s_depth++] = g_drawSurface;
	g_drawSurface = s;
}

void DrawRelease( void )
{
	if( s_depth )
		g_drawSurface = s_acquired[--s_depth];
}

/* ---- coordinates ---- */

/* floor(2v / 3), as the original's v * 2 / 3 (left >= 0) and its rounding down of a negative top;
 * on the Next without a division (draw_asm.asm) */
#ifndef __SDCC
int16_t two_thirds( int16_t v )
{
	int16_t w = v * 2;
	return w >= 0 ? w / 3 : ( w - 2 ) / 3;
}
#endif

/* A rect's top left, in the screen's pixels, for player p's board (row 0 of the grid is above
 * the board) */
static int16_t s_x( uint8_t p, int16_t left )
{
	return s_board_x[p] + two_thirds( left );
}

static int16_t s_y( int16_t top )
{
	return BOARD0_Y + two_thirds( top - kBlobVertSize );
}

/* The player whose board a surface is, or -1 */
static int8_t s_player( SDL_Surface *s, uint8_t *sprites )
{
	*sprites = 0;
	if( s == playerSurface[0] ) return 0;
	if( s == playerSurface[1] ) return 1;
	*sprites = 1;
	if( s == playerSpriteSurface[0] ) return 0;
	if( s == playerSpriteSurface[1] ) return 1;
	return -1;
}

/* ---- the boards' tiles ---- */

/* A 16x16 frame's four tiles (first, first + 1: the top; + 2, + 3: the bottom) at the screen's
 * x, y snapped to the grid, within player p's board */
static void s_frame_tiles( uint8_t p, int16_t x, int16_t y, uint16_t first, uint8_t pal )
{
	int16_t col = x / 8, row = ( y - TILE_Y0 + 4 ) >> 3;
	int16_t left = s_board_x[p] / 8;
	uint8_t i;
	/* (all four within the board, as most are: at once) */
	if( x >= 0 && col >= left && col + 1 < left + 12 && row >= BOARD_ROW0 && row + 1 < BOARD_ROW0 + 24 )
	{
		video_tile4( (uint8_t)col, (uint8_t)row, first, pal );
		return;
	}
	for( i=0; i<4; i++ )
	{
		int16_t c = col + ( i & 1 ), r = row + ( i >> 1 );
		if( c >= left && c < left + 12 && r >= BOARD_ROW0 && r < BOARD_ROW0 + 24 )
			video_tile( (uint8_t)c, (uint8_t)r, first + i, pal );
	}
}

/* The tiles of player p's board under a rect (24-pixel coordinates), blank */
static void s_clear_tiles( uint8_t p, const MRect *r )
{
	int16_t c0 = s_x( p, r->left ) / 8, c1 = ( s_x( p, r->right ) + 7 ) / 8;
	int16_t r0 = ( s_y( r->top ) - TILE_Y0 ) >> 3, r1 = ( s_y( r->bottom ) - TILE_Y0 + 7 ) >> 3;
	int16_t left = s_board_x[p] / 8;
	if( c0 < left ) c0 = left;
	if( c1 > left + 12 ) c1 = left + 12;
	if( r0 < BOARD_ROW0 ) r0 = BOARD_ROW0;
	if( r1 > BOARD_ROW0 + 24 ) r1 = BOARD_ROW0 + 24;
	if( r1 > r0 && c1 > c0 )
		video_clear( (uint8_t)c0, (uint8_t)r0, (uint8_t)( c1 - c0 ), (uint8_t)( r1 - r0 ) );
}

/* ---- the boards' sprite lists ---- */

/* (draw_local.h: SPRITES_A_BOARD, Sprite) */
Sprite draw_sprites[2][SPRITES_A_BOARD];
uint8_t draw_sprite_count[2];
#define s_sprites draw_sprites
#define s_sprite_count draw_sprite_count

static void s_add_sprite( uint8_t p, const MRect *r, uint8_t pattern, uint8_t pal )
{
	Sprite *s;
	if( s_sprite_count[p] >= SPRITES_A_BOARD )
		return;
	s = &s_sprites[p][s_sprite_count[p]++];
	s->r = *r;
	s->pattern = pattern;
	s->pal = pal;
}

void DrawBeginTick( void )
{
	s_sprite_count[0] = s_sprite_count[1] = 0;
	draw_zap_shown[0] = draw_zap_shown[1] = 0; /* (the chain scores: drawn again each tick) */
}

int DrawSpriteCount( int player )
{
	return s_sprite_count[player];
}

/* (on the Next in Z80 code, draw_asm.asm: the same) */
#ifndef __SDCC
void DrawCleanSprites( int player, const MRect *myRect )
{
	uint8_t i = 0;
	while( i < s_sprite_count[player] )
	{
		const MRect *r = &s_sprites[player][i].r;
		if( r->left < myRect->right && r->right > myRect->left &&
		    r->top < myRect->bottom && r->bottom > myRect->top )
			s_sprites[player][i] = s_sprites[player][--s_sprite_count[player]];
		else
			i++;
	}
}
#endif

/* Where the board's picture was last drawn on each sprite surface (SurfaceDrawBoard), for the
 * frame: what is drawn within it there is the board's own blobs again, drawn as tiles */
MRect draw_redrawn[2]; /* (draw_local.h) */
uint8_t draw_redrawing[2];
#define s_redrawn draw_redrawn
#define s_redrawing draw_redrawing

static uint8_t s_in_redrawn( uint8_t p, const MRect *r )
{
	const MRect *a = &s_redrawn[p];
	return s_redrawing[p] && r->left >= a->left && r->right <= a->right &&
	       r->top >= a->top - kBlobVertSize / 2 && r->bottom <= a->bottom + kBlobVertSize / 2;
}

/* A blob's palette: its colour's, darker while its charring is strong (draw_local.h) */
uint8_t draw_blob_pal( int blob, int charred )
{
	uint8_t pal = (uint8_t)( blob - kFirstBlob );
	if( ( charred & 0x0F ) && ( charred & 0xF0 ) >= 0x60 )
		pal += PAL_CHARRED;
	return pal;
}

/* A blob's rect on its cell of player p's board, below the board's top (the grid's row 0 is
 * above it): its four tiles' top left at *col, *row.  The original draws most blobs there (a
 * board's own, a dying one): for them the tiles are written directly, four at once, not through
 * the clearing and the clipping (s_clear_tiles, s_frame_tiles: what those would write, the same) */
static uint8_t s_on_cell( uint8_t p, const MRect *r, uint8_t *col, uint8_t *row )
{
	int16_t x, y;
	if( r->right - r->left != kBlobHorizSize || r->bottom - r->top != kBlobVertSize ||
	    r->top < kBlobVertSize || r->bottom > kBlobVertSize * kGridDown ||
	    r->left < 0 || r->right > kBlobHorizSize * kGridAcross )
		return 0;
	x = s_x( p, r->left );
	y = s_y( r->top ) - TILE_Y0;
	if( ( x & 7 ) || ( y & 7 ) )
		return 0;
	*col = (uint8_t)( x >> 3 );
	*row = (uint8_t)( y >> 3 );
	return 1;
}

/* A frame drawn at a rect into a board's surface or its sprite surface */
static void s_draw( uint8_t p, uint8_t sprites, const MRect *r, uint16_t tile, uint8_t pattern, uint8_t pal )
{
	uint8_t col, row;
	if( sprites && !s_in_redrawn( p, r ) )
		s_add_sprite( p, r, pattern, pal );
	else if( s_on_cell( p, r, &col, &row ) )
		video_tile4( col, row, tile, pal );
	else
		s_frame_tiles( p, s_x( p, r->left ), s_y( r->top ), tile, pal );
}

/* ---- the original's drawing functions (gworld.h, blitter.h) ---- */


void SurfaceDrawBoard( int player, const MRect *myRect )
{
	/* (the board's picture: here no tiles; on the sprite surface as well, which in the original
	 * hides the board's blobs beneath it - and the blobs drawn there next are the board's own) */
	uint8_t sprites, col, row;
	int8_t p = s_player( g_drawSurface, &sprites );
	if( s_on_cell( (uint8_t)player, myRect, &col, &row ) )
		video_tile4( col, row, TILE_BLANK, 0 ); /* (the same tiles: s_on_cell) */
	else
		s_clear_tiles( (uint8_t)player, myRect );
	if( sprites && p >= 0 )
	{
		s_redrawn[p] = *myRect;
		s_redrawing[p] = 1;
	}
}

void SurfaceDrawBlob( int player, const MRect *myRect, int blob, int state, int charred )
{
	uint8_t sprites;
	int8_t p = s_player( g_drawSurface, &sprites );
	uint8_t col, row;
	if( p < 0 ) p = (int8_t)player;
	if( !sprites && s_on_cell( (uint8_t)p, myRect, &col, &row ) )
	{
		/* (the cleared tiles then the blob's, at once: s_on_cell) */
		if( blob >= kFirstBlob && blob <= kLastBlob )
			video_tile4( col, row, TILE_BLOB + state * 4, draw_blob_pal( blob, charred ) );
		else
			video_tile4( col, row, TILE_BLANK, 0 );
		return;
	}
	if( !sprites )
		s_clear_tiles( (uint8_t)p, myRect );
	if( blob >= kFirstBlob && blob <= kLastBlob )
		s_draw( (uint8_t)p, sprites, myRect, TILE_BLOB + state * 4, (uint8_t)( SPR_BLOB + state ),
		        draw_blob_pal( blob, charred ) );
}

void SurfaceDrawAlpha( const MRect *myRect, int blob, int mask, int state )
{
	uint8_t sprites;
	int8_t p = s_player( g_drawSurface, &sprites );
	(void)mask;
	if( p < 0 || blob != kGray )
		return;
	s_draw( (uint8_t)p, sprites, myRect, TILE_GRAY + state * 4, (uint8_t)( SPR_GRAY + state ), PAL_GRAYS );
}

void DrawBoardGray( int player, int x, int y, int state )
{
	/* (s_on_cell's tiles for the cell's rect: SurfaceDrawBoard's blank, then the gray's) */
	if( y >= 1 )
		video_tile4( (uint8_t)( s_board_x[player] / 8 + x * 2 ), (uint8_t)( BOARD_ROW0 + ( y - 1 ) * 2 ),
		             TILE_GRAY + state * 4, PAL_GRAYS );
}

void DrawGrayChunk( int player, const MRect *myRect, int state )
{
	s_draw( (uint8_t)player, 1, myRect, TILE_GRAY + state * 4, (uint8_t)( SPR_GRAY + state ), PAL_GRAYS );
}

void SurfaceDrawSprite( const MRect *myRect, int blob, int state )
{
	uint8_t sprites;
	int8_t p = s_player( g_drawSurface, &sprites );
	if( p < 0 )
		return;
	if( blob >= kFirstBlob && blob <= kLastBlob )
		s_add_sprite( (uint8_t)p, myRect, (uint8_t)( SPR_BLOB + state ), (uint8_t)( blob - kFirstBlob ) );
	else if( blob == kGray )
		s_add_sprite( (uint8_t)p, myRect, (uint8_t)( SPR_GRAY + state ), PAL_GRAYS );
}

void SurfaceDrawShadow( const MRect *myRect, int blob, int state ) { (void)myRect; (void)blob; (void)state; } /* (not yet) */
void SurfaceDrawColor( const MRect *myRect, int blob, int state, int r, int g, int b, int w ) /* (not yet: the hint glow) */
{
	(void)myRect; (void)blob; (void)state; (void)r; (void)g; (void)b; (void)w;
}
void SurfaceBlitAlpha( SDL_Surface* back, SDL_Surface* source, SDL_Surface* alpha, SDL_Surface* dest, const MRect* backRect,
                       const MRect* sourceRect, const MRect* alphaRect, const MRect* destRect ) /* (not yet: the blast) */
{
	(void)back; (void)source; (void)alpha; (void)dest; (void)backRect; (void)sourceRect; (void)alphaRect; (void)destRect;
}
void SurfaceBlitWeightedCharacter( SkittlesFontPtr font, unsigned char text, MPoint *dPoint, int r, int g, int b, int alpha ) /* (not yet) */
{
	(void)font; (void)text; (void)dPoint; (void)r; (void)g; (void)b; (void)alpha;
}
void SetUpdateRect( int player, MRect *where ) { (void)player; (void)where; }
void UpdatePlayerWindow( int player ) { (void)player; }

/* ---- the falling pair, the next windows ---- */

typedef struct { int16_t x, y; uint8_t pattern, pal, shown; } Own;
static Own s_pair[2][2], s_next[2][4];

/* A blob of the pair or the next window, as a sprite's pattern and palette: a colour, or a bomb's
 * top or bottom */
static uint8_t s_own( Own *o, int blob, int state )
{
	if( blob >= kFirstBlob && blob <= kLastBlob )
	{
		o->pattern = (uint8_t)( SPR_BLOB + state );
		o->pal = (uint8_t)( blob - kFirstBlob );
	}
	else if( blob == kBombTop || blob == kBombBottom )
	{
		o->pattern = (uint8_t)( ( blob == kBombTop ? SPR_BOMB_TOP : SPR_BOMB_BOTTOM ) + ( state < 6 ? state : 0 ) );
		o->pal = PAL_GRAYS;
	}
	else
		return o->shown = 0;
	return o->shown = 1;
}

void DrawPairSprite( int player, int which, const MRect *myRect, int blob, int state )
{
	Own *o = &s_pair[player][which];
	if( s_own( o, blob, state ) )
	{
		o->x = s_x( (uint8_t)player, myRect->left );
		o->y = s_y( myRect->top );
	}
}

void HidePairSprites( int player )
{
	s_pair[player][0].shown = s_pair[player][1].shown = 0;
}

void DrawNext( int player, int which, int offset, int blobB, int frameB, int blobA, int frameA )
{
	static const int16_t next_x[2] = { NEXT0_X, NEXT1_X }, next_y[2] = { NEXT0_Y, NEXT1_Y };
	Own *b = &s_next[player][which * 2], *a = b + 1;
	if( offset == kNextHidden )
	{
		a->shown = b->shown = 0;
		return;
	}
	if( s_own( b, blobB, frameB ) )
	{
		b->x = next_x[player] + 4;
		b->y = next_y[player] + offset * 2 / 3;
	}
	if( s_own( a, blobA, frameA ) )
	{
		a->x = next_x[player] + 4;
		a->y = next_y[player] + ( offset + kBlobVertSize ) * 2 / 3;
	}
}

/* The frame's sprites: the pairs, the next windows, the boards' lists */
void DrawSprites( void )
{
	uint8_t n = 0, p, i;
	video_sprites_begin( );
	for( p=0; p<2; p++ )
	{
		for( i=0; i<2; i++ )
			if( s_pair[p][i].shown && n < SPRITES_MAX )
				video_sprite( n++, s_pair[p][i].x, s_pair[p][i].y, s_pair[p][i].pattern, s_pair[p][i].pal );
		for( i=0; i<4; i++ )
			if( s_next[p][i].shown && n < SPRITES_MAX )
				video_sprite( n++, s_next[p][i].x, s_next[p][i].y, s_next[p][i].pattern, s_next[p][i].pal );
		n = draw_text_sprites( p, n ); /* (above the blobs, below the chunks: draw_column.c) */
		for( i=0; i<s_sprite_count[p] && n<SPRITES_MAX; i++ )
		{
			const Sprite *s = &s_sprites[p][i];
			video_sprite( n++, s_x( p, s->r.left ), s_y( s->r.top ), s->pattern, s->pal );
		}
	}
	video_sprites_end( n );
	s_redrawing[0] = s_redrawing[1] = 0; /* (for the frame: SurfaceDrawBoard) */
}

/* ---- the digits: the score, the stage ---- */

/* Character c of the original's digits (score.c characterList) at tile column col, row row
 * (and the row below) */
static void s_char( uint8_t col, uint8_t row, char c )
{
	uint8_t i;
	for( i=0; characterList[i] && characterList[i] != c; i++ )
		;
	if( characterList[i] != c )
	{
		video_tile( col, row, TILE_BLANK, 0 );
		video_tile( col, row + 1, TILE_BLANK, 0 );
		return;
	}
	video_tile( col, row, TILE_DIGIT + i * 2, PAL_DIGITS );
	video_tile( col, row + 1, TILE_DIGIT + i * 2 + 1, PAL_DIGITS );
}

/* n (0 to 4294967295) as ten BCD digits, two a byte, the lowest first: g_bcd (on the Next in
 * asm, src/game/bcd_asm.asm: a shift and a DAA a bit, not ten divisions by 10 of a 32-bit
 * number) */
#ifdef __SDCC
extern uint8_t g_bcd[5]; /* (src/game/bcd_asm.asm) */
void bcd_u32( uint32_t n ) __z88dk_fastcall;
#else
uint8_t g_bcd[5];
static void bcd_u32( uint32_t n )
{
	uint8_t i;
	for( i=0; i<10; i++, n /= 10 )
		g_bcd[i >> 1] = (uint8_t)( ( i & 1 ) ? g_bcd[i >> 1] | ( n % 10 ) << 4 : n % 10 );
}
#endif

/* What each panel's 12 columns show (the score's two, the stage's; 0 not known): only the
 * characters that change are drawn again */
static char s_shown[3][12];
#define DIGIT_0 27 /* ('0' in score.c's characterList, the digits in order after it) */

static void s_put( uint8_t panel, uint8_t col, uint8_t row, uint8_t c, char ch )
{
	if( s_shown[panel][c] == ch )
		return;
	s_shown[panel][c] = ch;
	col += c;
	if( ch >= '0' && ch <= '9' )
	{
		uint16_t t = TILE_DIGIT + ( DIGIT_0 + ch - '0' ) * 2;
		video_tile( col, row, t, PAL_DIGITS );
		video_tile( col, row + 1, t + 1, PAL_DIGITS );
	}
	else if( ch == ' ' )
	{
		video_tile( col, row, TILE_BLANK, 0 );
		video_tile( col, row + 1, TILE_BLANK, 0 );
	}
	else
		s_char( col, row, ch );
}

/* A label (two characters) at the left of a 12-tile panel, and n right aligned */
static void s_panel( uint8_t panel, int16_t x, int16_t y, char label, long n )
{
	uint8_t col = (uint8_t)( x >> 3 ), row = (uint8_t)( ( y - TILE_Y0 ) >> 3 ), c, k, d, on = 0;
	s_put( panel, col, row, 0, label );
	s_put( panel, col, row, 1, label + 1 );
	bcd_u32( n < 0 ? 0 : (uint32_t)n ); /* (a score is never below 0) */
	for( c=2; c<12; c++ )
	{
		k = 11 - c; /* (the digit: 0 the units) */
		d = ( k & 1 ) ? g_bcd[k >> 1] >> 4 : g_bcd[k >> 1] & 15;
		on |= d || !k;
		s_put( panel, col, row, c, on ? (char)( '0' + d ) : ' ' );
	}
}

void DrawScore( int player, long value )
{
	static const int16_t score_x[2] = { SCORE0_X, SCORE1_X }, score_y[2] = { SCORE0_Y, SCORE1_Y };
	s_panel( (uint8_t)player, score_x[player], score_y[player], kCharacterScore, value );
}

void DrawStageNumber( int level )
{
	s_panel( 2, STAGE_X - 24, STAGE_Y, kCharacterStage, level );
}

/* ---- the gray monitor ---- */

void DrawGrayMonitor( int player, int unallocated )
{
	static const int16_t gray_x[2] = { GRAY0_X, GRAY1_X }, gray_y[2] = { GRAY0_Y, GRAY1_Y };
	static const uint8_t small[] = { 0, kSmallGray1, kSmallGray2, kSmallGray3, kSmallGray4, kSmallGray5 };
	uint8_t col = (uint8_t)( gray_x[player] / 8 ), row = (uint8_t)( ( gray_y[player] - TILE_Y0 ) / 8 ), c, i;
	uint16_t first;
	uint8_t pal;
	for( c=0; c<12; c++ )
	{
		video_tile( col + c, row, TILE_BLANK, 0 );
		video_tile( col + c, row + 1, TILE_BLANK, 0 );
	}
	/* (as the original: a crying blob for each 24, a gray for each 6, then a small gray, which
	 * is two frames wide) */
	for( c=0; c<12 && unallocated > 0; c+=2 )
	{
		if( unallocated >= 24 )
		{
			first = TILE_BLOB + kSobBlob * 4;
			pal = kBlob4 - kFirstBlob;
			unallocated -= 24;
		}
		else if( unallocated >= 6 )
		{
			first = TILE_GRAY + kGrayNoBlink * 4;
			pal = PAL_GRAYS;
			unallocated -= 6;
		}
		else
		{
			for( i=0; i<2 && c+i*2<12; i++ )
			{
				first = TILE_GRAY + ( small[unallocated] + i ) * 4;
				video_tile( col + c + i*2, row, first, PAL_GRAYS );
				video_tile( col + c + i*2 + 1, row, first + 1, PAL_GRAYS );
				video_tile( col + c + i*2, row + 1, first + 2, PAL_GRAYS );
				video_tile( col + c + i*2 + 1, row + 1, first + 3, PAL_GRAYS );
			}
			break;
		}
		video_tile( col + c, row, first, pal );
		video_tile( col + c + 1, row, first + 1, pal );
		video_tile( col + c, row + 1, first + 2, pal );
		video_tile( col + c + 1, row + 1, first + 3, pal );
	}
}

/* ---- the level's screen, the rest ---- */

void SetLayout( int onePlayer ) { (void)onePlayer; } /* (the two boards' layout only, for now) */

/* The opponent's face shown (its pictures come with the level's screen: LoadStageScreen) */
static uint8_t s_opp_frame;

void LoadOpponent( int which ) { (void)which; }

void DrawOpponent( int frame, int glows )
{
	(void)glows; /* (the glows: later) */
	if( (unsigned)frame < OPP_FRAMES && frame != s_opp_frame )
	{
		s_opp_frame = (uint8_t)frame;
		video_opponent( s_opp_frame );
	}
}

void LoadStageScreen( int type )
{
	/* (the screens, build_assets.py LEVEL_IDS: backgroundID 1000-2100 by 100, then 2300) */
	static const uint32_t screens[] = {
		ASSET_SCREEN_0, ASSET_SCREEN_1, ASSET_SCREEN_2, ASSET_SCREEN_3, ASSET_SCREEN_4,
		ASSET_SCREEN_5, ASSET_SCREEN_6, ASSET_SCREEN_7, ASSET_SCREEN_8, ASSET_SCREEN_9,
		ASSET_SCREEN_10, ASSET_SCREEN_11, ASSET_SCREEN_12 };
	video_load_screen( screens[type < 12 ? type : 12] );
	s_opp_frame = 0; /* (the screen shows the opponent's first face) */
	memset( s_shown, 0, sizeof( s_shown ) ); /* (the panels drawn afresh) */
	draw_text_init( ); /* (the texts over the boards: none) */
}

void DrawBoardPicture( int player, int pictID ) { (void)player; (void)pictID; } /* (not yet: two players' difficulty) */
void DrawBoardDigit( int player, const MRect *myRect, int digit ) { (void)player; (void)myRect; (void)digit; }
