#!/usr/bin/env python3
"""Extract the Sokoban graphics and font from Rocks'n'Diamonds.

The Zeal Video Board has 16x16 hardware tiles.  R'n'D's classic element
graphics are 32x32, so every cell is split into four 16x16 quadrants
(TL, TR, BL, BR), exactly like the Gem Digger port.

The palette is taken from RocksElements.png.  RocksHeroes.png uses a
slightly different palette, so its pixels are remapped to the closest
colours in the element palette.

Outputs:
    src/assets_generated.c/.h   palette, LZ-compressed art, font masks
    assets/preview.png          development preview

Usage:
    python3 tools/prepare_assets.py --rnd /path/to/rocksndiamonds
"""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
ASSETS = ROOT / "assets"

# Palette entries reserved for the HUD font and opaque black.
COL_BLACK = 255
COL_YELLOW_DARK = 252
COL_YELLOW = 251
COL_GREEN_DARK = 253
COL_GREEN = 254

RESERVED = {
    COL_YELLOW: (255, 255, 0),
    COL_YELLOW_DARK: (204, 204, 0),
    COL_GREEN_DARK: (0, 170, 0),
    COL_GREEN: (0, 255, 0),
    COL_BLACK: (0, 0, 0),
}

# 32x32 art, in the order used by the renderer.  Coordinates are tile
# positions in the source sheets.
ARTS = [
    ("wall",          "elements", 4, 0,  False),
    ("goal",          "elements", 10, 7, False),
    ("box",           "elements", 9, 7,  True),
    ("box_on_goal",   "elements", 11, 7, False),
]

# R'n'D player animation strips.  Each entry is the four 32x32 frames
# of one direction.  The order matches DIR_UP, DIR_RIGHT, DIR_DOWN,
# DIR_LEFT followed by the left/right pushing strips.
PLAYER_STRIPS = [
    ("walk_up",     [(4, 0), (5, 0), (6, 0), (7, 0)]),
    ("walk_right",  [(4, 1), (5, 1), (6, 1), (7, 1)]),
    ("walk_down",   [(0, 0), (1, 0), (2, 0), (3, 0)]),
    ("walk_left",   [(0, 1), (1, 1), (2, 1), (3, 1)]),
    ("push_right",  [(0, 2), (1, 2), (2, 2), (3, 2)]),
    ("push_left",   [(4, 2), (5, 2), (6, 2), (7, 2)]),
]

# Characters needed by the 32x32 title/message font.  Keeping this list
# short leaves enough of the 256-tile tileset for the 16x16 HUD font.
BIG_CHARS = " ABCDEFGIKLMNOPRSTUV"

# Characters used by the 16x16 HUD/menu font.  Keeping this list minimal
# frees enough tileset space to keep all player animation strips resident
# in VRAM, so movement never has to reload a strip.
FONT_CHARS = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/'"


def rgb565(rgb):
    r, g, b = rgb
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def palette_rgb(pal):
    return [tuple(pal[i * 3:i * 3 + 3]) for i in range(256)]


def nearest_index(rgb, palette):
    r, g, b = rgb
    best = 0
    best_d = 1 << 30
    for i, (pr, pg, pb) in enumerate(palette):
        d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
        if d < best_d:
            best_d = d
            best = i
    return best


def extract_tile(img, xpos, ypos, src_pal, dst_pal, remap):
    tile = img.crop((xpos * 32, ypos * 32, xpos * 32 + 32, ypos * 32 + 32))
    px = tile.load()
    out = bytearray(1024)

    if not remap:
        for y in range(32):
            for x in range(32):
                out[y * 32 + x] = px[x, y]
        return bytes(out)

    src_rgb = palette_rgb(src_pal)
    dst_rgb = palette_rgb(dst_pal)
    lut = [nearest_index(src_rgb[i], dst_rgb) for i in range(256)]
    for y in range(32):
        for x in range(32):
            out[y * 32 + x] = lut[px[x, y]]
    return bytes(out)


