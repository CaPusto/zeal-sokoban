#include <stdint.h>

#include <zos_errors.h>
#include <zos_vfs.h>
#include <zos_keyboard.h>

#include <zgdk/input/button_map.h>
#include <zgdk/input/controller.h>

#include "input.h"

#define INPUT_BUFFER 32

/* Ignore queued typematic make codes for a few frames after a release. */
#define KEY_RELEASE_LOCK 4

/* A held keyboard direction is only considered "still held" while its
 * typematic repeats keep arriving.  Some emulators send a single make
 * code and no repeats; in that case a tap must move exactly one cell,
 * not run away after the release is lost.  The timeout is short so a
 * delayed break code cannot make the player coast for half a second. */
#define HOLD_REPEAT_FRAMES 12

static const uint8_t dir_codes[4][2] = {
    { KB_UP_ARROW,    KB_KEY_W },
    { KB_RIGHT_ARROW, KB_KEY_D },
    { KB_DOWN_ARROW,  KB_KEY_S },
    { KB_LEFT_ARROW,  KB_KEY_A },
};

static uint8_t key_down[256];
static uint8_t dir_lock[4];
static uint8_t kb_last_dir;
static uint8_t kb_repeat_ok;
static uint8_t kb_hold;

static uint8_t release_pending;
static uint8_t release_dir;
static uint8_t release_clear;

static uint16_t pad_last;
static uint8_t pad_present;
static uint8_t pad_held_dir;

static uint8_t dir_action(uint8_t dir)
{
    switch (dir) {
    case 0:
        return IN_UP;
    case 1:
        return IN_RIGHT;
    case 2:
        return IN_DOWN;
    default:
        return IN_LEFT;
    }
}

static uint8_t code_dir(uint8_t code)
{
    switch (code) {
    case KB_UP_ARROW:
    case KB_KEY_W:
        return 0;
    case KB_RIGHT_ARROW:
    case KB_KEY_D:
        return 1;
    case KB_DOWN_ARROW:
    case KB_KEY_S:
        return 2;
    case KB_LEFT_ARROW:
    case KB_KEY_A:
        return 3;
    default:
        return 0xFF;
    }
}

/* The ZOS PS/2 driver can lose the 0xE0 prefix of an extended arrow
 * release and report it as a numpad direction code instead. */
static uint8_t numpad_dir(uint8_t code)
{
    switch (code) {
    case KB_NUMPAD_8:
        return 0;
    case KB_NUMPAD_6:
        return 1;
    case KB_NUMPAD_2:
        return 2;
    case KB_NUMPAD_4:
        return 3;
    default:
        return 0xFF;
    }
}

static uint8_t keys_held_direction(void)
{
    if (key_down[KB_UP_ARROW] || key_down[KB_KEY_W])
        return 0;
    if (key_down[KB_RIGHT_ARROW] || key_down[KB_KEY_D])
        return 1;
    if (key_down[KB_DOWN_ARROW] || key_down[KB_KEY_S])
        return 2;
    if (key_down[KB_LEFT_ARROW] || key_down[KB_KEY_A])
        return 3;
    return 0xFF;
}

static void clear_direction(uint8_t dir)
{
    if (dir > 3)
        return;

    key_down[dir_codes[dir][0]] = 0;
    key_down[dir_codes[dir][1]] = 0;
    dir_lock[dir] = KEY_RELEASE_LOCK;

    if (kb_last_dir == dir) {
        kb_last_dir = keys_held_direction();
        kb_repeat_ok = 0;
        kb_hold = 0;
    }
}

static uint8_t key_to_action(uint8_t code, uint8_t *dir)
{
    *dir = code_dir(code);
    if (*dir <= 3)
        return dir_action(*dir);

    switch (code) {
    case KB_KEY_SPACE:
    case KB_KEY_ENTER:
    case KB_KEY_Z:
    case KB_KEY_X:
        return IN_CONFIRM;
    case KB_KEY_R:
        return IN_RESTART;
    case KB_ESC:
    case KB_KEY_Q:
        return IN_CANCEL;
    default:
        return 0;
    }
}

static uint8_t pad_to_action(uint16_t changed, uint8_t *dir)
{
    *dir = 0xFF;

    if (changed & BUTTON_UP) {
        *dir = 0;
        return IN_UP;
    }
    if (changed & BUTTON_RIGHT) {
        *dir = 1;
        return IN_RIGHT;
    }
    if (changed & BUTTON_DOWN) {
        *dir = 2;
        return IN_DOWN;
    }
    if (changed & BUTTON_LEFT) {
        *dir = 3;
        return IN_LEFT;
    }
    if (changed & (BUTTON_A | BUTTON_B | BUTTON_START))
        return IN_CONFIRM;
    if (changed & BUTTON_X)
        return IN_RESTART;
    if (changed & BUTTON_SELECT)
        return IN_CANCEL;
    return 0;
}

static uint8_t pad_held_direction(uint16_t pad)
{
    if (pad & BUTTON_UP)
        return 0;
    if (pad & BUTTON_RIGHT)
        return 1;
    if (pad & BUTTON_DOWN)
        return 2;
    if (pad & BUTTON_LEFT)
        return 3;
    return 0xFF;
}

