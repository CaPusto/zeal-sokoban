# SOKOBAN for Zeal 8-bit Computer

A port of the classic **Sokoban** puzzle game to the
[Zeal 8-bit Computer](https://zeal8bit.com/) with the
[Zeal Video Board](https://zeal8bit.com/docs/zvb/en/foreword/).

50 classic levels from
[Rocks'n'Diamonds](https://git.artsoft.org/rocksndiamonds.git), original
R'n'D graphics and sounds, smooth sprite animation, keyboard and SNES
gamepad support, and progress saving. Built with
[ZDE](https://github.com/zoul0813/zeal-dev-environment) and tested in the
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

- **50 classic Sokoban levels** from R'n'D, unchanged geometry.
- **640x480, 8 bpp, two layers** (ZVB) with original **32x32** R'n'D
  graphics.
- Smooth R'n'D player and box animation (4 frames per direction, 8 frames
  per cell).
- Continuous walking while a direction is held; a 2-frame push delay
  before each push.
- Optional **4 bpp splash** (video mode 6) with fade in/out, then
  switching to the game's video mode 4.
- HUD, restart, pause, and level select; completed levels are marked in
  yellow.
- Progress saved to `SOKOBAN.SAV`.
- R'n'D sound effects: push, box on goal, level complete.
- Keyboard and SNES gamepad support.
- All game assets are embedded in the `.bin`; the splash files are
  optional.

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

For the asset conversion pipeline and the developer tools, see
[docs/CONTRIBUTING.md](docs/CONTRIBUTING.md).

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

The optional splash files are copied from `assets/` to `bin/` during the
build:

```text
splash.ztp   - 16-color palette
splash.zts   - 4bpp tileset 640x480
splash.ztm   - 40x30 tilemap (layer 0 + layer 1 attributes)
```

The game looks for them next to the binary, in `assets/`, and on the
`H:/`, `T:/`, and `A:/` drives. The splash is shown in video mode 6
(640x480, 4 bpp): fade in, 5-second hold (any key or gamepad button
skips it), fade out. Then the game switches to video mode 4 (640x480,
8 bpp). If any file is missing, the splash is skipped.

To use it from an SD/CF card, put `sokoban.bin` and the three `splash.*`
files in the same directory.

## Status

- Tested in **Zeal Native Emulator 1.0.1** with a Zeal 8-bit OS image:
  all 50 levels, continuous movement, player/box animation, push delay,
  restart, pause, progress save/load, camera scrolling, and the level
  complete screen.
- Fixed "sticky" arrow keys: a short press gives exactly one step,
  holding moves continuously, and releasing stops the player within the
  current animation step.
- Splash verified: mode 6, fade in/out, hold/skip by key, then switching
  to mode 4.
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
