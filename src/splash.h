#pragma once

#include <stdint.h>

/* Show the optional splash screen from splash.ztp/splash.zts/splash.ztm.
 *
 * The splash is a 640x480 4bpp (video mode 6) screen.  It is faded in
 * from black, shown for a few seconds or until a key/pad press, then
 * faded out to black.  The caller must initialise input first and load
 * the normal 8bpp game assets afterwards.
 *
 * Returns 1 when the splash was shown, 0 when an asset is missing or
 * cannot be read.  In both cases the video mode is left disabled; the
 * game's render_init() sets the final mode and palette.
 */
uint8_t splash_show(void);
