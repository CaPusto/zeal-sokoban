#include <stdint.h>
#include <string.h>

#include <zos_vfs.h>
#include <zos_video.h>
#include <zvb_gfx.h>
#include <zvb_hardware.h>
#include <zvb_sprite.h>

#include "render.h"
#include "game.h"
#include "assets_generated.h"

/* 640x480, 8bpp, two layers.  Every board cell is a 32x32 R'n'D
 * graphic split into four 16x16 hardware tiles.
 *
 *   rows 0..1   status panel (2 * 16 px)
 *   rows 2..29  playfield (20 x 14 cells)
 */
#define SCREEN_TILES_X 40
#define SCREEN_TILES_Y 30

#define TILE_TRANSPARENT 0
#define TILE_BLACK       1
#define TILE_FLOOR       2
#define TILE_PANEL       3
#define TILE_BORDER      4
#define TILE_HIGHLIGHT   5
#define TILE_DOT         6

#define TILE_ART_BASE    8
#define TILE_WALL        (TILE_ART_BASE + ART_WALL * 4)
#define TILE_GOAL        (TILE_ART_BASE + ART_GOAL * 4)
#define TILE_BOX         (TILE_ART_BASE + ART_BOX * 4)
#define TILE_BOX_ON_GOAL (TILE_ART_BASE + ART_BOX_ON_GOAL * 4)

#define TILE_FONT_GREEN  24
#define TILE_WALK_BASE   64
#define TILE_PUSH_BASE   128
#define TILE_BIG_BASE    160
/* The 1x UI font only keeps green glyphs; ten yellow digit tiles in the
 * spare block mark completed levels in the level list. */
#define TILE_FONT_YELLOW 240

/* Palette indices used by the generated solid tiles. */
#define COL_BLACK      0
#define COL_FLOOR      23
#define COL_PANEL      29
#define COL_BORDER     1
#define COL_HIGHLIGHT  4
#define COL_DOT        254
#define COL_YELLOW     251
#define COL_YELLOW_DARK 252
#define COL_GREEN_DARK 253
#define COL_GREEN      254

static gfx_context video;
static uint8_t tile_buf[1024];
static uint8_t line_buf[SCREEN_TILES_X];
static uint8_t text_buf[SCREEN_TILES_X];

/* Sprite slots 0..3 show the player, 4..7 the box being pushed. */
static gfx_sprite actor_sprites[8];

static void load_tile(uint8_t tile)
{
    gfx_tileset_load_none(&video, tile_buf, 256, (uint16_t)tile * 256, 0, 0);
}

static void make_solid(uint8_t tile, uint8_t color)
{
    memset(tile_buf, color, 256);
    load_tile(tile);
}

static void make_dot(uint8_t tile, uint8_t color)
{
    uint8_t x, y;

    memset(tile_buf, COL_BLACK, 256);
    for (y = 6; y < 10; y++)
        for (x = 6; x < 10; x++)
            tile_buf[y * 16 + x] = color;
    load_tile(tile);
}

static void make_glyph(uint8_t tile, uint8_t glyph, uint8_t bright,
                       uint8_t dark)
{
    uint8_t x, y;

    memset(tile_buf, 0, 256);
    for (y = 0; y < 14; y++) {
        uint16_t bits = (uint16_t)sokoban_font[glyph][y * 2] |
                        ((uint16_t)sokoban_font[glyph][y * 2 + 1] << 8);
        for (x = 0; x < 14; x++) {
            if (bits & ((uint16_t)1 << x)) {
                uint16_t p = (uint16_t)(y + 1) * 16 + (x + 1);
                uint16_t s = (uint16_t)(y + 2) * 16 + (x + 2);

                tile_buf[p] = bright;
                if (tile_buf[s] == 0)
                    tile_buf[s] = dark;
            }
        }
    }
    load_tile(tile);
}

