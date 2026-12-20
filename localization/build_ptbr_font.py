"""Build the Plain Sans PT-BR font from the port's embedded typeface.

Run with the two translated CUE files as arguments. Reads the discs' layout
and advances, and writes an atlas with new glyph artwork.
"""
from io import BytesIO
from math import ceil
from pathlib import Path
import argparse
import re
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "localization"))
from petext import font, patchimport  # noqa: E402
from petext.disc import Game  # noqa: E402


BASE = "0123456789+-=*% ABCDEFGHIJKLMNOPQRSTUVWXYZ&!?\"'.abcdefghijklmnopqrstuvwxyz:,/"
# Accents checked against their use in the translated text. Slots in the
# yellow range replace specific letters. 0x87 is a music marker from the disc.
WHITE_EXTENDED = "ÁÉÓáàâéíóúçêãôõÚ"
YELLOW = dict(enumerate("ABCDEúGHIJKLMNOPçRSTóVWôãê" "abcdefghi.klmnop", 0x5D))
YELLOW.update(dict(enumerate("rstuvwxyz:áõàâéí", 0x88)))

CELL, COLUMNS, CODES = 12, 21, 155
EXPECTED_PAGE_HASH = 0xF516A1D006FE584F
SCALE = 4


def load_layout(path):
    game = Game(path)
    try:
        _, _, _, pixels = font.page(game, font.PAGE0_ENTRY)
        fingerprint = 14695981039346656037
        for low, high in zip(pixels[::2], pixels[1::2]):
            fingerprint = (fingerprint ^ (low | high << 4)) * 1099511628211 % 2**64
        if fingerprint != EXPECTED_PAGE_HASH:
            raise ValueError(f"{path} has a different dialogue font layout")
        exe = game.disc.file(game.exe_name)
        start = patchimport.WIDTHS_AT + 1
        return exe[start:start + CODES], patchimport.menu_metrics(game)[:CODES]
    finally:
        game.disc.f.close()


def draw_letter(face, character, left, right, colour):
    x0, y0, x1, y1 = face.getbbox(character, anchor="ls")
    hi = Image.new("L", (x1 - x0, y1 - y0))
    ImageDraw.Draw(hi).text((-x0, -y0), character, font=face, anchor="ls", fill=255)
    bounds = hi.getbbox()
    if not bounds:
        raise ValueError(f"{character!r} has no strokes")
    y0 += bounds[1]
    hi = hi.crop(bounds)
    width = min(right - left - 1, ceil(hi.width / SCALE))
    height = min(CELL - 1, ceil(hi.height / SCALE))
    if width < 1 or height < 1:
        raise ValueError(f"{character!r} has no room in its original cell")
    ink = hi.resize((width, height), Image.Resampling.LANCZOS)
    ink = ink.point(lambda value: 255 if value >= 96 else 0)
    if not ink.getbbox():
        raise ValueError(f"{character!r} became empty")
    row = max(0, min(CELL - height - 1, 9 + y0 // SCALE))
    cell = Image.new("RGBA", (CELL, CELL))
    cell.paste((8, 8, 8, 255), (left + 1, row + 1, left + width + 1, row + height + 1), ink)
    cell.paste(colour, (left, row, left + width, row + height), ink)
    return cell


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("discs", type=Path, nargs="+")
    parser.add_argument("--output", type=Path, default=ROOT / "mods/fonts/Plain_Sans_PT-BR.png")
    args = parser.parse_args()
    advances, metrics = load_layout(args.discs[0])
    for path in args.discs[1:]:
        if load_layout(path) != (advances, metrics):
            raise ValueError(f"{path} has different text metrics")
    ttf = (ROOT / "src/main/boot/fonts/ibm_plex_sans.ttf.inc").read_text(encoding="ascii")
    data = bytes(int(byte, 16) for byte in re.findall(r"0x([0-9a-fA-F]{2})", ttf))
    face = ImageFont.truetype(BytesIO(data), 11 * SCALE)
    atlas = Image.new("RGBA", (COLUMNS * CELL, ceil(CODES / COLUMNS) * CELL))
    letters = {**dict(enumerate(BASE)), **dict(enumerate(WHITE_EXTENDED, 0x4D)), **YELLOW}
    for code, character in letters.items():
        if character == " ":
            continue
        metric = metrics[code]
        left = metric & 15
        right = min(CELL, advances[code], left + (metric >> 4) if metric >> 4 else CELL)
        colour = (255, 255, 0, 255) if code in YELLOW else (255, 255, 255, 255)
        glyph = draw_letter(face, character, left, right, colour)
        atlas.paste(glyph, (code % COLUMNS * CELL, code // COLUMNS * CELL))
    # Layout marker after the last usable glyph, outside the game cells.
    atlas.putpixel((atlas.width - 1, atlas.height - 1), (80, 84, 66, 255))
    atlas.save(args.output)


if __name__ == "__main__":
    main()
