#pragma once

#include <stdint.h>

#include "game.h"

uint8_t render_init(void);
void render_shutdown(void);
void render_clear(void);

void render_game(game_t *g);
void render_hud_update(game_t *g);
void render_cell_update(game_t *g, uint8_t lx, uint8_t ly);
void render_title(uint8_t blink, uint8_t solved_count);
void render_title_blink(uint8_t on);
void render_player_sprites(game_t *g);
void render_level_select(uint8_t selected, const uint8_t *progress);
void render_message(const char *line1, const char *line2, const char *line3);
