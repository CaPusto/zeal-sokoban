#include <string.h>

#include "game.h"
#include "levels_data.h"

static const int8_t dir_dx[4] = { 0, 1, 0, -1 };
static const int8_t dir_dy[4] = { -1, 0, 1, 0 };

static uint16_t cell_index(uint8_t x, uint8_t y)
{
    return (uint16_t)(y * LEVEL_W_MAX + x);
}

static uint8_t at(const uint8_t *grid, uint8_t x, uint8_t y)
{
    return grid[cell_index(x, y)];
}

static void set_cell(uint8_t *grid, uint8_t x, uint8_t y, uint8_t v)
{
    grid[cell_index(x, y)] = v;
}

uint8_t game_load(game_t *g, uint8_t level)
{
    uint8_t x, y;
    uint16_t i;
    uint16_t offset;

    if (level >= LEVEL_COUNT)
        return 0;

    memset(g->map, MAP_FLOOR, sizeof(g->map));
    memset(g->boxes, 0, sizeof(g->boxes));

    g->level = level;
    g->width = level_width[level];
    g->height = level_height[level];
    g->moves = 0;
    g->pushes = 0;
    g->boxes_total = 0;
    g->boxes_done = 0;
    g->player_x = 0;
    g->player_y = 0;

    offset = level_offset[level];
    i = 0;
    for (y = 0; y < g->height; y++) {
        for (x = 0; x < g->width; x++, i++) {
            uint8_t byte = level_packed[offset + (i >> 1)];
            uint8_t code = (i & 1) ? (byte & 0x0F) : (byte >> 4);
            uint16_t idx = cell_index(x, y);

            switch (code) {
            case 0:                     /* floor */
                break;
            case 1:                     /* wall */
                g->map[idx] = MAP_WALL;
                break;
            case 2:                     /* goal */
                g->map[idx] = MAP_GOAL;
                break;
            case 3:                     /* box */
                g->boxes[idx] = 1;
                g->boxes_total++;
                break;
            case 4:                     /* box on goal */
                g->map[idx] = MAP_GOAL;
                g->boxes[idx] = 1;
                g->boxes_total++;
                g->boxes_done++;
                break;
            case 5:                     /* player */
                g->player_x = x;
                g->player_y = y;
                break;
            case 6:                     /* player on goal */
                g->map[idx] = MAP_GOAL;
                g->player_x = x;
                g->player_y = y;
                break;
            default:
                break;
            }
        }
    }

    /* Some levels are wider than the visible board.  All 50 classic
       levels are at most 19x16, but clamp the camera consistently. */
    if (g->height > BOARD_H) {
        int16_t cam = (int16_t)g->player_y - (BOARD_H / 2);
        int16_t max = (int16_t)g->height - BOARD_H;
        if (cam < 0)
            cam = 0;
        if (cam > max)
            cam = max;
        g->cam_y = (uint8_t)cam;
    } else {
        g->cam_y = 0;
    }

    g->player_dir = DIR_DOWN;
    g->player_frame = 0;
    g->anim_active = 0;
    g->anim_frames = 0;
    g->anim_push = 0;
    g->pending_complete = 0;
    game_sync_player_pixels(g);

    return 1;
}

uint8_t game_restart(game_t *g)
{
    return game_load(g, g->level);
}

uint8_t game_origin_x(const game_t *g)
{
    return (uint8_t)((BOARD_W - g->width) / 2);
}

int8_t game_origin_y(const game_t *g)
{
    if (g->height <= BOARD_H)
        return (int8_t)((BOARD_H - g->height) / 2);
    return (int8_t)(-(int8_t)g->cam_y);
}

void game_cell_pixels(const game_t *g, uint8_t x, uint8_t y,
                      int16_t *px, int16_t *py)
{
    *px = (int16_t)((int16_t)game_origin_x(g) + x) * 32;
    *py = (int16_t)(HUD_ROWS * 16) +
          (int16_t)((int16_t)game_origin_y(g) + y) * 32;
}

void game_sync_player_pixels(game_t *g)
{
    game_cell_pixels(g, g->player_x, g->player_y, &g->player_px, &g->player_py);
}

