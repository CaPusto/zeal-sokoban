# SOKOBAN for Zeal 8-bit Computer

A port of the classic **Sokoban** puzzle game to the
[Zeal 8-bit Computer](https://zeal8bit.com/) with the
[Zeal Video Board](https://zeal8bit.com/docs/zvb/en/foreword/).

The game logic, levels, graphics, and sounds come from
[Rocks'n'Diamonds](https://git.artsoft.org/rocksndiamonds.git):
it uses the `levels/Classic_Games/classic_sokoban` set and the classic
R'n'D assets. The project is built with the
[Zeal Development Environment](https://github.com/zoul0813/zeal-dev-environment)
and tested in the
[Zeal Native Emulator](https://github.com/Zeal8bit/Zeal-NativeEmulator).

## Screenshots

| Splash |
| --- |
| ![Splash](docs/splash.png) |

| Title screen | Level select |
| --- | --- |
| ![Title](docs/title.png) | ![Level select](docs/level_select.png) |

| Game | Pause |
| --- | --- |
| ![Game](docs/game.png) | ![Pause](docs/pause.png) |

| Large level (scrolling) | Level complete screen |
| --- | --- |
| ![Level 24](docs/level24.png) | ![Complete](docs/complete.png) |

| Level 50: boxes on goals |
| --- |
| ![Level 50](docs/level50.png) |

## Features

- **50 classic Sokoban levels** from R'n'D, with unchanged geometry.
- Optional splash screen made from R'n'D assets: **640x480, 4 bpp
  (video mode 6)**, fade in/out, skipped by any key. After the splash the
  game switches to **640x480, 8 bpp (video mode 4)**.
- Game video mode **640x480, 8 bpp, two layers** (ZVB).
- Original R'n'D **32x32** graphics: every level element is split into
  four 16x16 hardware tiles.
- Visible area: **20x14 cells**. Levels up to 19x16; for levels taller
  than 14 cells the camera follows the player (R'n'D style).
- Smooth movement of the player and the pushed box using R'n'D frames:
  4 animation frames per direction, 8 frames per cell (normal R'n'D
  speed). The player and the pushed box are rendered as sprites, so
  movement is not tied to the tile grid.
- Holding a direction moves the player continuously, without stopping at
  cell boundaries. Long presses work on both the keyboard and the SNES
  gamepad.
- A short delay (2 frames) before pushing a box, matching R'n'D Sokoban
  objects.
- HUD: level number, boxes on goals, moves, pushes.
- **Restart**, pause, and selection of any of the 50 levels.
- In the level menu, completed levels are marked with a **yellow number**
  and a green dot.
- Progress is saved to `SOKOBAN.SAV` next to the binary.
- R'n'D sound effects: push, box placed on a goal, level complete
  (streamed through the ZVB sample voice).
- Keyboard and SNES gamepad support.
- All game assets are embedded in the `.bin`. The splash screen is
  optional and stored as separate `splash.ztp`, `splash.zts`, and
  `splash.ztm` files; without them the game starts directly on the title
  screen. The only file the game creates is `SOKOBAN.SAV`.

## Requirements

- [ZDE](https://github.com/zoul0813/zeal-dev-environment) with the
  `zvb` and `zgdk` dependencies installed:

  ```sh
  zde deps install zgdk
  ```

- A Zeal 8-bit Computer with the Zeal Video Board (ZVB, firmware v1.0.0
  or newer), or the Zeal Native Emulator with a Zeal 8-bit OS image.
- Zeal 8-bit OS is required to run the game; the game uses the ZOS API
  (files, keyboard, returning to the shell).

## Building

From the project directory:

```sh
cd ~/zeal-projects/sokoban
zde cmake
```

Output:

```text
bin/sokoban.bin   - executable for Zeal 8-bit OS
bin/sokoban.ihx   - Intel HEX
bin/sokoban.map   - linker map
```

## Running

### Emulator

```sh
cd ~/zeal-projects/sokoban
~/zeal-native-emulator/zeal-native \
  --rom ~/zeal-native-emulator/zos/os_with_romdisk.img \
  --uprog bin/sokoban.bin
```

Run it from the project directory: `SOKOBAN.SAV` is created in the
current directory.

When launched with `--uprog`, the game replaces the ZOS shell. After
exiting the game the emulator window may stay black; this is a side
effect of this launch method, so just close the emulator window. When
launched from an SD card, the game returns to the shell.

### Real hardware

Copy `bin/sokoban.bin` to an SD/CF card (for example with
`zde image tf add bin/sokoban.bin && zde image tf create`) and run it
from the ZOS shell:

```sh
./sokoban.bin
```

Alternatively, transfer the file over UART with `load <size-in-bytes>`;
the size can be obtained with `wc -c < bin/sokoban.bin`.

### Splash screen

The splash files live in `assets/` and are copied to `bin/` next to
`sokoban.bin` during the build:

```text
splash.ztp   - 16-color palette
splash.zts   - 4bpp tileset 640x480
splash.ztm   - 40x30 tilemap (layer 0 + layer 1 attributes)
```

The game looks for them next to the binary, in `assets/`, and on the
`H:/`, `T:/`, and `A:/` drives. The splash is shown in **video mode 6
(640x480, 4 bpp)**: fade in from black, 5-second hold (any key or gamepad
button skips it), fade out to black. Then the game switches to **video
mode 4 (640x480, 8 bpp)** and loads its tiles. If at least one file is
missing or unreadable, the splash is skipped.

To use it from an SD/CF card, put `sokoban.bin` and the three `splash.*`
files in the same directory.

## Controls

| Action | Keyboard | SNES gamepad |
| --- | --- | --- |
| Move | Arrow keys or W/A/S/D | D-pad |
| Confirm / start | Space, Enter, Z, X | A, B, Start |
| Restart level | R | X |
| Pause / back | Esc, Q | Select |
| Quit game (title screen) | Esc, Q | Select |

In the level select menu: arrow keys move across the 10x5 grid,
Space/Enter plays, Esc goes back.

Hold a direction to walk continuously. Long D-pad presses are also
supported on the gamepad.

## Progress

Completed levels are saved to `SOKOBAN.SAV` (54 bytes: the `SKB1`
header + 50 flags). The file is searched for in the current directory,
then in `H:/SOKOBAN.SAV` and `A:/SOKOBAN.SAV`. If the file is missing or
corrupted, progress is treated as empty.

## R'n'D levels and graphics

Source data:

- levels: `levels/Classic_Games/classic_sokoban/*.level` from R'n'D;
- graphics: `graphics/gfx_classic/RocksElements.png` (wall, goal, box,
  box on goal), `RocksHeroes.png` (player), `RocksFontSmall.png` (HUD),
  `RocksFontBig.png` (title and messages);
- sounds: `sounds/snd_classic/pusch.wav`, `deng.wav`, `buing.wav`.

Preparation pipeline:

1. `tools/convert_levels.py` reads the binary R'n'D levels, removes the
   invisible border, validates the number of players/boxes/goals, and
   packs cells at 4 bits each. The result is `src/levels_data.c`.
   Human-readable copies are in `levels/*.xsb`.
2. `tools/prepare_assets.py` extracts the 32x32 sprites, splits them into
   four 16x16 tiles, converts the `RocksHeroes.png` palette to the shared
   `RocksElements.png` palette, compresses the tiles with LZ, and extracts
   the 14x14 and 32x32 font masks. The player frames (4 directions x 4
   frames plus the left/right push strips) are packed into separate LZ
   streams and loaded into VRAM once at startup. During gameplay the
   player tiles are not reloaded, so movement stays smooth.
3. `tools/prepare_sounds.py` resamples the WAV files to unsigned 8-bit
   7350 Hz, trims silence, applies a fade, and generates the sample
   tables.

All assets are embedded in the binary; the game does not need R'n'D or
its files at runtime.

Regeneration (requires an R'n'D checkout and Python 3 with Pillow):

```sh
python3 tools/convert_levels.py --rnd /path/to/rocksndiamonds
python3 tools/prepare_assets.py --rnd /path/to/rocksndiamonds
python3 tools/prepare_sounds.py --rnd /path/to/rocksndiamonds
zde cmake
```

## Verification

```sh
python3 tools/verify_levels.py
```

The script compares the packed table with `levels/*.xsb` and checks the
dimensions (maximum 19x16).

For debugging, the table can be rebuilt from the XSB files:

```sh
python3 tools/pack_xsb.py
```

`tools/solve_level.py` is an auxiliary push-based solver for checking
individual levels (not part of the game and potentially slow on complex
levels).

## Project structure

```text
CMakeLists.txt          ZDE/CMake build
src/main.c              game states, input, progress
src/splash.c/.h         4bpp splash + fade in/out
src/game.c/.h           level loading, moves, camera
src/render.c/.h         palette, tiles, HUD, screens
src/input.c/.h          ZOS keyboard + SNES gamepad
src/sfx.c/.h            ZVB streamed samples
src/progress.c/.h       SOKOBAN.SAV
src/levels_data.c/.h    packed 50 levels (generated)
src/assets_generated.c/.h  palette, LZ tiles, fonts (generated)
src/sounds_generated.c/.h  samples (generated)
tools/                  converters and checks
levels/*.xsb            levels in text form
assets/splash.*         splash screen (ztp/zts/ztm)
docs/                   screenshots
```

## Status

- Tested in **Zeal Native Emulator 1.0.1** with a Zeal 8-bit OS image:
  loading all 50 levels, continuous movement while holding a direction,
  smooth player and pushed-box animation, the pre-push delay, restart,
  pause, progress save/load, camera scrolling, and the level complete
  screen.
- Fixed "sticky" arrow keys: a short press gives exactly one step, holding
  moves continuously via typematic repeats, and releasing stops the player
  within the current animation step. If the break code is lost, a watchdog
  stops movement after 12 frames.
- Splash screen verified: mode 6, fade in/out, hold/skip by key, then
  switching to mode 4 and correct game startup.
- Not tested on real hardware or with a physical SNES gamepad: the code
  uses only the standard ZOS/ZVB/ZGDK APIs, but hardware testing is
  welcome.

## Acknowledgements

- **Holger Schemel**, author of
  [Rocks'n'Diamonds](https://www.artsoft.org/rocksndiamonds/), for kindly
  allowing the use of R'n'D graphics, fonts, sounds, and classic Sokoban
  levels in this port. Thank you for the game itself and for preserving
  the classic assets so carefully!
- The **Zeal 8-bit Computer** community, for ZDE, the ZVB SDK, ZGDK, and
  the Zeal Native Emulator, without which this port would have been much
  harder to build and test.

## License

The original source code, build files, and tools are **MIT**, see
[LICENSE](LICENSE).

R'n'D graphics, fonts, sounds, and levels are **not covered by MIT**.
They come from Rocks'n'Diamonds and are used with the author's
permission; see [NOTICE](NOTICE) for details.