static void make_big_glyph(uint8_t glyph)
{
    uint8_t q, x, y;

    for (q = 0; q < 4; q++) {
        uint8_t qx = (uint8_t)((q & 1) * 16);
        uint8_t qy = (uint8_t)((q >> 1) * 16);

        memset(tile_buf, 0, 256);
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                uint8_t sx = (uint8_t)(qx + x);
                uint8_t sy = (uint8_t)(qy + y);

                if (sokoban_big_font[glyph][sy * 4 + (sx >> 3)] &
                    (uint8_t)(1 << (sx & 7)))
                    tile_buf[y * 16 + x] = COL_YELLOW;
            }
        }
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                uint8_t sx, sy;

                if (tile_buf[y * 16 + x] != 0)
                    continue;
                sx = (uint8_t)(qx + x);
                sy = (uint8_t)(qy + y);
                if (sx > 0 && sy > 0) {
                    uint8_t px = (uint8_t)(sx - 1);
                    uint8_t py = (uint8_t)(sy - 1);

                    if (sokoban_big_font[glyph][py * 4 + (px >> 3)] &
                        (uint8_t)(1 << (px & 7)))
                        tile_buf[y * 16 + x] = COL_YELLOW_DARK;
                }
            }
        }
        load_tile((uint8_t)(TILE_BIG_BASE + glyph * 4 + q));
    }
}

static uint8_t big_index(char c)
{
    uint8_t i = 0;

    if (c >= 'a' && c <= 'z')
        c = (char)(c - 32);
    while (sokoban_big_chars[i]) {
        if (sokoban_big_chars[i] == c)
            return i;
        i++;
    }
    return 0;
}

static uint8_t glyph_tile(char c)
{
    uint8_t i = 0;

    if (c >= 'a' && c <= 'z')
        c = (char)(c - 32);
    while (sokoban_font_chars[i]) {
        if (sokoban_font_chars[i] == c)
            return (uint8_t)(TILE_FONT_GREEN + i);
        i++;
    }
    return TILE_FONT_GREEN;     /* space */
}

static uint8_t font_digit_index(void)
{
    uint8_t i = 0;

    while (sokoban_font_chars[i] && sokoban_font_chars[i] != '0')
        i++;
    return i;
}

static void draw_text_yellow_digits(uint8_t x, uint8_t y, const char *s)
{
    while (*s && x < SCREEN_TILES_X) {
        if (*s >= '0' && *s <= '9')
            gfx_tilemap_place(&video,
                              (uint8_t)(TILE_FONT_YELLOW + (*s - '0')),
                              1, x, y);
        else
            gfx_tilemap_place(&video, glyph_tile(*s), 1, x, y);
        x++;
        s++;
    }
}

static void set_quad(gfx_sprite *s, uint8_t base, int16_t x, int16_t y)
{
    s[0].x = (uint16_t)(x + 16);
    s[0].y = (uint16_t)(y + 16);
    s[0].tile = base;
    s[0].flags = 0;
    s[0].options = 0;

    s[1].x = (uint16_t)(x + 32);
    s[1].y = (uint16_t)(y + 16);
    s[1].tile = (uint8_t)(base + 1);
    s[1].flags = 0;
    s[1].options = 0;

    s[2].x = (uint16_t)(x + 16);
    s[2].y = (uint16_t)(y + 32);
    s[2].tile = (uint8_t)(base + 2);
    s[2].flags = 0;
    s[2].options = 0;

    s[3].x = (uint16_t)(x + 32);
    s[3].y = (uint16_t)(y + 32);
    s[3].tile = (uint8_t)(base + 3);
    s[3].flags = 0;
    s[3].options = 0;
}

static void hide_actor_sprites(void)
{
    uint8_t i;

    for (i = 0; i < 8; i++) {
        actor_sprites[i].x = 0;
        actor_sprites[i].y = 512;
        actor_sprites[i].tile = 0;
        actor_sprites[i].flags = 0;
        actor_sprites[i].options = 0;
    }
    gfx_sprite_render_array(&video, 0, actor_sprites, 8);
}

