#!/usr/bin/env -S python3 -B

"""Convert glyphs 0x20-0x7E of a monospaced BDF font into a C source file defining a `font_t` (see core/graphics/font.h)."""

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

FIRST_CHAR = 0x20
LAST_CHAR = 0x7E

LINE_BYTES = 16


class BdfError(Exception):
    pass


@dataclass
class Glyph:
    encoding: int
    advance: int | None = None
    bbx: tuple[int, int, int, int] | None = None
    rows: list[str] = field(default_factory=list)


@dataclass
class Font:
    width: int
    height: int
    offset_x: int
    offset_y: int
    properties: dict[str, str]
    comments: list[str]
    glyphs: dict[int, Glyph]


def unquote(value: str) -> str:
    return (
        value[1:-1].replace('""', '"')
        if len(value) >= 2 and value[0] == value[-1] == '"'
        else value
    )


def parse_bdf(text: str) -> Font:
    bounding_box: list[int] | None = None
    properties: dict[str, str] = {}
    comments: list[str] = []
    glyphs: dict[int, Glyph] = {}

    glyph: Glyph | None = None
    in_properties = False
    in_bitmap = False
    for number, line in enumerate(text.splitlines(), 1):
        keyword, _, rest = line.strip().partition(" ")
        rest = rest.strip()
        try:
            if in_bitmap:
                if keyword == "ENDCHAR":
                    in_bitmap = False
                else:
                    assert glyph is not None
                    glyph.rows.append(keyword)
                    continue

            if keyword == "COMMENT":
                comments.append(rest)
            elif keyword == "FONTBOUNDINGBOX":
                bounding_box = [int(value) for value in rest.split()]
            elif keyword == "STARTPROPERTIES":
                in_properties = True
            elif keyword == "ENDPROPERTIES":
                in_properties = False
            elif in_properties:
                properties[keyword] = unquote(rest)
            elif keyword == "STARTCHAR":
                glyph = Glyph(encoding=-1)
            elif glyph is not None and keyword == "ENCODING":
                glyph.encoding = int(rest.split()[0])
            elif glyph is not None and keyword == "DWIDTH":
                glyph.advance = int(rest.split()[0])
            elif glyph is not None and keyword == "BBX":
                width, height, offset_x, offset_y = (
                    int(value) for value in rest.split()
                )
                glyph.bbx = (width, height, offset_x, offset_y)
            elif glyph is not None and keyword == "BITMAP":
                in_bitmap = True
            elif glyph is not None and keyword == "ENDCHAR":
                if glyph.encoding >= 0:
                    glyphs[glyph.encoding] = glyph
                glyph = None
        except ValueError as error:
            raise BdfError(f"line {number}: {error}") from error

    if bounding_box is None or len(bounding_box) != 4:
        raise BdfError("missing or malformed FONTBOUNDINGBOX")
    width, height, offset_x, offset_y = bounding_box
    if width <= 0 or height <= 0:
        raise BdfError(f"invalid FONTBOUNDINGBOX {width}x{height}")
    return Font(width, height, offset_x, offset_y, properties, comments, glyphs)


def render_glyph(font: Font, glyph: Glyph) -> bytes:
    """Place the glyph bitmap in the font bounding box and pack it into rows of whole bytes, MSB first."""
    if glyph.bbx is None:
        raise BdfError(f"glyph 0x{glyph.encoding:02X} has no BBX")
    if glyph.advance is not None and glyph.advance != font.width:
        raise BdfError(
            f"glyph 0x{glyph.encoding:02X} advances {glyph.advance} pixels, the font is {font.width} wide (only monospaced fonts are supported)"
        )

    width, height, offset_x, offset_y = glyph.bbx
    if len(glyph.rows) != height:
        raise BdfError(
            f"glyph 0x{glyph.encoding:02X} has {len(glyph.rows)} bitmap rows, BBX says {height}"
        )

    shift_x = offset_x - font.offset_x
    shift_y = (font.offset_y + font.height) - (offset_y + height)

    cell = [[False] * font.width for _ in range(font.height)]
    for y, row in enumerate(glyph.rows):
        if not re.fullmatch(r"[0-9A-Fa-f]+", row) or len(row) * 4 < width:
            raise BdfError(
                f"glyph 0x{glyph.encoding:02X} has a malformed bitmap row {row!r}"
            )
        bits = int(row, 16)
        row_bits = len(row) * 4
        for x in range(width):
            if not (bits >> (row_bits - 1 - x)) & 1:
                continue
            cell_x, cell_y = x + shift_x, y + shift_y
            if not (0 <= cell_x < font.width and 0 <= cell_y < font.height):
                raise BdfError(
                    f"glyph 0x{glyph.encoding:02X} has pixels outside the font bounding box"
                )
            cell[cell_y][cell_x] = True

    row_size = (font.width + 7) // 8
    data = bytearray()
    for cell_row in cell:
        value = 0
        for x, set_pixel in enumerate(cell_row):
            if set_pixel:
                value |= 1 << (row_size * 8 - 1 - x)
        data += value.to_bytes(row_size, "big")
    return bytes(data)