def border_transparency(tile):
    """Make the border-connected colour-0 background transparent.

    Interior black pixels are changed to index 255, which is also black
    but opaque, so details such as eyes and outlines stay visible.
    """
    data = bytearray(tile)
    width = height = 32
    seen = bytearray(width * height)
    stack = []

    for x in range(width):
        stack.append((x, 0))
        stack.append((x, height - 1))
    for y in range(height):
        stack.append((0, y))
        stack.append((width - 1, y))

    while stack:
        x, y = stack.pop()
        idx = y * width + x
        if seen[idx] or data[idx] != 0:
            continue
        seen[idx] = 1
        if x > 0:
            stack.append((x - 1, y))
        if x + 1 < width:
            stack.append((x + 1, y))
        if y > 0:
            stack.append((x, y - 1))
        if y + 1 < height:
            stack.append((x, y + 1))

    for i in range(width * height):
        if data[i] == 0 and not seen[i]:
            data[i] = COL_BLACK

    return bytes(data)


def quadrants(tile):
    out = []
    for qy in range(2):
        for qx in range(2):
            buf = bytearray(256)
            for y in range(16):
                for x in range(16):
                    buf[y * 16 + x] = tile[(qy * 16 + y) * 32 + qx * 16 + x]
            out.append(bytes(buf))
    return out


def lz_tile(data):
    """Compress one 256-byte tile in the ZVB gfx_tileset_load_lz format."""
    out = bytearray()
    p = 0
    n = 256

    while p < n:
        maxlen = min(67, n - p)
        best_len = 0
        best_off = 0

        for off in range(1, min(256, p) + 1):
            length = 0
            while (length < maxlen and
                   data[p + length] == data[p + length - off]):
                length += 1
            if length > best_len:
                best_len = length
                best_off = off
                if length == maxlen:
                    break

        if best_len >= 4:
            if best_off <= 16 and best_len <= 6:
                out.append(0x80 | ((best_len - 3) << 4) | (best_off - 1))
            else:
                out.append(0xC0 | (best_len - 4))
                out.append(best_off - 1)
            p += best_len
            continue

        if best_len == 3 and best_off <= 16:
            out.append(0x80 | ((best_len - 3) << 4) | (best_off - 1))
            p += best_len
            continue

        start = p
        while p < n and (p - start) < 64:
            if p > start:
                nl = 0
                no = 0
                look = min(67, n - p)
                for off in range(1, min(256, p) + 1):
                    length = 0
                    while (length < look and
                           data[p + length] == data[p + length - off]):
                        length += 1
                    if length > nl:
                        nl = length
                        no = off
                        if length == look:
                            break
                if nl >= 4 or (nl == 3 and no <= 16):
                    break
            p += 1

        count = p - start
        out.append(0x40 | (count - 1))
        out += data[start:p]

    return bytes(out)