void render_player_sprites(game_t *g)
{
    uint8_t base, frame, i;

    if (g->anim_active) {
        if (g->anim_push && g->anim_dir == DIR_RIGHT)
            base = TILE_PUSH_BASE;
        else if (g->anim_push && g->anim_dir == DIR_LEFT)
            base = (uint8_t)(TILE_PUSH_BASE + 16);
        else
            base = (uint8_t)(TILE_WALK_BASE + g->anim_dir * 16);
        frame = g->player_frame;
    } else {
        base = (uint8_t)(TILE_WALK_BASE + g->player_dir * 16);
        frame = 0;
    }

    set_quad(&actor_sprites[0], (uint8_t)(base + frame * 4),
             g->player_px, g->player_py);

    if (g->anim_active && g->anim_push) {
        set_quad(&actor_sprites[4], TILE_BOX, g->box_px, g->box_py);
    } else {
        for (i = 4; i < 8; i++) {
            actor_sprites[i].x = 0;
            actor_sprites[i].y = 512;
            actor_sprites[i].tile = 0;
            actor_sprites[i].flags = 0;
            actor_sprites[i].options = 0;
        }
    }

    gfx_sprite_render_array(&video, 0, actor_sprites, 8);
}

static void clear_sprites(void)
{
    gfx_sprite sprite;
    uint8_t i;

    sprite.x = 0;
    sprite.y = 512;
    sprite.tile = 0;
    sprite.flags = 0;
    sprite.options = 0;
    for (i = 0; i < GFX_SPRITES_COUNT; i++)
        gfx_sprite_render(&video, i, &sprite);
}

uint8_t render_init(void)
{
    uint8_t i;

    gfx_enable_screen(0);

    if (gfx_initialize(ZVB_CTRL_VID_MODE_GFX_640_8BIT, &video) != GFX_SUCCESS)
        return 1;

    if (gfx_palette_load(&video, (void *)sokoban_palette,
                         sizeof(sokoban_palette), 0) != GFX_SUCCESS)
        return 1;

    clear_sprites();

    gfx_tileset_load_lz(&video, (uint8_t *)sokoban_tiles_lz,
                        sokoban_tiles_lz_size,
                        (uint16_t)TILE_ART_BASE * 256, 0, 0);

    make_solid(TILE_TRANSPARENT, COL_BLACK);
    make_solid(TILE_BLACK, COL_BLACK);
    make_solid(TILE_FLOOR, COL_FLOOR);
    make_solid(TILE_PANEL, COL_PANEL);
    make_solid(TILE_BORDER, COL_BORDER);
    make_solid(TILE_HIGHLIGHT, COL_HIGHLIGHT);
    make_dot(TILE_DOT, COL_DOT);

    for (i = 0; i < NUM_FONT_GLYPHS; i++)
        make_glyph((uint8_t)(TILE_FONT_GREEN + i), i,
                   COL_GREEN, COL_GREEN_DARK);

    {
        uint8_t digit = font_digit_index();

        for (i = 0; i < 10; i++)
            make_glyph((uint8_t)(TILE_FONT_YELLOW + i),
                       (uint8_t)(digit + i),
                       COL_YELLOW, COL_YELLOW_DARK);
    }

    for (i = 0; i < NUM_PLAYER_STRIPS; i++) {
        uint8_t base = (i < 4) ? (uint8_t)(TILE_WALK_BASE + i * 16)
                               : (uint8_t)(TILE_PUSH_BASE + (i - 4) * 16);
        gfx_tileset_load_lz(&video,
            (uint8_t *)&sokoban_player_lz[sokoban_player_lz_offset[i]],
            sokoban_player_lz_size[i], (uint16_t)base * 256, 0, 0);
    }

    for (i = 0; i < NUM_BIG_GLYPHS; i++)
        make_big_glyph(i);

    render_clear();
    gfx_enable_screen(1);
    return 0;
}

void render_shutdown(void)
{
    gfx_enable_screen(0);
    /* The kernel's reset-screen command restores the text mode, the
       default palette and the screen-enable bit. */
    ioctl(DEV_STDOUT, CMD_RESET_SCREEN, NULL);
}

static void fill_row(uint8_t layer, uint8_t y, uint8_t tile)
{
    uint8_t x;

    for (x = 0; x < SCREEN_TILES_X; x++)
        line_buf[x] = tile;
    gfx_tilemap_load(&video, line_buf, SCREEN_TILES_X, layer, 0, y);
}

static void fill_rect(uint8_t layer, uint8_t x, uint8_t y,
                      uint8_t w, uint8_t h, uint8_t tile)
{
    uint8_t i;

    for (i = 0; i < w; i++)
        line_buf[i] = tile;
    while (h--) {
        gfx_tilemap_load(&video, line_buf, w, layer, x, y);
        y++;
    }
}