uint8_t game_move(game_t *g, uint8_t dir)
{
    int16_t nx, ny;
    uint8_t target;

    if (dir > 3)
        return 0;

    nx = (int16_t)g->player_x + dir_dx[dir];
    ny = (int16_t)g->player_y + dir_dy[dir];
    if (nx < 0 || ny < 0 || nx >= g->width || ny >= g->height)
        return 0;

    target = at(g->map, (uint8_t)nx, (uint8_t)ny);
    if (target == MAP_WALL)
        return 0;

    if (at(g->boxes, (uint8_t)nx, (uint8_t)ny)) {
        int16_t bx = nx + dir_dx[dir];
        int16_t by = ny + dir_dy[dir];
        uint8_t was_goal = (target == MAP_GOAL);
        uint8_t now_goal;

        if (bx < 0 || by < 0 || bx >= g->width || by >= g->height)
            return 0;
        if (at(g->map, (uint8_t)bx, (uint8_t)by) == MAP_WALL)
            return 0;
        if (at(g->boxes, (uint8_t)bx, (uint8_t)by))
            return 0;

        now_goal = at(g->map, (uint8_t)bx, (uint8_t)by) == MAP_GOAL;

        set_cell(g->boxes, (uint8_t)nx, (uint8_t)ny, 0);
        if (was_goal)
            g->boxes_done--;
        set_cell(g->boxes, (uint8_t)bx, (uint8_t)by, 1);
        if (now_goal)
            g->boxes_done++;

        g->player_x = (uint8_t)nx;
        g->player_y = (uint8_t)ny;
        g->moves++;
        g->pushes++;

        if (game_solved(g))
            return 5;
        if (now_goal && !was_goal)
            return 3;
        if (was_goal && !now_goal)
            return 4;
        return 2;
    }

    g->player_x = (uint8_t)nx;
    g->player_y = (uint8_t)ny;
    g->moves++;
    return 1;
}

uint8_t game_cam_follow(game_t *g)
{
    uint8_t old = g->cam_y;
    int16_t cam;

    if (g->height <= BOARD_H)
        return 0;

    cam = g->cam_y;
    if ((int16_t)g->player_y < cam + 2)
        cam = (int16_t)g->player_y - 2;
    else if ((int16_t)g->player_y > cam + BOARD_H - 3)
        cam = (int16_t)g->player_y - (BOARD_H - 3);

    if (cam < 0)
        cam = 0;
    if (cam > (int16_t)g->height - BOARD_H)
        cam = (int16_t)g->height - BOARD_H;

    g->cam_y = (uint8_t)cam;
    return g->cam_y != old;
}

uint8_t game_solved(const game_t *g)
{
    return g->boxes_total > 0 && g->boxes_done == g->boxes_total;
}

uint8_t game_anim_tick(game_t *g)
{
    uint8_t t;
    int16_t from_x, from_y, to_x, to_y;

    if (!g->anim_active)
        return 0;

    if (g->anim_frames)
        g->anim_frames--;

    if (g->anim_frames == 0) {
        g->anim_active = 0;
        g->player_frame = 0;
        game_sync_player_pixels(g);
        return 0;
    }

    t = (uint8_t)(PLAYER_MOVE_FRAMES - g->anim_frames);

    game_cell_pixels(g, g->anim_from_x, g->anim_from_y, &from_x, &from_y);
    game_cell_pixels(g, g->player_x, g->player_y, &to_x, &to_y);
    g->player_px = (int16_t)(from_x + ((to_x - from_x) * t) /
                             PLAYER_MOVE_FRAMES);
    g->player_py = (int16_t)(from_y + ((to_y - from_y) * t) /
                             PLAYER_MOVE_FRAMES);

    if (g->anim_push) {
        game_cell_pixels(g, g->anim_box_from_x, g->anim_box_from_y,
                         &from_x, &from_y);
        game_cell_pixels(g, g->anim_box_to_x, g->anim_box_to_y,
                         &to_x, &to_y);
        g->box_px = (int16_t)(from_x + ((to_x - from_x) * t) /
                              PLAYER_MOVE_FRAMES);
        g->box_py = (int16_t)(from_y + ((to_y - from_y) * t) /
                              PLAYER_MOVE_FRAMES);
        g->player_frame = (uint8_t)((t * 4) / PLAYER_MOVE_FRAMES);
    } else {
        g->player_frame = (uint8_t)(1 + ((t >> 1) & 3));
        if (g->player_frame > 3)
            g->player_frame = 3;
    }

    return 1;
}

void game_anim_finish(game_t *g)
{
    if (!g->anim_active)
        return;
    g->anim_active = 0;
    g->anim_frames = 0;
    g->player_frame = 0;
    game_sync_player_pixels(g);
}
