#include <stdint.h>

#include <zos_errors.h>
#include <zos_sys.h>
#include <zvb_hardware.h>

#include "game.h"
#include "input.h"
#include "levels_data.h"
#include "progress.h"
#include "render.h"
#include "sfx.h"
#include "sounds_generated.h"
#include "splash.h"

#define STATE_TITLE    0
#define STATE_SELECT   1
#define STATE_PLAY     2
#define STATE_PAUSE    3
#define STATE_COMPLETE 4
#define STATE_ALLDONE  5

static game_t game;
static uint8_t progress[LEVEL_COUNT];
static uint8_t state;
static uint8_t selected;
static uint8_t blink;
static uint16_t frame;
static uint8_t pending_dir;
static uint8_t push_delay;
static uint8_t queued_push_dir;
static uint8_t continuous_moves;

#define PUSH_DELAY_FRAMES   2
#define CONTINUOUS_MOVE_MAX 64

static void wait_vblank_start(void)
{
    while ((zvb_ctrl_status & BIT(ZVB_CTRL_STATUS_VBLANK_BIT)) == 0)
        sfx_service();
}

static void wait_vblank_end(void)
{
    while (zvb_ctrl_status & BIT(ZVB_CTRL_STATUS_VBLANK_BIT))
        sfx_service();
}

static uint8_t count_solved(void)
{
    uint8_t i, n = 0;

    for (i = 0; i < LEVEL_COUNT; i++)
        if (progress[i])
            n++;
    return n;
}

static uint8_t action_dir(uint8_t actions)
{
    if (actions & IN_UP)
        return DIR_UP;
    if (actions & IN_RIGHT)
        return DIR_RIGHT;
    if (actions & IN_DOWN)
        return DIR_DOWN;
    if (actions & IN_LEFT)
        return DIR_LEFT;
    return 0xFF;
}

static void show_title(void)
{
    state = STATE_TITLE;
    blink = 1;
    frame = 0;
    pending_dir = 0xFF;
    push_delay = 0;
    queued_push_dir = 0xFF;
    render_title(blink, count_solved());
}

static void show_select(void)
{
    state = STATE_SELECT;
    pending_dir = 0xFF;
    push_delay = 0;
    queued_push_dir = 0xFF;
    render_level_select(selected, progress);
}

static void start_level(uint8_t level)
{
    if (!game_load(&game, level))
        return;
    selected = level;
    pending_dir = 0xFF;
    push_delay = 0;
    queued_push_dir = 0xFF;
    continuous_moves = 0;
    state = STATE_PLAY;
    render_game(&game);
}

static void level_complete(void)
{
    pending_dir = 0xFF;
    push_delay = 0;
    queued_push_dir = 0xFF;
    if (!progress[game.level])
        progress[game.level] = 1;
    progress_save(progress, LEVEL_COUNT);

    state = STATE_COMPLETE;
    render_game(&game);
    render_message("LEVEL COMPLETE", "SPACE: NEXT LEVEL", "ESC: LEVEL SELECT");
    sfx_play(SFX_SOLVE);
}

static void start_move_now(uint8_t dir);

static void start_move(uint8_t dir)
{
    static const int8_t dir_dx[4] = { 0, 1, 0, -1 };
    static const int8_t dir_dy[4] = { -1, 0, 1, 0 };
    int16_t tx = (int16_t)game.player_x + dir_dx[dir];
    int16_t ty = (int16_t)game.player_y + dir_dy[dir];

    if (tx >= 0 && ty >= 0 && tx < game.width && ty < game.height &&
        game.boxes[(uint16_t)ty * LEVEL_W_MAX + (uint8_t)tx]) {
        game.player_dir = dir;
        game.player_frame = 0;
        queued_push_dir = dir;
        push_delay = PUSH_DELAY_FRAMES;
        render_player_sprites(&game);
        return;
    }

    start_move_now(dir);
}

