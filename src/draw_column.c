/* The port's display (draw.c): Bounce's drawing functions (src/game/grays.c), in a switchable
 * bank on the Next (main memory and banks 20, 21 are full), reached through the far calls'
 * stubs (far.h); the Z80 code they call, draw_column_asm.asm, is in bank 21 */
#include "far.h" /* (first: the switchable banks) */
#include "main.h"
#include "gworld.h"
#include "graphics.h"
#include "blitter.h"

#include "players.h"
#include "grays.h"
#include "zap.h"

#include "assets.h"
#include "video.h"
#include "draw_local.h"
#include "layout.h"

#define s_board_x g_lay.board_x
#define BOARD_ROW0 ( ( BOARD0_Y - TILE_Y0 ) / 8 ) /* (draw.c's) */

/* (draw.h) the screen laid out for one board or two (layout.h); from one to the other, the
 * tilemap cleared (what is on it is the other's) */
void SetLayout( int onePlayer )
{
	static const Layout lays[2] = { LAYOUT_2P, LAYOUT_1P };
	if( g_lay.one != ( onePlayer != 0 ) )
		video_clear( 0, 0, TILEMAP_COLS, TILEMAP_ROWS );
	g_lay = lays[onePlayer != 0];
}

/* (draw.h) the gray monitor: here, in a bank, for main memory's room */
void DrawGrayMonitor( int player, int unallocated )
{
	static const uint8_t small[] = { 0, kSmallGray1, kSmallGray2, kSmallGray3, kSmallGray4, kSmallGray5 };
	uint8_t col = (uint8_t)( g_lay.gray_x[player] / 8 ), row = (uint8_t)( ( GRAY0_Y - TILE_Y0 ) / 8 ), c, i;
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

/* ---- the boards' pictures (draw.h): the original's are the boards' backgrounds; here Layer 2's
 * screen has the level's own boards, and the only other picture is the one shown while the
 * players choose their difficulty (level.c InitDifficulty: picSelectDifficulty + backgroundID),
 * with the digits drawn on it (DrawBoardDigit) - made with them, a picture for each level
 * (build_assets.py select_board), and shown by video_board, which keeps the board's own to put
 * back (ChooseDifficulty: picBoard or picBoardRight + backgroundID) ---- */

static uint8_t s_selecting[2]; /* (a select board shown on board p) */

void DrawBoardPicture( int player, int pictID )
{
	static const uint32_t selects[] = {
		ASSET_SELECT_0, ASSET_SELECT_1, ASSET_SELECT_2, ASSET_SELECT_3, ASSET_SELECT_4,
		ASSET_SELECT_5, ASSET_SELECT_6, ASSET_SELECT_7, ASSET_SELECT_8, ASSET_SELECT_9,
		ASSET_SELECT_10, ASSET_SELECT_11, ASSET_SELECT_12 };
	int type = ( pictID - picSelectDifficulty ) / 100; /* (backgroundID / 100: LoadStageScreen's type) */
	uint32_t asset;
	if( pictID % 100 == picSelectDifficulty % 100 )
	{
		/* (a level without one, 2300, keeps its board, as the original's picture not found) */
		asset = selects[type < 12 ? type : 12];
		if( asset && !s_selecting[player] )
		{
			video_board( (uint8_t)player, asset );
			s_selecting[player] = 1;
		}
	}
	else if( s_selecting[player] )
	{
		video_board( (uint8_t)player, 0 );
		s_selecting[player] = 0;
	}
}

/* (the digits are in the select board's picture.  But before the first, the words at either end
 * of the row, "Easy" and "Hard": InitDifficulty has just drawn them with SurfaceDrawBlob, as kGray
 * blobs, kEasyGray and kHardGray - which here, in main memory, draws only the blobs of a colour,
 * as nothing else reaches it) */
void DrawBoardDigit( int player, const MRect *myRect, int digit )
{
	const uint8_t selectionRow = 5; /* (level.c's) */
	uint8_t x;
	(void)myRect;
	if( digit != 1 )
		return;
	for( x = 0; x < kGridAcross; x += kGridAcross - 1 )
		if( grid[player][x][selectionRow] == kGray )
			video_tile4( (uint8_t)( s_board_x[player] / 8 + x * 2 ), (uint8_t)( BOARD_ROW0 + ( selectionRow - 1 ) * 2 ),
			             TILE_GRAY + suction[player][x][selectionRow] * 4, PAL_WORDS );
}

/* (draw_text_init: a new screen, so no select board shown) */
static void s_boards_init( void )
{
	s_selecting[0] = s_selecting[1] = 0;
}

/* ---- the texts over the boards, as sprites (build_assets.py text_asset: the glyphs at two
 * thirds' size, in the sprites' palette PAL_TEXT; their positions the original's, in its pixels,
 * converted as draw.c's s_x and s_y do) ---- */

static const uint8_t s_zap_width[] = ZAP_WIDTHS; /* (the original's zap font: 0-9, '*') */
static struct { const char *text; int16_t top, left; uint8_t r, g, b, alpha; } s_zap[2];
static long s_win_value[2][2]; /* (DrawWinText: the time, the bonus) */
uint8_t draw_zap_shown[2], draw_win_shown[2];

static int16_t s_text_x( uint8_t p, int16_t h ) { return s_board_x[p] + two_thirds( h ); }
static int16_t s_text_y( int16_t v ) { return BOARD0_Y + two_thirds( v - kBlobVertSize ); }

static uint8_t s_scorch_level; /* (draw_scorch_sprites: the palettes' step written, 0xff: none) */
/* (draw_scorch_sprites, at its last look at the boards: the sprites it wrote (from slot 0: they
 * stay in the list until written over); for each board whether it had any charring that could be
 * shown, whether it stood still (a piece falling, no column bouncing), and fadeCharTime's low byte
 * (it moves on 135 at each fade)) */
static uint8_t s_scorch_n, s_scorch_any[2], s_scorch_still[2], s_scorch_fade[2];

void draw_text_init( void )
{
	s_boards_init( );
	s_scorch_level = 0xff;
	draw_zap_shown[0] = draw_zap_shown[1] = draw_win_shown[0] = draw_win_shown[1] = 0;
	s_zap[0].alpha = s_zap[1].alpha = 0; /* (the colours written again at the next) */
	video_sprite_colour( PAL_TEXT * 16 + PEN_BLACK, 0, 0, 0 );
	video_sprite_colour( PAL_TEXT * 16 + PEN_WHITE, 255, 255, 255 );
	video_sprite_colour( PAL_TEXT * 16 + PEN_YELLOW, 255, 255, 0 );
}

static uint8_t s_zap_index( char c )
{
	return c == '*' ? 10 : (uint8_t)( c - '0' );
}

int DrawZapScoreWidth( const char *text )
{
	int w = 0;
	for( ; *text; text++ )
		w += s_zap_width[s_zap_index( *text )];
	return w;
}

void DrawZapScore( int player, const char *text, int top, int left, int r, int g, int b, int alpha )
{
	/* (the original blends the characters into what is behind them at alpha; sprites cannot:
	 * their colour faded towards black instead, one pen a player) */
	if( s_zap[player].alpha != alpha || s_zap[player].r != r || s_zap[player].g != g || s_zap[player].b != b )
	{
		s_zap[player].r = (uint8_t)r;
		s_zap[player].g = (uint8_t)g;
		s_zap[player].b = (uint8_t)b;
		s_zap[player].alpha = (uint8_t)alpha;
		video_sprite_colour( PAL_TEXT * 16 + PEN_ZAP0 + player, (uint8_t)( r * alpha >> 8 ),
		                     (uint8_t)( g * alpha >> 8 ), (uint8_t)( b * alpha >> 8 ) );
	}
	s_zap[player].text = text;
	s_zap[player].top = (int16_t)top;
	s_zap[player].left = (int16_t)left;
	draw_zap_shown[player] = 1;
}

void DrawWinText( int player, int kind, long value )
{
	/* (the original's victory.c DrawTimerCount, DrawTimerBonus: the victory font's 'A' ("Clear
	 * Time:") or 'B' ("Clear Bonus:"), then the number and the zap font's 'S' ("seconds") or
	 * 'P' ("points") on the board, which they stay on until the next round's) */
	s_win_value[player][kind] = value;
	draw_win_shown[player] |= (uint8_t)( 1 << kind );
}

/* A word of n patterns from pattern, its top left at the original's h, v */
static uint8_t s_word( uint8_t p, uint8_t n, int16_t h, int16_t v, uint8_t pattern, uint8_t count )
{
	int16_t x = s_text_x( p, h ), y = s_text_y( v );
	for( ; count && n < SPRITES_MAX; count--, x += 16 )
		video_sprite( n++, x, y, pattern++, PAL_TEXT );
	return n;
}

uint8_t draw_text_sprites( uint8_t p, uint8_t n )
{
	const char *c;
	int16_t h;
	uint8_t kind;
	char digits[12];
	if( draw_zap_shown[p] )
	{
		/* (each character at the original's place, the outline a pixel round it) */
		int16_t y = s_text_y( s_zap[p].top ) - 1;
		h = s_zap[p].left;
		for( c = s_zap[p].text; *c && n < SPRITES_MAX; c++ )
		{
			uint8_t i = s_zap_index( *c );
			video_sprite( n++, s_text_x( p, h ) - 1, y, (uint8_t)( ( p ? SPR_ZAP1 : SPR_ZAP0 ) + i ), PAL_TEXT );
			h += s_zap_width[i];
		}
	}
	for( kind = 0; kind < 2; kind++ )
	{
		/* ('A' at 15, 72; the time at 24, 96, each digit a pixel less than its width on, then
		 * 6 on 'S'; 'B' at 15, 144, the bonus at 24, 168, 'P') */
		int16_t v = kind ? kBlobVertSize * 6 : kBlobVertSize * 3;
		if( !( draw_win_shown[p] & ( 1 << kind ) ) )
			continue;
		n = s_word( p, n, 15, v, kind ? SPR_WIN_B : SPR_WIN_A, kind ? SPR_WIN_B_N : SPR_WIN_A_N );
		v += kBlobVertSize;
		h = kBlobHorizSize;
		PortFormatInt( digits, s_win_value[p][kind] );
		for( c = digits; *c && n < SPRITES_MAX; c++ )
		{
			uint8_t i = s_zap_index( *c );
			video_sprite( n++, s_text_x( p, h ), s_text_y( v ), (uint8_t)( SPR_WIN_DIGIT + i ), PAL_TEXT );
			h += s_zap_width[i] - 1;
		}
		h += 6;
		n = s_word( p, n, h, v, kind ? SPR_WIN_P : SPR_WIN_S, kind ? SPR_WIN_P_N : SPR_WIN_S_N );
	}
	return n;
}

/* ---- the scorch over the charred blobs (the original's gworld.c SurfaceDrawBlob: a texture
 * put on the blob by a streak of the blast, kChar11..kChar34, at the charring's strength;
 * build_assets.py scorch_asset): a sprite over each charred blob where it lies on its cell (not
 * in a column bouncing, one dropping above a gap, a blob dying, a board losing or winning), in
 * the sprites' palette 7 + its colour, whose shades are taken towards burnt by the strength's
 * step - the strongest shown, as all share the palettes ---- */

static const uint8_t s_scorch_pals[] = SCORCH_PALS; /* (SCORCH_LEVELS x 7 x 16 entries) */

/* Whether board p stands still: a piece falling (the board's blobs do not move, die or appear),
 * no column bouncing */
static uint8_t s_still( uint8_t p )
{
	uint8_t x;
	if( role[p] != kFalling )
		return 0;
	for( x = 0; x < kGridAcross; x++ )
		if( rowBounce[p][x] >= 0 )
			return 0;
	return 1;
}

uint8_t draw_scorch_sprites( uint8_t n )
{
	uint8_t p, x, y, gap, level = 0xff, n0 = n, look = 0, still[2];
	/* (what was drawn is drawn again only if it may have changed: a bomb has gone off (new
	 * charring), or a board with charring has not stood still since the last look, or has faded.
	 * Otherwise the sprites from slot 0 are still last frame's, and the palettes.  Most of a game
	 * no board has any charring, and this is all) */
	for( p = 0; p < 2; p++ )
	{
		still[p] = s_still( p );
		if( grenadeFrame[p] <= kBlastFrames ||
		    ( s_scorch_any[p] && ( !still[p] || !s_scorch_still[p] ||
		                           (uint8_t)fadeCharTime[p] != s_scorch_fade[p] ) ) )
			look = 1;
	}
	if( !look )
		return n + s_scorch_n;
	for( p = 0; p < 2; p++ )
	{
		const signed char *c = &charred[p][0][0];
		uint8_t i;
		s_scorch_still[p] = still[p];
		s_scorch_fade[p] = (uint8_t)fadeCharTime[p];
		s_scorch_any[p] = 0;
		for( i = 0; i < kGridAcross * kGridDown; i++ )
			if( ( c[i] & 0x0F ) && (uint8_t)c[i] >= 0x40 )
			{
				s_scorch_any[p] = 1;
				break;
			}
	}
	for( p = 0; p < 2; p++ )
	{
		const signed char *g = &grid[p][0][0], *s = &suction[p][0][0], *c = &charred[p][0][0];
		uint8_t dropping = role[p] == kDropBlobs;
		if( role[p] == kLosing || role[p] == kWinning )
			continue;
		for( x = 0; x < kGridAcross; x++, g += kGridDown, s += kGridDown, c += kGridDown )
		{
			if( rowBounce[p][x] >= 0 )
				continue;
			gap = 0;
			if( dropping )
				for( y = kGridDown - 1; y > 0; y-- )
					if( g[y] == kEmpty )
					{
						gap = y; /* (the blobs above it falling) */
						break;
					}
			for( y = gap + 1 > 1 ? gap + 1 : 1; y < kGridDown; y++ )
			{
				uint8_t ch = (uint8_t)c[y], k;
				if( !( ch & 0x0F ) || ch < 0x40 || g[y] < kFirstBlob || g[y] > kLastBlob || s[y] == kInDeath )
					continue;
				k = ch >= 0xC0 ? 2 : ch >= 0x80 ? 1 : 0;
				if( level == 0xff || k > level )
					level = k;
				if( n < SPRITES_MAX )
					video_sprite( n++, s_board_x[p] + x * 16, BOARD0_Y + ( y - 1 ) * 16,
					              (uint8_t)( SPR_SCORCH + ( ch & 0x0F ) - kChar11 ), (uint8_t)( 7 + g[y] - kFirstBlob ) );
			}
		}
	}
	if( level != 0xff && level != s_scorch_level )
	{
		s_scorch_level = level;
		video_sprite_palette( 7 * 16, s_scorch_pals + level * 7 * 32, 7 * 16 );
	}
	s_scorch_n = n - n0;
	return n;
}

/* (draw.h) */
int DrawSpritesIn( int player, const MRect *myRect )
{
	const Sprite *s = draw_sprites[player], *end = s + draw_sprite_count[player];
	for( ; s < end; s++ )
		if( s->r.left < myRect->right && s->r.right > myRect->left &&
		    s->r.top < myRect->bottom && s->r.bottom > myRect->top )
			return 1;
	return 0;
}

/* (draw.h) In the column just cleared by SurfaceDrawBoard on the sprite surface, a rect there is
 * within s_redrawn (it reaches from the column's top to the board's bottom, and Bounce's blobs
 * are below their cells' tops): drawn as tiles, at the rect's top snapped to the grid
 * (s_frame_tiles: on a cell the same as s_on_cell's), within the board unless the rect is above
 * its top (row 0) - drawn as they would be then */
void DrawColumnBlob( int player, int x, int top, int blob, int state, int charred )
{
	uint16_t tile;
	uint8_t pal;
	if( blob == kGray )
	{
		tile = TILE_GRAY + state * 4;
		pal = PAL_GRAYS;
	}
	else if( blob >= kFirstBlob && blob <= kLastBlob )
	{
		tile = TILE_BLOB + state * 4;
		pal = draw_blob_pal( blob, charred );
	}
	else
		return;
	if( top < kBlobVertSize )
	{
		MRect r;
		r.top = top;
		r.left = x * kBlobHorizSize;
		r.bottom = top + kBlobVertSize;
		r.right = r.left + kBlobHorizSize;
		if( blob == kGray )
			SurfaceDrawAlpha( &r, kGray, kLight, state );
		else
			SurfaceDrawBlob( player, &r, blob, state, charred );
		return;
	}
	video_tile4( (uint8_t)( s_board_x[player] / 8 + x * 2 ),
	             (uint8_t)( ( BOARD0_Y + two_thirds( top - kBlobVertSize ) - TILE_Y0 + 4 ) >> 3 ), tile, pal );
}

#ifdef __Z88DK_ZXNEXT__
#include "next_mem.h"
/* (draw_column_asm.asm) */
extern const signed char *dc_grid, *dc_suction, *dc_charred;
extern uint16_t dc_gain, dc_entry, dc_tile_blob, dc_tile_gray;
extern int16_t dc_top;
extern uint8_t dc_count, dc_blink, dc_frac, dc_row_add, dc_pal_grays, dc_pal_charred, dc_clear_rows, dc_mode;
extern uint16_t dc_clear;
int16_t draw_column_tiles( void );

extern MRect fg_rect;
extern int fg_player;
extern uint8_t fg_count, fg_pattern, fg_pal, fg_clean;
void draw_falling_grays( void );

/* (draw.h) in Z80 code */
void DrawFallingGrays( int player, MRect *myRect, int n )
{
	MRect span;
	/* (the grays' cleaning only if a sprite meets the rects they go to: they are a column, one
	 * above the other, which the grays drawn meet only edge to edge) */
	span = *myRect;
	span.top -= kBlobVertSize * n;
	span.bottom = myRect->top;
	fg_clean = (uint8_t)DrawSpritesIn( player, &span );
	fg_rect = *myRect;
	fg_player = player;
	fg_count = (uint8_t)n;
	fg_pattern = SPR_GRAY + kGrayNoBlink;
	fg_pal = PAL_GRAYS;
	draw_falling_grays( );
	*myRect = fg_rect;
}

/* (draw.h) the loop and DrawColumnBlob's tiles, in Z80 code */
int DrawColumnBlobs( int player, int x, const MRect *board, int n, const signed char *grid,
                     const signed char *suction, const signed char *charred, int top, int gain,
                     int blink, int losing )
{
	/* (SurfaceDrawBoard's: the tiles under board cleared - s_clear_tiles' rows, its two columns -
	 * by the Z80 code, first; and the rect noted) */
	int16_t r0 = ( BOARD0_Y + two_thirds( board->top - kBlobVertSize ) - TILE_Y0 ) >> 3;
	int16_t r1 = ( BOARD0_Y + two_thirds( board->bottom - kBlobVertSize ) - TILE_Y0 + 7 ) >> 3;
	if( r0 < BOARD_ROW0 ) r0 = BOARD_ROW0;
	if( r1 > BOARD_ROW0 + 24 ) r1 = BOARD_ROW0 + 24;
	dc_clear_rows = r1 > r0 ? (uint8_t)( r1 - r0 ) : 0;
	dc_clear = TILEMAP_ADDR + ( r0 * TILEMAP_COLS + s_board_x[player] / 8 + x * 2 ) * 2;
	draw_redrawn[player] = *board;
	draw_redrawing[player] = 1;
	dc_grid = grid;
	dc_suction = suction;
	dc_charred = charred;
	dc_count = (uint8_t)n;
	dc_blink = (uint8_t)blink;
	dc_gain = (uint16_t)gain;
	dc_top = (int16_t)top;
	dc_frac = 0;
	dc_entry = TILEMAP_ADDR + ( s_board_x[player] / 8 + x * 2 ) * 2;
	dc_tile_blob = TILE_BLOB;
	dc_tile_gray = TILE_GRAY;
	dc_row_add = BOARD0_Y - TILE_Y0 + 4;
	dc_pal_grays = PAL_GRAYS;
	dc_pal_charred = 0; /* (the charring is drawn over the tiles: draw_scorch_sprites) */
	dc_mode = (uint8_t)losing;
	return draw_column_tiles( );
}
#endif
