/* The video (video.h) for the host build: a software model of the Next's layers as
 * video_next.c sets them up, drawn into an SDL3 window three times the size.
 *
 * $CC_SCREENSHOT=file.bmp (with $CC_SCREENSHOT_FRAME=n, default 1): the picture at frame n
 * written to the file, then the program ends; the window is hidden meanwhile, and the frames
 * not held to 60 a second.  $CC_FRAME_HASHES=file: each frame's picture's hash, to compare two
 * builds (to $CC_SCREENSHOT_FRAME).  $CC_CHECK_TILES: every blob's top half on the boards checked for
 * its bottom half beneath it (s_check_tiles).  $CC_CHECK_BOARD: each board at rest against its
 * grid (s_check_board); $CC_WATCH=player,column,row logs one cell's tile changes. */
#include "video.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "layout.h"
#include "lzsa2.h"
#include "pack.h"
#include "main.h"    /* ($CC_CHECK_BOARD: the game's boards) */
#include "players.h"
#include "grays.h"

#define W 320
#define H 256
#define SCALE 3

static uint8_t s_l2[W * H];          /* by columns, as the Next's: x * 256 + y */
static uint8_t s_opp[OPP_FRAMES][OPPONENT_W * OPPONENT_H]; /* the opponent's faces, by columns */
static uint32_t s_l2_pal[256];       /* as 0xRRGGBB */
static uint8_t s_l2_pal8[256];       /* (the top 8 bits, for the transparent colour) */
static uint32_t s_tile_pal[256];   /* (the sprites' palette starts the same: video_load_tiles) */
static uint32_t s_spr_pal[256];
static uint8_t s_sprite_pat[SPRITES_MAX * 2][128]; /* 4-bit patterns */
static struct { int16_t x, y; uint8_t pattern, pal; } s_spr[SPRITES_MAX], s_spr_next[SPRITES_MAX];
static uint8_t s_spr_n, s_spr_next_n;
static uint16_t s_map[TILEMAP_ROWS][TILEMAP_COLS]; /* tile | palette offset << 12 */
static uint8_t s_patterns[512][32];
static uint32_t s_pixels[W * H];

static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;
static const char *s_shot;
static long s_shot_frame = 1, s_frame;

static uint32_t s_rgb(uint8_t hi, uint8_t lo)
{
    unsigned r = hi >> 5, g = (hi >> 2) & 7, b = (hi & 3) << 1 | (lo & 1);
#define X3(v) (((v) << 5) | ((v) << 2) | ((v) >> 1)) /* (3 bits to 8, as the Next's video) */
    return (uint32_t)X3(r) << 16 | X3(g) << 8 | X3(b);
}

static void s_palette(uint32_t *pal, uint8_t *pal8, uint8_t first, const uint8_t *src, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        pal[(first + i) & 255] = s_rgb(src[i * 2], src[i * 2 + 1]);
        if (pal8)
            pal8[(first + i) & 255] = src[i * 2];
    }
}

void video_init(void)
{
    s_shot = getenv("CC_SCREENSHOT");
    if (getenv("CC_SCREENSHOT_FRAME"))
        s_shot_frame = atol(getenv("CC_SCREENSHOT_FRAME"));
    SDL_Init(SDL_INIT_VIDEO);
    s_win = SDL_CreateWindow("Candy Crisis", W * SCALE, H * SCALE, s_shot || getenv("CC_FRAME_HASHES") ? SDL_WINDOW_HIDDEN : 0);
    s_ren = SDL_CreateRenderer(s_win, NULL);
    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(s_tex, SDL_SCALEMODE_NEAREST);
}

void video_show_screen(void)
{
}

uint8_t *video_l2_pixels(void)
{
    return s_l2;
}

static uint8_t s_l2_scroll, s_mix;

void video_l2_scroll(uint8_t y)
{
    s_l2_scroll = y;
}

void video_mix(uint8_t on)
{
    s_mix = on;
}

void video_tile_patterns(uint16_t first, const uint8_t *src, uint16_t n)
{
    memcpy(s_patterns[first], src, (size_t)n * 32);
}

void video_l2_palette_next(uint8_t first, const uint8_t *src, uint16_t n)
{
    video_l2_palette(first, src, n);
}

