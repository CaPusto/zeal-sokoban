#pragma once

#include <stdint.h>

enum {
    IN_UP      = 1 << 0,
    IN_RIGHT   = 1 << 1,
    IN_DOWN    = 1 << 2,
    IN_LEFT    = 1 << 3,
    IN_CONFIRM = 1 << 4,
    IN_RESTART = 1 << 5,
    IN_CANCEL  = 1 << 6
};

uint8_t input_init(void);
void input_flush(void);

/* Poll the keyboard and the first SNES pad once.  Returns newly pressed
 * actions.  input_held_dir() reports directions that remain held, so the
 * game can keep walking without waiting for keyboard typematic repeats.
 */
uint8_t input_poll(void);

/* Direction currently held on the keyboard or the first pad, or 0xFF. */
uint8_t input_held_dir(void);
