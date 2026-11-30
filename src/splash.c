#include <stdint.h>
#include <string.h>

#include <zos_errors.h>
#include <zos_time.h>
#include <zos_vfs.h>

#include <zvb_gfx.h>
#include <zvb_hardware.h>
#include <zvb_sprite.h>

#include "input.h"
#include "splash.h"

#define SPLASH_ZTP      "splash.ztp"
#define SPLASH_ZTS      "splash.zts"
#define SPLASH_ZTM      "splash.ztm"

#define SPLASH_CHUNK    512
#define SPLASH_PAL_LEN  16      /* splash palette is a single 16-color set */
#define SPLASH_PAL_256  256
#define SPLASH_ROWS     30
#define SPLASH_COLS     40
#define SPLASH_HOLD_SEC 5
#define SPLASH_FRAMES   (SPLASH_HOLD_SEC * 60)

static uint8_t splash_buf[SPLASH_CHUNK];
static uint16_t splash_pal_target[SPLASH_PAL_LEN];
static uint16_t splash_pal_current[SPLASH_PAL_256];

/*
 * Look for the assets next to the binary, in the host filesystem root
 * used by the emulator, and in the project's assets/ directory.
 */
static zos_dev_t open_splash(const char* name)
{
    static const char* roots[] = {
        "H:/", "assets/", "H:/assets/", "", "bin/", "H:/bin/", "T:/", "A:/"
    };
    char path[32];
    uint8_t i;

    for (i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
        zos_dev_t dev;

        strcpy(path, roots[i]);
        strcat(path, name);

        dev = open(path, O_RDONLY);
        if (dev >= 0)
            return dev;
    }

    return -1;
}

/*
 * Apply a brightness level (0..32) to the splash palette.  The splash
 * assets use a 16-color palette; the same 16 colors are copied into all
 * 16 palette banks, because layer-1 attributes may select any bank.
 */
static void splash_apply_brightness(gfx_context* ctx, uint8_t level)
{
    uint8_t i, bank;

    for (i = 0; i < SPLASH_PAL_LEN; i++) {
        const uint16_t c = splash_pal_target[i];
        const uint16_t r = (uint16_t)((((c >> 11) & 0x1F) * level) >> 5);
        const uint16_t g = (uint16_t)((((c >> 5) & 0x3F) * level) >> 5);
        const uint16_t b = (uint16_t)(((c & 0x1F) * level) >> 5);
        const uint16_t faded = (uint16_t)((r << 11) | (g << 5) | b);

        for (bank = 0; bank < 16; bank++)
            splash_pal_current[bank * 16 + i] = faded;
    }

    gfx_palette_load(ctx, splash_pal_current, sizeof(splash_pal_current), 0);
}

/* msleep() also works in headless emulator sessions, where there is no
 * visible v-blank. */
static void splash_wait_frame(void)
{
    msleep(16);
}

static void splash_hide_sprites(gfx_context* ctx)
{
    gfx_sprite sprite;
    uint8_t i;

    sprite.x = 0;
    sprite.y = 512;
    sprite.tile = 0;
    sprite.flags = 0;
    sprite.options = 0;
    for (i = 0; i < GFX_SPRITES_COUNT; i++)
        gfx_sprite_render(ctx, i, &sprite);
}

static uint8_t splash_load(gfx_context* ctx)
{
    zos_dev_t dev;
    uint16_t size;
    uint16_t off;
    uint8_t y;

    /* Palette: 16 RGB565 entries. */
    dev = open_splash(SPLASH_ZTP);
    if (dev < 0)
        return 0;

    size = (uint16_t)sizeof(splash_pal_target);
    if (read(dev, splash_pal_target, &size) != ERR_SUCCESS ||
        size < sizeof(splash_pal_target)) {
        close(dev);
        return 0;
    }
    close(dev);

    splash_apply_brightness(ctx, 0);

    /* Tileset: raw 4bpp tiles, 128 bytes each (up to 512 tiles). */
    dev = open_splash(SPLASH_ZTS);
    if (dev < 0)
        return 0;

    off = 0;
    for (;;) {
        size = SPLASH_CHUNK;
        if (read(dev, splash_buf, &size) != ERR_SUCCESS || size == 0)
            break;
        if (gfx_tileset_load_none(ctx, splash_buf, size, off, 0, 0) !=
            GFX_SUCCESS) {
            close(dev);
            return 0;
        }
        off = (uint16_t)(off + size);
    }
    close(dev);

    /* Tilemap: 30 rows of layer-0 tiles, then 30 rows of layer-1
       attributes. */
    dev = open_splash(SPLASH_ZTM);
    if (dev < 0)
        return 0;

    for (y = 0; y < SPLASH_ROWS; y++) {
        size = SPLASH_COLS;
        if (read(dev, splash_buf, &size) != ERR_SUCCESS ||
            size < SPLASH_COLS) {
            close(dev);
            return 0;
        }
        gfx_tilemap_load(ctx, splash_buf, SPLASH_COLS, 0, 0, y);
    }
    for (y = 0; y < SPLASH_ROWS; y++) {
        size = SPLASH_COLS;
        if (read(dev, splash_buf, &size) != ERR_SUCCESS ||
            size < SPLASH_COLS) {
            close(dev);
            return 0;
        }
        gfx_tilemap_load(ctx, splash_buf, SPLASH_COLS, 1, 0, y);
    }
    close(dev);

    return 1;
}

uint8_t splash_show(void)
{
    gfx_context ctx;
    uint16_t frames = 0;
    uint8_t level;

    gfx_enable_screen(0);

    if (gfx_initialize(ZVB_CTRL_VID_MODE_GFX_640_4BIT, &ctx) != GFX_SUCCESS)
        return 0;

    splash_hide_sprites(&ctx);

    if (!splash_load(&ctx)) {
        gfx_enable_screen(0);
        return 0;
    }

    /* Fade in from black. */
    gfx_enable_screen(1);
    for (level = 0; level <= 32; level++) {
        splash_wait_frame();
        splash_apply_brightness(&ctx, level);
        frames++;
    }

    /* Wait for a key/pad press, or for the hold time to expire. */
    while (frames < SPLASH_FRAMES) {
        if (input_poll() != 0)
            break;
        splash_wait_frame();
        frames++;
    }

    /* Fade out to black. */
    for (level = 32; level != 0xFF; level--) {
        splash_wait_frame();
        splash_apply_brightness(&ctx, level);
    }

    gfx_enable_screen(0);
    return 1;
}