/* A part of a screen (video_load_next.c s_part: w columns of h bytes, in compressed pieces of k
 * columns, from the pack's position) into Layer 2, its top left at x, y */
static void s_part(int x, int y, int w, int h, int k)
{
    static uint8_t piece[0x2000], cols[0x2000];
    for (int c = 0; c < w; c += k) {
        uint8_t len[2];
        pack_read(len, 2);
        pack_read(piece, (uint16_t)(len[0] | len[1] << 8));
        lzsa2_unpack(piece, cols);
        for (int i = 0; i < k; i++)
            memcpy(s_l2 + (x + c + i) * 256 + y, cols + i * h, h);
    }
}

void video_load_screen(uint32_t asset, uint8_t how)
{
    static uint8_t pal[512], piece[0x4000];
    uint8_t hdr[SCREEN_PARTS * 4];
    uint32_t parts[SCREEN_PARTS];
    pack_seek(asset);
    pack_read(pal, 512);
    if (how & (VIDEO_FACES | VIDEO_DIM)) {
        pack_read(hdr, sizeof(hdr));
        for (int i = 0; i < SCREEN_PARTS; i++)
            parts[i] = hdr[i * 4] | hdr[i * 4 + 1] << 8 | hdr[i * 4 + 2] << 16 | (uint32_t)hdr[i * 4 + 3] << 24;
    }
    if (how & VIDEO_DIM)
        for (int i = 0; i < 512; i += 2) {
            uint8_t hi = pal[i];
            pal[i] = (hi >> 1) & 0x6d;
            pal[i + 1] = hi & 1;
        }
    for (int i = 0; i < 10; i++) {
        uint8_t len[2];
        pack_read(len, 2);
        pack_read(piece, (uint16_t)(len[0] | len[1] << 8));
        lzsa2_unpack(piece, s_l2 + i * 8192);
    }
    if (how & VIDEO_FACES) {
        for (int p = 0; p < 2 - g_lay.one; p++) {
            pack_seek(asset + parts[p]);
            s_part(g_lay.board_x[p], BOARD0_Y, BOARD_W, BOARD_H, BOARD_PIECE);
            pack_seek(asset + parts[2 + p]);
            s_part(g_lay.gray_x[p], GRAY0_Y, 96, 16, STRIP_PIECE);
            pack_seek(asset + parts[2 + p]);
            s_part(g_lay.score_x[p], g_lay.score_y[p], 96, 16, STRIP_PIECE);
            pack_seek(asset + parts[4]);
            s_part(g_lay.next_x[p], NEXT0_Y, 24, 48, NEXT_PIECE);
        }
        pack_seek(asset + parts[5 + g_lay.one]);
        for (int i = 0; i < OPP_FRAMES; i += OPP_PIECE) {
            uint8_t len[2];
            pack_read(len, 2);
            pack_read(piece, (uint16_t)(len[0] | len[1] << 8));
            lzsa2_unpack(piece, s_opp[i]);
        }
        video_opponent(0);
    }
    s_palette(s_l2_pal, s_l2_pal8, 0, pal, 256);
}

void video_tile_palette(uint8_t pal, const uint8_t *src)
{
    s_palette(s_tile_pal, NULL, (uint8_t)(pal << 4), src, 16);
}

void video_l2_palette(uint8_t first, const uint8_t *src, uint16_t n)
{
    s_palette(s_l2_pal, s_l2_pal8, first, src, n);
}

static int s_clip0 = BOARD0_Y, s_clip1 = BOARD0_Y + 191;

void video_sprite_clip(uint8_t y0, uint8_t y1)
{
    s_clip0 = y0;
    s_clip1 = y1;
}

void video_opponent(uint8_t frame)
{
    for (int x = 0; x < OPPONENT_W; x++)
        memcpy(s_l2 + (g_lay.opp_x + x) * 256 + OPPONENT_Y, s_opp[frame] + x * OPPONENT_H, OPPONENT_H);
}

void video_board(uint8_t p, uint32_t asset)
{
    static uint8_t own[2][BOARD_W * BOARD_H];
    int x0 = g_lay.board_x[p];
    if (!asset) {
        for (int x = 0; x < BOARD_W; x++)
            memcpy(s_l2 + (x0 + x) * 256 + BOARD0_Y, own[p] + x * BOARD_H, BOARD_H);
        return;
    }
    for (int x = 0; x < BOARD_W; x++)
        memcpy(own[p] + x * BOARD_H, s_l2 + (x0 + x) * 256 + BOARD0_Y, BOARD_H);
    pack_seek(asset);
    s_part(x0, BOARD0_Y, BOARD_W, BOARD_H, SELECT_PIECE);
}