void render_clear(void)
{
    uint8_t y;

    for (y = 0; y < SCREEN_TILES_Y; y++) {
        fill_row(0, y, TILE_BLACK);
        fill_row(1, y, TILE_TRANSPARENT);
    }
    zvb_ctrl_l0_scr_x_low = 0;
    zvb_ctrl_l0_scr_x_high = 0;
    zvb_ctrl_l0_scr_y_low = 0;
    zvb_ctrl_l0_scr_y_high = 0;
    hide_actor_sprites();
}

static void text_row(uint8_t row, const char *s)
{
    uint8_t x = 0;

    while (*s && x < SCREEN_TILES_X) {
        text_buf[x++] = glyph_tile(*s++);
    }
    while (x < SCREEN_TILES_X)
        text_buf[x++] = TILE_TRANSPARENT;
    gfx_tilemap_load(&video, text_buf, SCREEN_TILES_X, 1, 0, row);
}

static void draw_text(uint8_t x, uint8_t y, const char *s)
{
    while (*s && x < SCREEN_TILES_X) {
        if (*s != ' ')
            gfx_tilemap_place(&video, glyph_tile(*s), 1, x, y);
        x++;
        s++;
    }
}

static void draw_text_centered(uint8_t y, const char *s)
{
    uint8_t len = (uint8_t)strlen(s);

    draw_text((uint8_t)((SCREEN_TILES_X - len) / 2), y, s);
}

static void draw_text_big(uint8_t x, uint8_t y, const char *s)
{
    while (*s && x + 1 < SCREEN_TILES_X) {
        if (*s != ' ') {
            uint8_t base = (uint8_t)(TILE_BIG_BASE + big_index(*s) * 4);

            gfx_tilemap_place(&video, (uint8_t)(base + 0), 1, x, y);
            gfx_tilemap_place(&video, (uint8_t)(base + 1), 1,
                              (uint8_t)(x + 1), y);
            gfx_tilemap_place(&video, (uint8_t)(base + 2), 1, x,
                              (uint8_t)(y + 1));
            gfx_tilemap_place(&video, (uint8_t)(base + 3), 1,
                              (uint8_t)(x + 1), (uint8_t)(y + 1));
        }
        x += 2;
        s++;
    }
}

static void draw_text_big_centered(uint8_t y, const char *s)
{
    uint8_t len = (uint8_t)strlen(s);

    draw_text_big((uint8_t)((SCREEN_TILES_X - len * 2) / 2), y, s);
}

static void draw_art_cell(uint8_t x, uint8_t y, uint8_t base)
{
    gfx_tilemap_place(&video, (uint8_t)(base + 0), 1, x, y);
    gfx_tilemap_place(&video, (uint8_t)(base + 1), 1, (uint8_t)(x + 1), y);
    gfx_tilemap_place(&video, (uint8_t)(base + 2), 1, x, (uint8_t)(y + 1));
    gfx_tilemap_place(&video, (uint8_t)(base + 3), 1, (uint8_t)(x + 1),
                      (uint8_t)(y + 1));
}

static uint8_t *append_str(uint8_t *p, const char *s)
{
    while (*s)
        *p++ = *s++;
    return p;
}

static uint8_t *append_num(uint8_t *p, uint16_t value, uint8_t digits)
{
    uint8_t i;

    for (i = digits; i > 0; i--) {
        p[i - 1] = (uint8_t)('0' + (value % 10));
        value /= 10;
    }
    return p + digits;
}

static void render_hud(game_t *g)
{
    uint8_t line[41];
    uint8_t *p;

    fill_rect(0, 0, 0, SCREEN_TILES_X, HUD_ROWS, TILE_PANEL);

    p = line;
    p = append_str(p, "LEVEL ");
    p = append_num(p, (uint16_t)(g->level + 1), 2);
    p = append_str(p, "/50  BOXES ");
    p = append_num(p, g->boxes_done, 2);
    p = append_str(p, "/");
    p = append_num(p, g->boxes_total, 2);
    p = append_str(p, "  MOVES ");
    p = append_num(p, g->moves, 4);
    *p = 0;
    text_row(0, (const char *)line);

    p = line;
    p = append_str(p, "PUSHES ");
    p = append_num(p, g->pushes, 4);
    p = append_str(p, "   R:RESTART  ESC:MENU");
    *p = 0;
    text_row(1, (const char *)line);
}