def preview(arts, palette, font):
    scale = 4
    width = len(arts) * 32 * scale
    height = 32 * scale + 4 * 16 * 2
    img = Image.new("RGB", (width, height), (0, 0, 0))
    px = img.load()

    for i, tile in enumerate(arts):
        for y in range(32):
            for x in range(32):
                idx = tile[y * 32 + x]
                if idx == 0:
                    # Checkerboard for transparency.
                    rgb = (40, 40, 40) if (x // 4 + y // 4) & 1 else (80, 80, 80)
                else:
                    rgb = palette[idx]
                for dy in range(scale):
                    for dx in range(scale):
                        px[i * 32 * scale + x * scale + dx,
                           y * scale + dy] = rgb

    for idx, ch in enumerate(FONT_CHARS):
        gx = idx % 10
        gy = idx // 10
        mask = font[idx]
        for y in range(14):
            row = mask[y * 2] | (mask[y * 2 + 1] << 8)
            for x in range(14):
                if row & (1 << x):
                    ox = (gx * 16 + x + 1) * 2
                    oy = 32 * scale + (gy * 16 + y + 1) * 2
                    for dy in range(2):
                        for dx in range(2):
                            px[ox + dx, oy + dy] = palette[COL_GREEN]

    img.save(ASSETS / "preview.png")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--rnd", default="rocksndiamonds",
                        help="path to a Rocks'n'Diamonds checkout")
    args = parser.parse_args()

    gfx = Path(args.rnd) / "graphics" / "gfx_classic"
    elements = Image.open(gfx / "RocksElements.png").convert("P")
    heroes = Image.open(gfx / "RocksHeroes.png").convert("P")
    font_img = Image.open(gfx / "RocksFontSmall.png").convert("P")
    big_img = Image.open(gfx / "RocksFontBig.png").convert("P")

    images = {"elements": elements, "heroes": heroes}
    palettes = {
        "elements": elements.getpalette(),
        "heroes": heroes.getpalette(),
    }
    global_pal = elements.getpalette()
    for index, rgb in RESERVED.items():
        global_pal[index * 3:index * 3 + 3] = list(rgb)
    palette = palette_rgb(global_pal)

    arts = []
    quads = []
    for name, src, xpos, ypos, transparent in ARTS:
        tile = extract_tile(images[src], xpos, ypos,
                            palettes[src], global_pal, src != "elements")
        if transparent:
            tile = border_transparency(tile)
        arts.append(tile)
        quads.extend(quadrants(tile))
        print(f"{name:16s} {len(tile)} bytes")

    # Player animation strips.  Each strip is 16 tiles (4 frames times
    # 4 quadrants), LZ-compressed independently so the renderer can load
    # the current strip into a 16-tile slot.
    player_first = []
    player_lz = bytearray()
    player_offsets = []
    player_sizes = []
    for name, positions in PLAYER_STRIPS:
        player_offsets.append(len(player_lz))
        strip = bytearray()
        for n, (xpos, ypos) in enumerate(positions):
            tile = extract_tile(heroes, xpos, ypos,
                                palettes["heroes"], global_pal, True)
            tile = border_transparency(tile)
            if n == 0:
                player_first.append(tile)
            for q in quadrants(tile):
                strip += lz_tile(q)
        player_sizes.append(len(strip))
        player_lz += strip
        print(f"{name:16s} {len(strip)} LZ bytes")

    # Font: only the characters used by the UI/menus.  RocksFontSmall is
    # laid out as 16 glyphs per row at 14x14 pixels.
    font = []
    for ch in FONT_CHARS:
        index = ord(ch) - 32
        gx = (index % 16) * 14
        gy = 140 + (index // 16) * 14
        glyph = font_img.crop((gx, gy, gx + 14, gy + 14))
        mask = bytearray(28)
        for y in range(14):
            row = 0
            for x in range(14):
                if glyph.getpixel((x, y)) != 0:
                    row |= 1 << x
            mask[y * 2] = row & 0xFF
            mask[y * 2 + 1] = (row >> 8) & 0xFF
        font.append(bytes(mask))

    # 32x32 title/message font from RocksFontBig.png.  The big font block
    # starts at y=480; it is laid out as 16 glyphs per row, 32x32 each.
    big_font = []
    for ch in BIG_CHARS:
        index = ord(ch) - 32
        col = index % 16
        row = index // 16
        glyph = big_img.crop((col * 32, 480 + row * 32,
                              col * 32 + 32, 480 + row * 32 + 32))
        mask = bytearray(128)
        for y in range(32):
            for x in range(32):
                if glyph.getpixel((x, y)) != 0:
                    mask[y * 4 + (x >> 3)] |= 1 << (x & 7)
        big_font.append(bytes(mask))

    # Static LZ stream in tile order: wall, goal, box, box_on_goal.
    lz = bytearray()
    for tile in quads:
        lz += lz_tile(tile)

    preview(arts + player_first, palette, font)

    header = [
        "/* Auto-generated by tools/prepare_assets.py - do not edit. */",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "#define NUM_ARTS 4",
        f"#define NUM_FONT_GLYPHS {len(FONT_CHARS)}",
        f"#define NUM_PLAYER_STRIPS {len(PLAYER_STRIPS)}",
        f"#define NUM_BIG_GLYPHS {len(BIG_CHARS)}",
        "",
        "enum {",
        "    ART_WALL = 0,",
        "    ART_GOAL,",
        "    ART_BOX,",
        "    ART_BOX_ON_GOAL,",
        "};",
        "",
        "extern const uint16_t sokoban_palette[256];",
        "extern const uint8_t sokoban_tiles_lz[];",
        "extern const uint16_t sokoban_tiles_lz_size;",
        "extern const uint8_t sokoban_player_lz[];",
        "extern const uint16_t sokoban_player_lz_offset[NUM_PLAYER_STRIPS];",
        "extern const uint16_t sokoban_player_lz_size[NUM_PLAYER_STRIPS];",
        "extern const uint8_t sokoban_font[NUM_FONT_GLYPHS][28];",
        "extern const char sokoban_font_chars[];",
        "extern const uint8_t sokoban_big_font[NUM_BIG_GLYPHS][128];",
        "extern const char sokoban_big_chars[];",
        "",
    ]
    (SRC / "assets_generated.h").write_text("\n".join(header), encoding="ascii")

    source = [
        "/* Auto-generated by tools/prepare_assets.py - do not edit. */",
        '#include "assets_generated.h"',
        "",
        "const uint16_t sokoban_palette[256] = {",
    ]
    for i in range(0, 256, 4):
        values = ", ".join(
            f"0x{rgb565(palette[j]):04X}" for j in range(i, i + 4)
        )
        source.append(f"    {values},")
    source += [
        "};",
        "",
        f"const uint16_t sokoban_tiles_lz_size = {len(lz)};",
        "",
        "const uint8_t sokoban_tiles_lz[] = {",
    ]
    for i in range(0, len(lz), 16):
        source.append("    " + ", ".join(f"0x{b:02X}" for b in lz[i:i + 16]) + ",")
    source += ["};", "", "const uint16_t sokoban_player_lz_offset[NUM_PLAYER_STRIPS] = {"]
    source.append("    " + ", ".join(str(v) for v in player_offsets) + ",")
    source += ["};", "", "const uint16_t sokoban_player_lz_size[NUM_PLAYER_STRIPS] = {"]
    source.append("    " + ", ".join(str(v) for v in player_sizes) + ",")
    source += ["};", "", "const uint8_t sokoban_player_lz[] = {"]
    for i in range(0, len(player_lz), 16):
        source.append("    " + ", ".join(f"0x{b:02X}" for b in player_lz[i:i + 16]) + ",")
    source += ["};", ""]
    def c_char(ch):
        if ch == "'":
            return "'\\''"
        if ch == "\\":
            return "'\\\\'"
        return "'" + ch + "'"

    source.append("const char sokoban_font_chars[] = {" +
                  ", ".join(c_char(ch) for ch in FONT_CHARS) + ", 0};")
    source.append("")
    source += ["const uint8_t sokoban_font[NUM_FONT_GLYPHS][28] = {"]
    for ch, mask in zip(FONT_CHARS, font):
        label = "space" if ch == 32 else repr(ch)
        source.append(f"    /* {label} */ {{" + ", ".join(f"0x{b:02X}" for b in mask) + "},")
    source += ["};", ""]

    source.append("const char sokoban_big_chars[] = {" +
                  ", ".join(repr(ch) for ch in BIG_CHARS) + ", 0};")
    source.append("")
    source.append("const uint8_t sokoban_big_font[NUM_BIG_GLYPHS][128] = {")
    for ch, mask in zip(BIG_CHARS, big_font):
        label = "space" if ch == " " else repr(ch)
        source.append(f"    /* {label} */ {{")
        for off in range(0, 128, 16):
            source.append("        " + ", ".join(f"0x{b:02X}" for b in mask[off:off + 16]) + ",")
        source.append("    },")
    source += ["};", ""]
    (SRC / "assets_generated.c").write_text("\n".join(source), encoding="ascii")

    print()
    print(f"wrote {SRC / 'assets_generated.c'} ({len(lz)} LZ bytes)")
    print(f"wrote {SRC / 'assets_generated.h'}")
    print(f"wrote {ASSETS / 'preview.png'}")


if __name__ == "__main__":
    main()
