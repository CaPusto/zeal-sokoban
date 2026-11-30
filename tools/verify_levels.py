#!/usr/bin/env python3
"""Verify the packed level table against the human-readable XSB files."""
from __future__ import annotations

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src" / "levels_data.c"
LEVELS = ROOT / "levels"
CHARS = " #.$*@+"


def array(name: str) -> list[int]:
    text = SRC.read_text(encoding="ascii")
    match = re.search(
        rf"const [^\n]* {name}\[[^\]]*\] = \{{(.*?)\}};", text, re.S
    )
    if not match:
        raise SystemExit(f"array {name} not found")
    return [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|\d+", match.group(1))]


def main() -> None:
    widths = array("level_width")
    heights = array("level_height")
    offsets = array("level_offset")
    packed = array("level_packed")
    errors = 0

    for level in range(50):
        rows = [line.rstrip("\n") for line in
                open(LEVELS / f"{level + 1:03d}.xsb", encoding="ascii")
                if line.strip("\n")]
        width = max(len(row) for row in rows)
        rows = [row.ljust(width) for row in rows]
        if width != widths[level] or len(rows) != heights[level]:
            print(f"level {level + 1}: size mismatch")
            errors += 1
            continue
        offset = offsets[level]
        for y, row in enumerate(rows):
            for x, ch in enumerate(row):
                cell = y * width + x
                byte = packed[offset + (cell >> 1)]
                code = (byte & 0x0F) if (cell & 1) else (byte >> 4)
                if CHARS[code] != ch:
                    print(f"level {level + 1}: mismatch at {x},{y}")
                    errors += 1
                    break
    if errors:
        raise SystemExit(1)
    print(f"OK: 50 levels, {len(packed)} packed bytes, max "
          f"{max(widths)}x{max(heights)}")


if __name__ == "__main__":
    main()