void render_hud_update(game_t *g)
{
    render_hud(g);
}

static uint8_t static_tile(const game_t *g, uint8_t lx, uint8_t ly, uint8_t q)
{
    uint16_t idx = (uint16_t)(ly * LEVEL_W_MAX + lx);

    switch (g->map[idx]) {
    case MAP_WALL:
        return (uint8_t)(TILE_WALL + q);
    case MAP_GOAL:
        return (uint8_t)(TILE_GOAL + q);
    default:
        return TILE_FLOOR;
    }
}

static uint8_t dynamic_tile(const game_t *g, uint8_t lx, uint8_t ly, uint8_t q)
{
    uint16_t idx = (uint16_t)(ly * LEVEL_W_MAX + lx);

    /* The pushed box is drawn as sprites while it moves; remove its
       logical destination from the tilemap until the animation ends. */
    if (g->anim_active && g->anim_push &&
        g->anim_box_to_x == lx && g->anim_box_to_y == ly)
        return TILE_TRANSPARENT;

    if (g->boxes[idx]) {
        if (g->map[idx] == MAP_GOAL)
            return (uint8_t)(TILE_BOX_ON_GOAL + q);
        return (uint8_t)(TILE_BOX + q);
    }
    return TILE_TRANSPARENT;
}

void render_cell_update(game_t *g, uint8_t lx, uint8_t ly)
{
    int16_t sx, sy;
    uint8_t qx, qy;

    if (lx >= g->width || ly >= g->height)
        return;

    sx = (int16_t)game_origin_x(g) + lx;
    sy = (int16_t)game_origin_y(g) + ly;
    if (sx < 0 || sx >= BOARD_W || sy < 0 || sy >= BOARD_H)
        return;

    for (qy = 0; qy < 2; qy++) {
        for (qx = 0; qx < 2; qx++) {
            uint8_t q = (uint8_t)(qy * 2 + qx);
            uint8_t tile = dynamic_tile(g, lx, ly, q);

            gfx_tilemap_place(&video, tile, 1,
                              (uint8_t)(sx * 2 + qx),
                              (uint8_t)(HUD_ROWS + sy * 2 + qy));
        }
    }
}

void render_game(game_t *g)
{
    uint8_t tx, ty, qx, sx;
    uint8_t origin_x = game_origin_x(g);
    int8_t origin_y = game_origin_y(g);

    render_hud(g);

    for (tx = 0; tx < SCREEN_TILES_X; tx++)
        line_buf[tx] = TILE_BLACK;

    for (ty = 0; ty < PLAYFIELD_ROWS; ty++) {
        uint8_t cell_row = (uint8_t)(ty >> 1);
        uint8_t qy = (uint8_t)(ty & 1);
        int16_t ly = (int16_t)cell_row - origin_y;

        for (sx = 0; sx < SCREEN_TILES_X; sx++) {
            line_buf[sx] = TILE_BLACK;
            text_buf[sx] = TILE_TRANSPARENT;
        }

        if (ly >= 0 && ly < g->height) {
            for (sx = 0; sx < BOARD_W; sx++) {
                int16_t lx = (int16_t)sx - origin_x;

                if (lx >= 0 && lx < g->width) {
                    for (qx = 0; qx < 2; qx++) {
                        uint8_t q = (uint8_t)(qy * 2 + qx);
                        uint8_t tx2 = (uint8_t)(sx * 2 + qx);

                        line_buf[tx2] = static_tile(g, (uint8_t)lx,
                                                    (uint8_t)ly, q);
                        text_buf[tx2] = dynamic_tile(g, (uint8_t)lx,
                                                     (uint8_t)ly, q);
                    }
                }
            }
        }

        gfx_tilemap_load(&video, line_buf, SCREEN_TILES_X, 0, 0,
                         (uint8_t)(ty + HUD_ROWS));
        gfx_tilemap_load(&video, text_buf, SCREEN_TILES_X, 1, 0,
                         (uint8_t)(ty + HUD_ROWS));
    }

    render_player_sprites(g);
}

