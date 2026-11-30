# Contributing

This document describes the developer tools, the R'n'D asset pipeline, and
how to verify the converted levels. For the user-facing documentation and
the build/run instructions, see [README.md](../README.md).

## Development setup

- [ZDE](https://github.com/zoul0813/zeal-dev-environment) with the `zvb`
  and `zgdk` dependencies:

  ```sh
  zde deps install zgdk
  ```

- Python 3 with [Pillow](https://python-pillow.org/) for the asset tools.
- A Rocks'n'D checkout for regenerating levels and assets. The project
  uses version 4.4.2.4 (commit `b42509b0`):

  ```sh
  git clone https://git.artsoft.org/rocksndiamonds.git
  ```

- Zeal Native Emulator **1.0.1** for testing. Version 1.0.0 has different
  audio buffering behavior; sound effects are only guaranteed to work
  correctly on 1.0.1 and newer.
- Real hardware testing is welcome (Zeal 8-bit Computer + ZVB).

## Project structure

```text
CMakeLists.txt             ZDE/CMake build
src/main.c                 game states, input, progress
src/splash.c/.h            4bpp splash + fade in/out
src/game.c/.h              level loading, moves, camera
src/render.c/.h            palette, tiles, HUD, screens
src/input.c/.h             ZOS keyboard + SNES gamepad
src/sfx.c/.h               ZVB streamed samples
src/progress.c/.h          SOKOBAN.SAV
src/levels_data.c/.h       packed 50 levels (generated)
src/assets_generated.c/.h  palette, LZ tiles, fonts (generated)
src/sounds_generated.c/.h  samples (generated)
tools/                     converters and checks
levels/*.xsb               levels in text form
assets/splash.*            optional splash screen (ztp/zts/ztm)
docs/                      screenshots and this document
```

The files marked "generated" are written by the scripts in `tools/` and
should not be edited by hand.

## Tools

All scripts are Python 3 and are run from the project root.

### `tools/convert_levels.py`

Converts the original R'n'D binary levels into the compact C table used
by the game.

- Input: `levels/Classic_Games/classic_sokoban/*.level` from the R'n'D
  checkout. Exactly 50 files are expected.
- The R'n'D element numbers are mapped to the game's cell codes:
  floor, wall, goal, box, box on goal, player, player on goal.
- The invisible steel-wall border (element 62) is trimmed.
- The converter validates that each level has exactly one player and that
  the number of boxes equals the number of goals. Levels larger than
  20x16 are rejected (the current set has a maximum of 19x16).
- Cells are packed at 4 bits per cell (two cells per byte).
- Output: `src/levels_data.c/.h` (`level_width`, `level_height`,
  `level_offset`, `level_packed`, `level_name`) and human-readable
  `levels/NNN.xsb` copies.

```sh
python3 tools/convert_levels.py --rnd /path/to/rocksndiamonds
```

XSB characters: space (floor), `#` (wall), `.` (goal), `$` (box),
`*` (box on goal), `@` (player), `+` (player on goal).

### `tools/prepare_assets.py`

Extracts the graphics and fonts from R'n'D and generates
`src/assets_generated.c/.h`.

- Input: `graphics/gfx_classic/RocksElements.png`, `RocksHeroes.png`,
  `RocksFontSmall.png`, `RocksFontBig.png`.
- R'n'D art is 32x32 while the ZVB uses 16x16 hardware tiles, so every
  cell is split into four quadrants (top-left, top-right, bottom-left,
  bottom-right).
- The palette is taken from `RocksElements.png`. `RocksHeroes.png` has a
  slightly different palette, so its pixels are remapped to the closest
  colors in the element palette.
- The following palette indices are reserved for the UI and are written
  into the generated palette: 251 yellow, 252 dark yellow, 253 dark green,
  254 green, 255 black.
- Art extracted: wall, goal, box, box on goal.
- Player animation: walk up/right/down/left, plus push right/left. Each
  strip has four 32x32 frames (16 hardware tiles), LZ-compressed
  independently.
- Fonts: 14x14 glyphs from `RocksFontSmall.png` and 32x32 glyphs from
  `RocksFontBig.png`.
- Also writes `assets/preview.png` (a development preview of the
  extracted art and font).

```sh
python3 tools/prepare_assets.py --rnd /path/to/rocksndiamonds
```

The character lists live in `FONT_CHARS` and `BIG_CHARS` inside the
script. If a new UI string needs a character that is not in these lists,
add it there and regenerate the assets. Keep the lists short: the tileset
has only 256 tiles.

### `tools/prepare_sounds.py`

Converts the R'n'D WAV effects to the format of the ZVB sample voice.

- Input: `sounds/snd_classic/pusch.wav`, `deng.wav`, `buing.wav`.
- Resamples to unsigned 8-bit mono at 7350 Hz (the ZVB sample divider is
  5, so the rate is 44091 / 6).
- Trims leading/trailing silence, normalizes the peak to 210, and applies
  a 3 ms fade in/out so the samples do not click.
- Output: `src/sounds_generated.c/.h` with `SFX_PUSH`, `SFX_GOAL`, and
  `SFX_SOLVE` tables and lengths.

```sh
python3 tools/prepare_sounds.py --rnd /path/to/rocksndiamonds
```

At runtime the samples are streamed through the ZVB sample voice FIFO
(256 bytes) by `src/sfx.c`. `sfx_play()` fills the FIFO before releasing
the voice, and a repeated copy of the same effect is ignored while the
previous one is still playing, so rapid pushes do not queue a second copy.

### `tools/pack_xsb.py`

Packs `levels/*.xsb` back into `src/levels_data.c/.h`. This is useful for
editing individual levels or testing without an R'n'D checkout; the byte
format is identical to the one produced by `convert_levels.py`.

```sh
python3 tools/pack_xsb.py
```

Options: `--dir <path>` (default `levels/`) and `--count <n>` (default
50).

### `tools/verify_levels.py`

Verifies that the packed table matches the human-readable XSB files.

- Parses `level_width`, `level_height`, `level_offset`, and
  `level_packed` from `src/levels_data.c`.
- Decodes every cell and compares it with `levels/*.xsb`.
- Checks the level dimensions.
- Prints `OK: 50 levels, ...` on success and exits non-zero on any
  mismatch.

```sh
python3 tools/verify_levels.py
```

This is the quick check to run after any change to the levels or the
packing code, and it is suitable for CI.

### `tools/solve_level.py`

A push-based Sokoban solver with reverse-pull dead-square pruning. It is a
development tool for checking individual levels, not part of the game
binary; it can be slow on complex levels.

```sh
python3 tools/solve_level.py levels/038.xsb
python3 tools/solve_level.py levels/038.xsb --limit 3000000
```

## Asset pipeline

### Levels

The R'n'D level files use one element byte per cell. The converter maps
the relevant elements to the game's seven cell codes, trims the invisible
border, validates the puzzle, and packs the result at 4 bits per cell. The
XSB copies are the source of truth for manual edits and for
`verify_levels.py`.

### Graphics

R'n'D's classic element graphics are 32x32 pixels. The renderer splits
each cell into four 16x16 hardware tiles, so a single 32x32 element
occupies four consecutive tiles. The generated tile layout is:

```text
0-7      solid/UI tiles (transparent, black, floor, panel, border,
         highlight, dot, spare)
8-23     static art (4 elements x 4 tiles)
24-63    green 14x14 UI font (40 glyphs)
64-127   walk strips (4 directions x 16 tiles)
128-159  push strips (right and left, 16 tiles each)
160-239  big 32x32 font (20 glyphs x 4 tiles)
240-249  yellow digits 0-9 for completed levels
250-255  spare
```

Each animation strip is LZ-compressed and loaded into VRAM once at
startup. During gameplay the player tiles are not reloaded, so movement
stays smooth. If you change the number of font glyphs or strips, update
the tile layout in `src/render.c` as well.

### Player animation

The player has four walk strips (up, right, down, left) and two push
strips (right, left). Each strip contains four frames, and each frame has
four tiles. The tile base of a frame is `strip_base + frame * 4`; the walk
strips start at 64 and the push strips at 128 (right) and 144 (left).

A push is animated by drawing the player and the pushed box as sprites
while the logical destination is removed from the tilemap, then restoring
it when the animation finishes. The push has a two-frame delay, matching
the R'n'D Sokoban object behavior.

### Sounds

The ZVB sample voice plays unsigned 8-bit samples from a 256-byte FIFO.
The game streams each effect from the generated arrays, refilling the
FIFO from `sfx_service()`. The sample rate is fixed at 7350 Hz. Keep new
effects short; a sample must fit the streaming model and should not be
much longer than the existing push effect.

### Splash screen

The splash is optional and consists of three files:

```text
splash.ztp   - 16 RGB565 colors, 32 bytes
splash.zts   - raw 4bpp tiles, 128 bytes per tile, up to 512 tiles
splash.ztm   - 40x30 layer-0 tiles followed by 40x30 layer-1 attributes,
               2400 bytes
```

The splash is shown in video mode 6 (640x480, 4 bpp). Because the
layer-1 attributes may select different palette banks, the 16 colors are
replicated into all 16 palette banks. After the fade-out,
`render_init()` switches to the game's video mode 4 (640x480, 8 bpp) and
reloads the palette, tiles, fonts, and player strips.

## Level verification

After changing levels or the packing code:

```sh
python3 tools/verify_levels.py
```

Expected output:

```text
OK: 50 levels, 6091 packed bytes, max 19x16
```

To rebuild the table from the XSB files without an R'n'D checkout:

```sh
python3 tools/pack_xsb.py
python3 tools/verify_levels.py
```

## Regenerating everything

With an R'n'D checkout and Pillow installed:

```sh
python3 tools/convert_levels.py --rnd /path/to/rocksndiamonds
python3 tools/prepare_assets.py --rnd /path/to/rocksndiamonds
python3 tools/prepare_sounds.py --rnd /path/to/rocksndiamonds
zde cmake
python3 tools/verify_levels.py
```

## Testing

1. Build with `zde cmake`.
2. Run in Zeal Native Emulator 1.0.1 (or newer).
3. Check the following:
   - all 50 levels start and are playable;
   - movement is continuous while a direction is held, and a short tap
     moves exactly one cell;
   - the two-frame push delay and the push/goal/solve sounds;
   - restart, pause, level select, and progress save/load;
   - camera scrolling on levels taller than 14 cells;
   - the optional splash (skip by key, fade in/out, mode switch);
   - the level complete screen.
4. Run `python3 tools/verify_levels.py`.

## Code style

- C for SDCC, 4-space indentation, English comments.
- Keep all source and documentation ASCII-only.
- Do not hand-edit generated files; update the generator and regenerate.
- Respect the 256-tile budget; see the tile layout above.
- Keep the ZOS/ZVB/ZGDK APIs standard so the code also works on real
  hardware.

## License

The original source code, build files, and tools are MIT (see
`LICENSE`). R'n'D graphics, fonts, sounds, and levels are not covered by
MIT and are used with the author's permission (see `NOTICE`). By
contributing code you agree that it is licensed under the MIT license.