void video_load_tiles(void)
{
    static uint8_t pal[512];
    pack_seek(ASSET_TILES);
    pack_read(s_patterns[TILE_BLOB], TILES_SIZE);
    pack_read(pal, sizeof(pal));
    s_palette(s_tile_pal, NULL, 0, pal, 256);
    s_palette(s_spr_pal, NULL, 0, pal, 256);
    pack_read(s_sprite_pat, SPRITES_SIZE);
}

void video_sprite_palette(uint8_t first, const uint8_t *src, uint16_t n)
{
    s_palette(s_spr_pal, NULL, first, src, n);
}

void video_sprite_colour(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    /* (as the Next's: its 9 bits, as NR 0x44 takes them) */
    s_spr_pal[index] = s_rgb((uint8_t)((r & 0xe0) | ((g >> 3) & 0x1c) | (b >> 6)), (uint8_t)((b >> 5) & 1));
}

void video_sprite(uint8_t n, int16_t x, int16_t y, uint8_t pattern, uint8_t pal)
{
    s_spr_next[n].x = x;
    s_spr_next[n].y = y;
    s_spr_next[n].pattern = pattern;
    s_spr_next[n].pal = pal;
}

void video_sprite_patterns(uint8_t first, const uint8_t *src, uint8_t n)
{
    memcpy(s_sprite_pat[first], src, (size_t)n * 128);
}

void video_sprites_begin(void)
{
}

void video_sprites_end(uint8_t n)
{
    s_spr_next_n = n;
}

void video_tile(uint8_t col, uint8_t row, uint16_t tile, uint8_t pal)
{
    s_map[row][col] = (uint16_t)((tile & 511) | pal << 12);
}

void video_tile4(uint8_t col, uint8_t row, uint16_t first, uint8_t pal)
{
    for (uint8_t i = 0; i < 4; i++)
        video_tile(col + (i & 1), row + (i >> 1), first == TILE_BLANK ? TILE_BLANK : first + i,
                   first == TILE_BLANK ? 0 : pal);
}

void video_clear(uint8_t col, uint8_t row, uint8_t cols, uint8_t rows)
{
    for (uint8_t r = 0; r < rows; r++)
        for (uint8_t c = 0; c < cols; c++)
            video_tile(col + c, row + r, TILE_BLANK, 0);
}

/* The layers, as the Next combines them: the tilemap in front of Layer 2 (S-U-L), each
 * showing what is behind it where it is transparent (the tilemap's pen 0; Layer 2's colour
 * 0xE3), black behind both */
static void s_render(void)
{
    for (int y = 0; y < H; y++) {
        int ty = (y - TILE_Y0) & 255; /* (NR 0x31: scrolled so that tile row r is at 8r + TILE_Y0) */
        for (int x = 0; x < W; x++) {
            uint16_t e = s_map[ty >> 3][x >> 3];
            const uint8_t *t = s_patterns[e & 511];
            uint8_t b = t[(ty & 7) * 4 + ((x & 7) >> 1)];
            uint8_t pen = (x & 1) ? (b & 15) : (b >> 4);
            uint32_t c;
            uint8_t i = s_l2[x * 256 + (uint8_t)(y + s_l2_scroll)];
            uint32_t l = s_l2_pal8[i] == 0xe3 ? 0 : s_l2_pal[i];
            if (pen && s_mix) { /* (each 3-bit component, its top bits: Layer 2's + the tile's - 5) */
                uint32_t t = s_tile_pal[(e >> 12) << 4 | pen];
                c = 0;
                for (int k = 0; k < 24; k += 8) {
                    int v = (int)((l >> (k + 5)) & 7) + (int)((t >> (k + 5)) & 7) - 5;
                    v = v < 0 ? 0 : v > 7 ? 7 : v;
                    c |= (uint32_t)((v << 5) | (v << 2) | (v >> 1)) << k;
                }
            } else if (pen)
                c = s_tile_pal[(e >> 12) << 4 | pen];
            else
                c = l;
            s_pixels[y * W + x] = c;
        }
    }
    /* the sprites, in front, a later one in front of an earlier (as the Next's), clipped to the
     * boards' rows (video_next.c), or as video_sprite_clip sets */
    for (int i = 0; i < s_spr_n; i++) {
        const uint8_t *p = s_sprite_pat[s_spr[i].pattern];
        int k = s_spr[i].pal & VIDEO_X2 ? 2 : 1; /* (each pixel k x k) */
        for (int sy = 0; sy < 16 * k; sy++) {
            int y = (s_spr[i].y + sy) & 511; /* (9-bit coordinates, as the hardware's) */
            if (y < s_clip0 || y > s_clip1)
                continue;
            for (int sx = 0; sx < 16 * k; sx++) {
                int x = (s_spr[i].x + sx) & 511;
                if (x >= W)
                    continue;
                uint8_t b = p[sy / k * 8 + sx / k / 2];
                uint8_t pen = (sx / k & 1) ? (b & 15) : (b >> 4);
                if (pen)
                    s_pixels[y * W + x] = s_spr_pal[(s_spr[i].pal & 15) << 4 | pen];
            }
        }
    }
}