static void draw_frame(uint8_t layer, uint8_t x, uint8_t y,
                       uint8_t w, uint8_t h)
{
    fill_rect(layer, x, y, w, h, TILE_PANEL);
    fill_rect(layer, x, y, w, 1, TILE_BORDER);
    fill_rect(layer, x, (uint8_t)(y + h - 1), w, 1, TILE_BORDER);
    fill_rect(layer, x, y, 1, h, TILE_BORDER);
    fill_rect(layer, (uint8_t)(x + w - 1), y, 1, h, TILE_BORDER);
}

void render_title(uint8_t blink, uint8_t solved_count)
{
    char line[20];
    uint8_t *p;

    render_clear();
    draw_frame(0, 2, 2, 36, 26);

    draw_text_big_centered(5, "SOKOBAN");

    draw_art_cell(14, 9, TILE_GOAL);
    draw_art_cell(17, 9, TILE_BOX);
    draw_art_cell(20, 9, (uint8_t)(TILE_WALK_BASE + PLAYER_STRIP_DOWN * 16));
    draw_art_cell(23, 9, TILE_BOX_ON_GOAL);

    draw_text_centered(13, "ROCKS'N'DIAMONDS");
    draw_text_centered(15, "CLASSIC SOKOBAN LEVELS");

    draw_text_centered(18, "50 PUZZLES");
    if (blink)
        draw_text_centered(21, "PRESS SPACE");

    p = (uint8_t *)line;
    p = append_str(p, "SOLVED ");
    p = append_num(p, solved_count, 2);
    p = append_str(p, "/50");
    *p = 0;
    draw_text_centered(24, line);

    draw_text_centered(26, "ESC: QUIT");
}

void render_level_select(uint8_t selected, const uint8_t *progress)
{
    uint8_t i, col, row, cx, cy;
    uint8_t solved = 0;
    char num[3];
    char line[20];
    uint8_t *p;

    render_clear();
    draw_frame(0, 2, 1, 36, 27);

    draw_text_big_centered(2, "SELECT LEVEL");

    for (i = 0; i < LEVEL_COUNT; i++) {
        col = (uint8_t)(i % 10);
        row = (uint8_t)(i / 10);
        cx = (uint8_t)(5 + col * 3);
        cy = (uint8_t)(6 + row * 3);

        if (i == selected)
            fill_rect(0, (uint8_t)(cx - 1), cy, 4, 1, TILE_HIGHLIGHT);

        num[0] = (char)('0' + ((i + 1) / 10));
        num[1] = (char)('0' + ((i + 1) % 10));
        num[2] = 0;
        if (progress[i])
            draw_text_yellow_digits(cx, cy, num);
        else
            draw_text(cx, cy, num);
        if (progress[i]) {
            gfx_tilemap_place(&video, TILE_DOT, 1, (uint8_t)(cx + 2), cy);
            solved++;
        }
    }

    p = (uint8_t *)line;
    p = append_str(p, "SOLVED ");
    p = append_num(p, solved, 2);
    p = append_str(p, "/50");
    *p = 0;
    draw_text_centered(21, line);

    draw_text_centered(24, "ARROWS: SELECT  SPACE: PLAY");
    draw_text_centered(26, "ESC: BACK");
}

void render_message(const char *line1, const char *line2, const char *line3)
{
    /* The same frame is drawn on both layers.  Layer 0 is the background
       revealed by the transparent parts of the glyph tiles; layer 1
       covers every board object, including ones that straddle the frame
       border.  Text tiles replace layer-1 tiles, so their background
       shows the layer-0 panel. */
    hide_actor_sprites();
    draw_frame(0, 4, 10, 32, 11);
    draw_frame(1, 4, 10, 32, 11);
    draw_text_big_centered(12, line1);
    draw_text_centered(16, line2);
    draw_text_centered(18, line3);
}

void render_title_blink(uint8_t on)
{
    fill_rect(1, 14, 21, 11, 1, TILE_TRANSPARENT);
    if (on)
        draw_text(14, 21, "PRESS SPACE");
}
