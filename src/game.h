#pragma once

#include <stdint.h>

#include "levels_data.h"

#define BOARD_W 20
#define BOARD_H 14
#define HUD_ROWS 2
#define PLAYFIELD_ROWS (30 - HUD_ROWS)

#define MAP_FLOOR 0
#define MAP_WALL 1
#define MAP_GOAL 2

#define DIR_UP 0
#define DIR_RIGHT 1
#define DIR_DOWN 2
#define DIR_LEFT 3

/* R'n'D's normal player move delay for the classic levels. */
#define PLAYER_MOVE_FRAMES 8

#define PLAYER_STRIP_UP         0
#define PLAYER_STRIP_RIGHT      1
#define PLAYER_STRIP_DOWN       2
#define PLAYER_STRIP_LEFT       3
#define PLAYER_STRIP_PUSH_RIGHT 4
#define PLAYER_STRIP_PUSH_LEFT  5

typedef struct {
    uint8_t level;
    uint8_t width;
    uint8_t height;
    uint8_t map[LEVEL_CELLS];
    uint8_t boxes[LEVEL_CELLS];
    uint8_t player_x;
    uint8_t player_y;
    uint8_t cam_y;
    uint16_t moves;
    uint16_t pushes;
    uint8_t boxes_total;
    uint8_t boxes_done;

    /* Visual state.  The player itself is drawn with four hardware
       sprites so that it can move smoothly between cells; the board
       tilemap never contains the player. */
    uint8_t player_dir;
    uint8_t player_frame;
    int16_t player_px;
    int16_t player_py;

    uint8_t anim_active;
    uint8_t anim_frames;
    uint8_t anim_dir;
    uint8_t anim_push;
    uint8_t anim_from_x;
    uint8_t anim_from_y;
    uint8_t anim_box_from_x;
    uint8_t anim_box_from_y;
    uint8_t anim_box_to_x;
    uint8_t anim_box_to_y;
    int16_t box_px;
    int16_t box_py;
    uint8_t pending_complete;
} game_t;

uint8_t game_load(game_t *g, uint8_t level);
uint8_t game_move(game_t *g, uint8_t dir);
uint8_t game_restart(game_t *g);
uint8_t game_cam_follow(game_t *g);
uint8_t game_solved(const game_t *g);
uint8_t game_origin_x(const game_t *g);
int8_t game_origin_y(const game_t *g);
void game_cell_pixels(const game_t *g, uint8_t x, uint8_t y,
                      int16_t *px, int16_t *py);
void game_sync_player_pixels(game_t *g);
uint8_t game_anim_tick(game_t *g);
void game_anim_finish(game_t *g);