/* $CC_CHECK_TILES (with $CC_SCREENSHOT for the frame to stop at): each frame, every blob's or
 * gray's top half on the boards with its bottom half beneath; one left without for 60 frames
 * (longer than any animation) is reported, and the program ends */
static void s_check_tiles(void)
{
    static uint8_t bad[TILEMAP_ROWS][TILEMAP_COLS];
    for (int r = 5; r < 28; r++)
        for (int c = 1; c < 39; c++) {
            int t = s_map[r][c] & 511, b = s_map[r + 1][c] & 511;
            int top = t >= TILE_BLOB && t < TILE_DIGIT && (t - TILE_BLOB) % 4 < 2;
            if (!top || b == t + 2) {
                bad[r][c] = 0;
            } else if (++bad[r][c] == 60) {
                printf("frame %ld: tile %d at column %d row %d, %d below it\n", s_frame, t, c, r, b);
                exit(2);
            }
        }
}

/* $CC_CHECK_BOARD: each frame, each player's board that is at rest (a piece falling, no column
 * bouncing, no grays falling) has its cells' tiles against its grid: a blob or gray (not dying)
 * is four tiles of one picture, in order, in a blob's or a gray's family; an empty cell has
 * four blank ones.  A cell wrong for 30 frames (longer than any animation) is reported (the
 * dump: grid, and the tiles' numbers), and the program ends */
static void s_watch(void)
{
    static int w[3] = { -2, 0, 0 };
    static uint16_t last[4];
    if (w[0] == -2) {
        const char *e = getenv("CC_WATCH");
        if (e)
            sscanf(e, "%d,%d,%d", &w[0], &w[1], &w[2]);
        else
            w[0] = -1;
    }
    if (w[0] < 0)
        return;
    int p = w[0], x = w[1], y = w[2], c = g_lay.board_x[p] / 8 + x * 2, r = 5 + (y - 1) * 2;
    uint16_t t[4] = { s_map[r][c], s_map[r][c + 1], s_map[r + 1][c], s_map[r + 1][c + 1] };
    if (memcmp(t, last, sizeof t)) {
        memcpy(last, t, sizeof t);
        printf("frame %ld: tiles %d %d / %d %d  (row above's bottom %d %d)  grid %d suction %d role %d bounce %d grays %d blink %d\n",
               s_frame, t[0] & 511, t[1] & 511, t[2] & 511, t[3] & 511, s_map[r - 1][c] & 511, s_map[r - 1][c + 1] & 511,
               grid[p][x][y], suction[p][x][y], role[p], rowBounce[p][x], grays[p][x], blinkStage[p]);
    }
}