void input_flush(void)
{
    uint8_t buf[INPUT_BUFFER];
    uint16_t size;
    uint8_t i;
    zos_err_t err;

    do {
        size = INPUT_BUFFER;
        err = read(DEV_STDIN, buf, &size);
    } while (err == ERR_SUCCESS && size > 0);

    for (size = 0; size < 256; size++)
        key_down[size] = 0;
    for (i = 0; i < 4; i++)
        dir_lock[i] = 0;

    pad_last = 0;
    kb_last_dir = 0xFF;
    kb_repeat_ok = 0;
    kb_hold = 0;
    release_pending = 0;
    release_dir = 0xFF;
    release_clear = 0;
    pad_held_dir = 0xFF;
}

uint8_t input_init(void)
{
    void *arg = (void *)(KB_READ_NON_BLOCK | KB_MODE_RAW);

    if (ioctl(DEV_STDIN, KB_CMD_SET_MODE, arg) != ERR_SUCCESS)
        return 1;

    input_flush();

    if (controller_init() == ERR_SUCCESS &&
        controller_is_pad(SNES_PORT1))
        pad_present = 1;

    return 0;
}

uint8_t input_poll(void)
{
    uint8_t buf[INPUT_BUFFER];
    uint16_t size, i;
    uint8_t actions = 0;
    uint8_t dir;
    zos_err_t err;

    do {
        size = INPUT_BUFFER;
        err = read(DEV_STDIN, buf, &size);
        if (err != ERR_SUCCESS)
            break;

        for (i = 0; i < size; i++) {
            uint8_t code = buf[i];
            uint8_t ndir;

            /* A numpad direction code while a direction is held (or
               right after a release marker) is the emulator's lost
               0xE0 arrow release, not a new key press. */
            ndir = numpad_dir(code);
            if (ndir <= 3) {
                uint8_t held = (kb_last_dir <= 3) ?
                               kb_last_dir : keys_held_direction();

                if (release_pending || held <= 3) {
                    if (held <= 3)
                        clear_direction(held);
                    clear_direction(ndir);
                    release_pending = 0;
                    release_clear = 0;
                    continue;
                }

                /* A real numpad press (no arrow held): use it as a
                   direction, but never let a locked repeat retrigger. */
                if (dir_lock[ndir])
                    continue;
                if (!key_down[code]) {
                    key_down[code] = 1;
                    kb_last_dir = ndir;
                    kb_repeat_ok = 0;
                    kb_hold = 0;
                    actions |= dir_action(ndir);
                } else if (kb_last_dir == ndir) {
                    kb_repeat_ok = 1;
                    kb_hold = HOLD_REPEAT_FRAMES;
                }
                continue;
            }

            if (code == KB_RELEASED) {
                release_pending = 1;
                release_clear = 4;
                release_dir = (kb_last_dir <= 3) ?
                              kb_last_dir : keys_held_direction();
                continue;
            }

            if (release_pending) {
                uint8_t rdir = code_dir(code);

                release_pending = 0;
                release_clear = 0;

                if (rdir <= 3) {
                    key_down[code] = 0;
                    clear_direction(rdir);
                    if (release_dir <= 3 && release_dir != rdir)
                        clear_direction(release_dir);
                } else {
                    /* Release of a non-direction key (Space, Enter,
                       R, Esc...).  Clear it so the next press is seen
                       as a fresh key instead of sticking down forever. */
                    key_down[code] = 0;
                }
                continue;
            }

            {
                uint8_t was_down = key_down[code];
                uint8_t action;

                action = key_to_action(code, &dir);

                if (dir <= 3) {
                    if (dir_lock[dir])
                        continue;

                    key_down[code] = 1;

                    if (was_down) {
                        /* Typematic repeat: keep the direction alive for
                           continuous movement, but do not emit a new
                           action (a lost release must not run away). */
                        if (dir == kb_last_dir) {
                            kb_repeat_ok = 1;
                            kb_hold = HOLD_REPEAT_FRAMES;
                        }
                    } else {
                        kb_last_dir = dir;
                        kb_repeat_ok = 0;
                        kb_hold = 0;
                        actions |= dir_action(dir);
                    }
                } else {
                    key_down[code] = 1;
                    if (action && !was_down)
                        actions |= action;
                }
            }
        }
    } while (err == ERR_SUCCESS && size > 0);

    /* Expire queued-repeat locks. */
    for (i = 0; i < 4; i++)
        if (dir_lock[i])
            dir_lock[i]--;

    /* A held keyboard direction is only trusted while repeats refresh
       this watchdog.  This is the safety net for a lost release. */
    if (kb_repeat_ok) {
        if (kb_hold)
            kb_hold--;
        else
            kb_repeat_ok = 0;
    }

    /* An orphan release marker (its key code never arrived). */
    if (release_pending) {
        if (release_clear)
            release_clear--;
        if (!release_clear) {
            if (release_dir <= 3)
                clear_direction(release_dir);
            release_pending = 0;
        }
    }

    if (pad_present) {
        uint16_t pad = controller_read_pad(SNES_PORT1);

        if (pad != 0xFFFF && controller_pad_valid(pad)) {
            uint16_t changed = (uint16_t)(pad & ~pad_last);
            uint8_t action;

            action = pad_to_action(changed, &dir);
            if (action)
                actions |= action;
            pad_held_dir = pad_held_direction(pad);
            pad_last = pad;
        } else {
            pad_last = 0xFFFF;
            pad_held_dir = 0xFF;
        }
    }

    return actions;
}

uint8_t input_held_dir(void)
{
    /* Keyboard: only after a typematic repeat, so a single tap cannot
       keep walking after its release was lost.  Pad: the current
       report is authoritative, so holding the D-pad walks. */
    if (kb_repeat_ok && kb_last_dir <= 3)
        return kb_last_dir;
    if (pad_held_dir <= 3)
        return pad_held_dir;
    return 0xFF;
}