def glyph_comment(code: int) -> str:
    if code == 0x20:
        return "space"
    if code == 0x5C:
        return "backslash"
    return chr(code)


def generate_c(font: Font, symbol: str, source_name: str) -> str:
    missing = [
        code for code in range(FIRST_CHAR, LAST_CHAR + 1) if code not in font.glyphs
    ]
    if missing:
        raise BdfError(
            "missing glyphs " + ", ".join(f"0x{code:02X}" for code in missing)
        )

    row_size = (font.width + 7) // 8
    glyph_size = font.height * row_size
    line_bytes = max(LINE_BYTES - LINE_BYTES % row_size, row_size)

    name = " ".join(
        part
        for part in (
            font.properties.get("FAMILY_NAME", Path(source_name).stem),
            f"{font.width}x{font.height}",
            font.properties.get("FONT_VERSION"),
        )
        if part
    )
    copyright_line = next(
        (
            re.sub(r"^[\s*]*", "", comment)
            for comment in font.comments
            if "Copyright" in comment
        ),
        None,
    )
    spdx = next(
        (
            comment.split("SPDX-License-Identifier:", 1)[1].strip()
            for comment in font.comments
            if "SPDX-License-Identifier:" in comment
        ),
        None,
    )

    out = [
        f"// Glyphs 0x{FIRST_CHAR:02X}-0x{LAST_CHAR:02X} of {name}, generated from {source_name} by scripts/bdf2c.py."
    ]
    if copyright_line:
        out.append(f"// {copyright_line}. See THIRD_PARTY_NOTICES.md.")
    if spdx:
        out.append(f"// SPDX-License-Identifier: {spdx}")
    out += [
        "",
        '#include "graphics/font.h"',
        "",
        "#include <stdint.h>",
        "",
        "// clang-format off",
        f"static const uint8_t g_glyphs[FONT_GLYPH_COUNT][{font.height} * {row_size}] = {{",
    ]

    for code in range(FIRST_CHAR, LAST_CHAR + 1):
        data = render_glyph(font, font.glyphs[code])
        designator = f"[0x{code:02X} - FONT_FIRST_CHAR]"
        if glyph_size <= LINE_BYTES:
            out.append(
                f"    {designator} = {{{', '.join(f'0x{byte:02X}' for byte in data)}}}, // {glyph_comment(code)}"
            )
            continue

        out.append(f"    {designator} = {{ // {glyph_comment(code)}")
        for start in range(0, glyph_size, line_bytes):
            out.append(
                "        "
                + ", ".join(
                    f"0x{byte:02X}" for byte in data[start : start + line_bytes]
                )
                + ","
            )
        out.append("    },")

    out += [
        "};",
        "// clang-format on",
        "",
        f"const font_t {symbol} = {{.width = {font.width}, .height = {font.height}, .glyphs = &g_glyphs[0][0]}};",
        "",
    ]
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="BDF font to convert")
    parser.add_argument("output", type=Path, help="C source file to write")
    parser.add_argument(
        "--symbol", help="name of the generated font_t (default: g_font_<input name>)"
    )
    args = parser.parse_args()

    symbol = args.symbol or "g_font_" + re.sub(r"\W", "_", args.input.stem)
    try:
        font = parse_bdf(args.input.read_text(encoding="latin-1"))
        source = generate_c(font, symbol, args.input.name)
    except (OSError, BdfError) as error:
        print(f"error: {args.input}: {error}", file=sys.stderr)
        return 1

    args.output.write_text(source, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
