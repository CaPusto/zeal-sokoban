#!/usr/bin/env python3
"""Convert the R'n'D classic Sokoban levels into a compact C table.

The source level files are the ones shipped with Rocks'n'Diamonds:

    levels/Classic_Games/classic_sokoban/*.level

They are R'n'D level files (the pre-2.0 cookie format here), with the
playfield stored as one element byte per cell.  The interesting element
numbers are:

      0  empty floor
      8  obsolete player (mapped to the normal player)
     13  steel wall
     62  invisible steel wall (border filler, not part of the puzzle)
     63  player standing on a sokoban field
     67  sokoban object (box)
     68  sokoban field, empty (goal)
     69  sokoban field, full (box on goal)
     80  player

The converter trims the invisible-wall border, writes human-readable
XSB copies into levels/, and emits src/levels_data.c/.h with two cells
packed into each byte (four bits per cell).

Usage:
    python3 tools/convert_levels.py --rnd /path/to/rocksndiamonds
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
OUT_LEVELS = ROOT / "levels"

LEVEL_COUNT = 50

# Cell codes used by the game.
FLOOR = 0
WALL = 1
GOAL = 2
BOX = 3
BOX_ON_GOAL = 4
PLAYER = 5
PLAYER_ON_GOAL = 6

ELEMENT_TO_CHAR = {
    0: " ",
    8: "@",
    13: "#",
    62: " ",
    63: "+",
    67: "$",
    68: ".",
    69: "*",
    80: "@",
}
for _p in range(1, 9):
    ELEMENT_TO_CHAR[80 + _p - 1] = "@"

CHAR_TO_CODE = {
    " ": FLOOR,
    "#": WALL,
    ".": GOAL,
    "$": BOX,
    "*": BOX_ON_GOAL,
    "@": PLAYER,
    "+": PLAYER_ON_GOAL,
}


def parse_level(path: Path) -> tuple[str, int, int, bytes]:
    data = path.read_bytes()
    if not data.startswith(b"ROCKSNDIAMONDS_LEVEL_FILE_VERSION_"):
        raise ValueError(f"{path}: not an R'n'D level file")

    nl = data.index(b"\n")
    rest = data[nl + 1 :]

    if len(rest) >= 8 and rest[:4] in (b"RND1", b"HEAD"):
        # Newer chunk-based container.  HEAD begins with width/height.
        if rest[:4] == b"RND1":
            pos = 8
        else:
            pos = 0
        head = None
        body = None
        while pos + 8 <= len(rest):
            name = rest[pos : pos + 4]
            size = struct.unpack(">I", rest[pos + 4 : pos + 8])[0]
            chunk = rest[pos + 8 : pos + 8 + size]
            pos += 8 + size
            if name == b"HEAD":
                head = chunk
            elif name == b"BODY":
                body = chunk
            elif name in (b"CONT", b"CNT2", b"CNT3", b"CUS1", b"CUS2",
                          b"CUS3", b"CUS4", b"CUSX", b"INFO", b"CONF",
                          b"ELEM", b"NOTE", b"GRP1", b"GRPX", b"EMPX"):
                continue
        if head is None or body is None:
            raise ValueError(f"{path}: HEAD/BODY chunk missing")
        fieldx, fieldy = head[0], head[1]
        name = head[6 : 6 + 32].split(b"\0")[0].decode("latin-1")
        cells = body[: fieldx * fieldy]
        return name, fieldx, fieldy, cells

    # Pre-2.0 layout: 112-byte header followed directly by the field.
    # Header: w, h, time(2), gems(2), name(32), scores(16),
    #         yamyam(36), 4 bytes, 7 bytes, can_move(4), 7 bytes.
    header_size = 112
    if len(rest) < header_size:
        raise ValueError(f"{path}: truncated header")
    fieldx, fieldy = rest[0], rest[1]
    name = rest[6 : 6 + 32].split(b"\0")[0].decode("latin-1")
    body = rest[header_size : header_size + fieldx * fieldy]
    if len(body) != fieldx * fieldy:
        raise ValueError(f"{path}: truncated field")
    return name, fieldx, fieldy, body


def level_to_rows(name: str, width: int, height: int, cells: bytes) -> list[str]:
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            element = cells[y * width + x]
            try:
                row.append(ELEMENT_TO_CHAR[element])
            except KeyError as exc:
                raise ValueError(
                    f"{name}: unsupported element {element} at {x},{y}"
                ) from exc
        rows.append("".join(row))

    # Invisible-wall cells were mapped to spaces, so trim all-space
    # columns and rows.  The outer steel border always remains because
    # it is '#'.
    while rows and not rows[0].strip():
        rows.pop(0)
    while rows and not rows[-1].strip():
        rows.pop()
    if not rows:
        raise ValueError(f"{name}: empty level")

    left = min(len(row) - len(row.lstrip(" ")) for row in rows)
    right = max(len(row.rstrip(" ")) for row in rows)
    rows = [row[left:right].ljust(right - left) for row in rows]

    # Drop completely empty outer rows/columns that may remain after the
    # invisible-wall border was removed.
    while rows and not rows[0].strip():
        rows.pop(0)
    while rows and not rows[-1].strip():
        rows.pop()
    if rows:
        width = max(len(r.rstrip()) for r in rows)
        rows = [r.ljust(width) for r in rows]
        # Trim all-space columns on the right.
        while width and all(row[width - 1] == " " for row in rows):
            width -= 1
            rows = [row[:width] for row in rows]
    return rows


def validate(name: str, rows: list[str]) -> None:
    players = 0
    boxes = 0
    goals = 0
    for row in rows:
        for ch in row:
            if ch in "@+":
                players += 1
            if ch in "$*":
                boxes += 1
            if ch in ".*+":
                goals += 1
            if ch not in " #.$*@+":
                raise ValueError(f"{name}: bad character {ch!r}")
    if players != 1:
        raise ValueError(f"{name}: expected exactly one player, got {players}")
    if boxes == 0:
        raise ValueError(f"{name}: no boxes")
    if boxes != goals:
        raise ValueError(f"{name}: {boxes} boxes but {goals} goals")


def pack_level(rows: list[str]) -> bytes:
    codes = []
    for row in rows:
        for ch in row:
            codes.append(CHAR_TO_CODE[ch])
    if len(codes) & 1:
        codes.append(FLOOR)
    out = bytearray()
    for i in range(0, len(codes), 2):
        out.append((codes[i] << 4) | codes[i + 1])
    return bytes(out)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--rnd",
        default="rocksndiamonds",
        help="path to a Rocks'n'Diamonds checkout",
    )
    args = parser.parse_args()

    src_dir = Path(args.rnd) / "levels" / "Classic_Games" / "classic_sokoban"
    files = sorted(src_dir.glob("*.level"))
    if len(files) != LEVEL_COUNT:
        raise SystemExit(f"expected {LEVEL_COUNT} levels in {src_dir}, found {len(files)}")

    OUT_LEVELS.mkdir(parents=True, exist_ok=True)
    SRC.mkdir(parents=True, exist_ok=True)

    packed = bytearray()
    offsets = []
    widths = []
    heights = []
    names = []
    total_cells = 0

    for path in files:
        name, width, height, cells = parse_level(path)
        rows = level_to_rows(name, width, height, cells)
        validate(name, rows)
        if len(rows) > 16 or max(len(r) for r in rows) > 20:
            raise SystemExit(f"{name}: level is too large ({len(rows)} rows)")
        data = pack_level(rows)
        offsets.append(len(packed))
        packed += data
        widths.append(max(len(r) for r in rows))
        heights.append(len(rows))
        names.append(name)
        total_cells += sum(len(r.rstrip()) for r in rows)

        xsb_name = f"{path.stem}.xsb"
        (OUT_LEVELS / xsb_name).write_text("\n".join(rows) + "\n", encoding="ascii")
        print(f"{path.name}: {names[-1]!r} {widths[-1]}x{heights[-1]} "
              f"({len(data)} packed bytes)")

    offsets.append(len(packed))

    header = [
        "/* Auto-generated by tools/convert_levels.py - do not edit. */",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"#define LEVEL_COUNT {LEVEL_COUNT}",
        "#define LEVEL_W_MAX 20",
        "#define LEVEL_H_MAX 16",
        "#define LEVEL_CELLS (LEVEL_W_MAX * LEVEL_H_MAX)",
        "",
        "extern const uint8_t level_width[LEVEL_COUNT];",
        "extern const uint8_t level_height[LEVEL_COUNT];",
        "extern const uint16_t level_offset[LEVEL_COUNT + 1];",
        "extern const uint8_t level_packed[];",
        "",
    ]
    (SRC / "levels_data.h").write_text("\n".join(header), encoding="ascii")

    source = [
        "/* Auto-generated by tools/convert_levels.py - do not edit. */",
        '#include "levels_data.h"',
        "",
        "const uint8_t level_width[LEVEL_COUNT] = {",
    ]
    for i in range(0, LEVEL_COUNT, 10):
        source.append("    " + ", ".join(str(v) for v in widths[i:i + 10]) + ",")
    source += ["};", "", "const uint8_t level_height[LEVEL_COUNT] = {"]
    for i in range(0, LEVEL_COUNT, 10):
        source.append("    " + ", ".join(str(v) for v in heights[i:i + 10]) + ",")
    source += ["};", "", "const uint16_t level_offset[LEVEL_COUNT + 1] = {"]
    for i in range(0, len(offsets), 5):
        source.append("    " + ", ".join(str(v) for v in offsets[i:i + 5]) + ",")
    source += ["};", "", "const uint8_t level_packed[] = {"]
    for i in range(0, len(packed), 16):
        source.append("    " + ", ".join(f"0x{b:02X}" for b in packed[i:i + 16]) + ",")
    source += ["};", ""]
    (SRC / "levels_data.c").write_text("\n".join(source), encoding="ascii")

    print()
    print(f"wrote {SRC / 'levels_data.c'} ({len(packed)} bytes)")
    print(f"wrote {SRC / 'levels_data.h'}")
    print(f"wrote {LEVEL_COUNT} XSB files to {OUT_LEVELS}")
    print(f"total puzzle cells: {total_cells}")


if __name__ == "__main__":
    main()