static void start_move_now(uint8_t dir)
{
    static const int8_t dir_dx[4] = { 0, 1, 0, -1 };
    static const int8_t dir_dy[4] = { -1, 0, 1, 0 };
    uint8_t old_x = game.player_x;
    uint8_t old_y = game.player_y;
    int16_t from_px = game.player_px;
    int16_t from_py = game.player_py;
    uint8_t result;

    result = game_move(&game, dir);
    game.player_dir = dir;
    pending_dir = 0xFF;

    if (!result) {
        game.player_frame = 0;
        render_player_sprites(&game);
        return;
    }

    game.anim_active = 1;
    game.anim_frames = PLAYER_MOVE_FRAMES;
    game.anim_dir = dir;
    game.anim_push = (uint8_t)(result >= 2);
    game.anim_from_x = old_x;
    game.anim_from_y = old_y;
    game.player_px = from_px;
    game.player_py = from_py;
    game.player_frame = game.anim_push ? 0 : 1;

    if (game.anim_push) {
        game.anim_box_from_x = (uint8_t)(old_x + dir_dx[dir]);
        game.anim_box_from_y = (uint8_t)(old_y + dir_dy[dir]);
        game.anim_box_to_x = (uint8_t)(game.player_x + dir_dx[dir]);
        game.anim_box_to_y = (uint8_t)(game.player_y + dir_dy[dir]);
        game_cell_pixels(&game, game.anim_box_from_x, game.anim_box_from_y,
                         &game.box_px, &game.box_py);
    }

    game.pending_complete = (uint8_t)(result == 5);

    render_hud_update(&game);
    if (game.anim_push)
        render_cell_update(&game, game.anim_box_from_x, game.anim_box_from_y);
    render_player_sprites(&game);

    if (result == 5 || result == 3)
        sfx_play(SFX_GOAL);
    else if (result == 2 || result == 4)
        sfx_play(SFX_PUSH);
}

static uint8_t after_animation(void)
{
    uint8_t camera;
    uint8_t was_push = game.anim_push;
    uint8_t box_x = game.anim_box_to_x;
    uint8_t box_y = game.anim_box_to_y;

    game_anim_finish(&game);
    camera = game_cam_follow(&game);
    game_sync_player_pixels(&game);

    if (game.pending_complete) {
        game.pending_complete = 0;
        pending_dir = 0xFF;
        level_complete();
        return 1;
    }

    if (was_push) {
        if (camera)
            render_game(&game);
        else
            render_cell_update(&game, box_x, box_y);
    } else if (camera) {
        render_game(&game);
    }

    return 0;
}

static void play_tick(uint8_t actions)
{
    uint8_t dir;

    /* R'n'D's Sokoban objects have a two-frame push delay.  The player
       stands at the cell boundary while this delay runs. */
    if (push_delay) {
        push_delay--;
        if (push_delay) {
            dir = action_dir(actions);
            if (dir <= 3)
                pending_dir = dir;
            render_player_sprites(&game);
            return;
        }
        if (queued_push_dir <= 3) {
            dir = queued_push_dir;
            queued_push_dir = 0xFF;
            start_move_now(dir);
            return;
        }
    }

    if (game.anim_active) {
        if (game_anim_tick(&game)) {
            render_player_sprites(&game);

            dir = action_dir(actions);
            if (dir <= 3)
                pending_dir = dir;

            if (!(actions & (IN_RESTART | IN_CANCEL)))
                return;

            if (after_animation())
                return;
        } else {
            if (after_animation())
                return;
        }
    }

    /* A tapped direction pressed during the previous step. */
    if (pending_dir <= 3) {
        dir = pending_dir;
        pending_dir = 0xFF;
        continuous_moves = 0;
        start_move(dir);
        return;
    }

    /* A real key/pad press in this frame. */
    dir = action_dir(actions);
    if (dir <= 3) {
        continuous_moves = 0;
        start_move(dir);
        return;
    }

    /* A direction that is still held: continue walking immediately. */
    dir = input_held_dir();
    if (dir <= 3 && continuous_moves < CONTINUOUS_MOVE_MAX) {
        continuous_moves++;
        start_move(dir);
        return;
    }

    if (actions & IN_RESTART) {
        pending_dir = 0xFF;
        push_delay = 0;
        queued_push_dir = 0xFF;
        game_restart(&game);
        render_game(&game);
    } else if (actions & IN_CANCEL) {
        pending_dir = 0xFF;
        push_delay = 0;
        queued_push_dir = 0xFF;
        state = STATE_PAUSE;
        render_message("PAUSED", "SPACE: RESUME  R: RESTART",
                       "ESC: LEVEL SELECT");
    } else {
        render_player_sprites(&game);
    }
}