static void s_check_board(void)
{
    static uint8_t bad[2][kGridAcross][kGridDown];
    for (int p = 0; p < 2; p++) {
        int rest = role[p] == kFalling;
        for (int x = 0; rest && x < kGridAcross; x++)
            if (rowBounce[p][x] >= 0 || grays[p][x] > 0)
                rest = 0;
        if (g_lay.one && p == 1)
            rest = 0;
        for (int x = 0; x < kGridAcross; x++)
            for (int y = 1; y < kGridDown; y++) {
                int c = g_lay.board_x[p] / 8 + x * 2, r = 5 + (y - 1) * 2, ok = 1, g = grid[p][x][y];
                int t0 = s_map[r][c] & 511, t1 = s_map[r][c + 1] & 511, t2 = s_map[r + 1][c] & 511,
                    t3 = s_map[r + 1][c + 1] & 511;
                if (!rest || suction[p][x][y] == kInDeath || suction[p][x][y] == kInDeath + 1) {
                    bad[p][x][y] = 0;
                    continue;
                }
                if (g == kEmpty)
                    ok = !t0 && !t1 && !t2 && !t3;
                else
                    ok = t0 >= TILE_BLOB && t1 == t0 + 1 && t2 == t0 + 2 && t3 == t0 + 3 && (t0 - TILE_BLOB) % 4 == 0;
                if (ok)
                    bad[p][x][y] = 0;
                else if (++bad[p][x][y] == 30) {
                    printf("frame %ld: player %d column %d row %d: grid %d suction %d, tiles %d %d / %d %d\n", s_frame,
                           p, x, y, g, suction[p][x][y], t0, t1, t2, t3);
                    for (int yy = 0; yy < kGridDown; yy++)
                        printf("  row %2d: grid %2d suction %2d charred %3d  tiles %3d %3d / %3d %3d\n", yy,
                               grid[p][x][yy], suction[p][x][yy], charred[p][x][yy] & 255,
                               yy ? s_map[5 + (yy - 1) * 2][c] & 511 : -1, yy ? s_map[5 + (yy - 1) * 2][c + 1] & 511 : -1,
                               yy ? s_map[6 + (yy - 1) * 2][c] & 511 : -1, yy ? s_map[6 + (yy - 1) * 2][c + 1] & 511 : -1);
                    exit(2);
                }
            }
    }
}

int video_frame(void)
{
    SDL_Event ev;
    static int check = -1;
    if (check < 0)
        check = getenv("CC_CHECK_TILES") != NULL;
    static int board = -1;
    if (board < 0)
        board = getenv("CC_CHECK_BOARD") != NULL;
    s_watch();
    if (board)
        s_check_board();
    if (check)
        s_check_tiles();
    while (SDL_PollEvent(&ev))
        if (ev.type == SDL_EVENT_QUIT)
            return 1;
    memcpy(s_spr, s_spr_next, sizeof(s_spr)); /* (the sprites given appear now, as the Next's) */
    s_spr_n = s_spr_next_n;
    s_render();
    s_frame++;
    /* ($CC_FRAME_HASHES=file: each frame's picture hashed (FNV-1a, 64 bits), a line each, to
     * compare two builds' runs frame by frame; with $CC_SCREENSHOT_FRAME the last) */
    static FILE *hashes;
    if (!hashes && getenv("CC_FRAME_HASHES"))
        hashes = fopen(getenv("CC_FRAME_HASHES"), "w");
    if (hashes) {
        uint64_t h = 0xcbf29ce484222325ULL;
        const uint8_t *b = (const uint8_t *)s_pixels;
        for (size_t i = 0; i < sizeof(s_pixels); i++)
            h = (h ^ b[i]) * 0x100000001b3ULL;
        fprintf(hashes, "%ld %016llx\n", s_frame, (unsigned long long)h);
        if (s_frame >= s_shot_frame) {
            fclose(hashes);
            return 1;
        }
    }
    if (s_shot && s_frame >= s_shot_frame) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(W, H, SDL_PIXELFORMAT_XRGB8888, s_pixels, W * 4);
        int ok = SDL_SaveBMP(s, s_shot);
        SDL_DestroySurface(s);
        if (!ok)
            fprintf(stderr, "%s: %s\n", s_shot, SDL_GetError());
        exit(ok ? 0 : 1); /* (not "closed": a loop that took it so, the continue dialog's, would go
                             on to another frame, and another picture over this one) */
    }
    SDL_UpdateTexture(s_tex, NULL, s_pixels, W * 4);
    SDL_RenderTexture(s_ren, s_tex, NULL, NULL);
    SDL_RenderPresent(s_ren);
    if (!s_shot && !getenv("CC_FRAME_HASHES"))
        SDL_Delay(16);
    return 0;
}