int main(void)
{
    uint8_t actions;

    if (input_init() != 0)
        return 1;

    /* Optional 4bpp splash; render_init() then switches to the game's
       8bpp mode and loads the game palette/tileset. */
    splash_show();
    input_flush();

    if (render_init() != 0)
        return 1;

    /* Drop keys pressed while the game assets were being prepared. */
    input_flush();

    sfx_init();
    progress_load(progress, LEVEL_COUNT);
    selected = 0;

    show_title();

    while (1) {
        wait_vblank_start();
        actions = input_poll();
        sfx_service();
        frame++;

        if (state == STATE_TITLE && (frame & 31) == 0) {
            blink = (uint8_t)!blink;
            render_title_blink(blink);
        }

        switch (state) {
        case STATE_TITLE:
            if (actions & IN_CONFIRM) {
                show_select();
            } else if (actions & IN_CANCEL) {
                render_shutdown();
                exit(0);
            }
            break;

        case STATE_SELECT:
            if (actions & IN_LEFT) {
                if (selected % 10 > 0) {
                    selected--;
                    render_level_select(selected, progress);
                }
            }
            if (actions & IN_RIGHT) {
                if (selected % 10 < 9 && selected + 1 < LEVEL_COUNT) {
                    selected++;
                    render_level_select(selected, progress);
                }
            }
            if (actions & IN_UP) {
                if (selected >= 10) {
                    selected = (uint8_t)(selected - 10);
                    render_level_select(selected, progress);
                }
            }
            if (actions & IN_DOWN) {
                if (selected + 10 < LEVEL_COUNT) {
                    selected = (uint8_t)(selected + 10);
                    render_level_select(selected, progress);
                }
            }
            if (actions & IN_CONFIRM) {
                start_level(selected);
            } else if (actions & IN_CANCEL) {
                show_title();
            }
            break;

        case STATE_PLAY:
            play_tick(actions);
            break;

        case STATE_PAUSE:
            if (actions & IN_CONFIRM) {
                pending_dir = 0xFF;
                state = STATE_PLAY;
                render_game(&game);
            } else if (actions & IN_RESTART) {
                pending_dir = 0xFF;
                game_restart(&game);
                state = STATE_PLAY;
                render_game(&game);
            } else if (actions & IN_CANCEL) {
                selected = game.level;
                show_select();
            }
            break;

        case STATE_COMPLETE:
            if (actions & IN_CONFIRM) {
                if (game.level + 1 < LEVEL_COUNT) {
                    start_level((uint8_t)(game.level + 1));
                } else {
                    state = STATE_ALLDONE;
                    render_message("CONGRATULATIONS", "ALL 50 LEVELS COMPLETE",
                                   "SPACE: TITLE");
                }
            } else if (actions & IN_CANCEL) {
                selected = game.level;
                show_select();
            }
            break;

        case STATE_ALLDONE:
            if (actions & (IN_CONFIRM | IN_CANCEL))
                show_title();
            break;

        default:
            show_title();
            break;
        }

        wait_vblank_end();
    }
}
