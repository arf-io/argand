#!/usr/bin/env python3
"""Render Argand cell dumps to PNG, the way a good terminal would show them.

A dump is one cell per line: `x y scalar fg bg [lead [letters]]` with scalar,
fg and bg in decimal (the format `--dump` writes in the gallery, studio and
showcase programs). Braille, block elements and box drawing are drawn
procedurally so that edges meet exactly; every other glyph comes from a
monospace font. `letters` is there only for a cell whose glyph is bold (1),
italic (2), underlined (4) or struck (8), added up: bold and italic letters
come from the font's own bold and italic where it has them, and are thickened
and slanted where it has not.

    cells2png.py frame.cells frame.png [--cell 10x20] [--scale 2]
    cells2png.py a.cells b.cells sheet.png --columns 2 --title "..."
"""
import argparse
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

FONTS = [
    os.path.expanduser('~/Library/Fonts/LigaSFMonoNerdFont-Regular.otf'),
    '/System/Library/Fonts/SFNSMono.ttf',
    '/System/Library/Fonts/Menlo.ttc',
    '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf',
    '/usr/share/fonts/TTF/DejaVuSansMono.ttf',
]
# The bold, italic and bold italic of each font above, as (file, number in a collection); None where there is none.
BOLD, ITALIC, UNDERLINE, STRIKE = 1, 2, 4, 8
VARIANTS = {
    'LigaSFMonoNerdFont-Regular.otf': [('LigaSFMonoNerdFont-Bold.otf', 0), ('LigaSFMonoNerdFont-RegularItalic.otf', 0), ('LigaSFMonoNerdFont-BoldItalic.otf', 0)],
    'SFNSMono.ttf': [None, ('SFNSMonoItalic.ttf', 0), None],
    'Menlo.ttc': [('Menlo.ttc', 1), ('Menlo.ttc', 2), ('Menlo.ttc', 3)],
    'DejaVuSansMono.ttf': [('DejaVuSansMono-Bold.ttf', 0), ('DejaVuSansMono-Oblique.ttf', 0), ('DejaVuSansMono-BoldOblique.ttf', 0)],
}
# For a letter the font above lacks, asked in this order: symbols, then the wide scripts.
FALLBACKS = [
    '/System/Library/Fonts/Apple Symbols.ttf',
    '/Library/Fonts/Arial Unicode.ttf',
    '/System/Library/Fonts/Supplemental/Arial Unicode.ttf',
    '/System/Library/Fonts/Hiragino Sans GB.ttc',
    '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',
    '/usr/share/fonts/TTF/DejaVuSans.ttf',
    '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',
    '/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc',
    '/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc',
]


def load(paths, size):
    for path in paths:
        if os.path.exists(path):
            try:
                return ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)
            except OSError:
                continue
    return None


def load_all(paths, size):
    """Every font of the list that is there, in its order."""
    fonts = []
    for path in paths:
        if os.path.exists(path):
            try:
                fonts.append(ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC))
            except OSError:
                continue
    return fonts


def load_variants(paths, size):
    """The first font there is, and its bold, italic and bold italic: [regular, bold, italic, both], None for a missing one."""
    for path in paths:
        if not os.path.exists(path):
            continue
        try:
            fonts = [ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)]
        except OSError:
            continue
        for variant in VARIANTS.get(os.path.basename(path), [None, None, None]):
            font = None
            if variant:
                try:
                    font = ImageFont.truetype(os.path.join(os.path.dirname(path), variant[0]), size, index=variant[1],
                                              layout_engine=ImageFont.Layout.BASIC)
                except OSError:
                    font = None
            fonts.append(font)
        return fonts
    return None


def read_cells(path):
    cells = {}
    width = height = 0
    with open(path, encoding='utf-8') as handle:
        for line in handle:
            parts = line.split()
            if len(parts) < 5:
                continue
            x, y = int(parts[0]), int(parts[1])
            scalar = int(parts[2])
            fg = int(parts[3]) & 0xFFFFFF
            bg = int(parts[4]) & 0xFFFFFF
            letters = int(parts[6]) & 15 if len(parts) > 6 else 0
            cells[(x, y)] = (scalar, fg, bg, letters)
            width = max(width, x + 1)
            height = max(height, y + 1)
    return width, height, cells


def rgb(value):
    return (value >> 16 & 255, value >> 8 & 255, value & 255)


class Painter:
    def __init__(self, cw, ch):
        self.cw, self.ch = cw, ch
        size = int(ch * 0.74)
        self.fonts = load_variants(FONTS, size) or [ImageFont.load_default(), None, None, None]
        self.font = self.fonts[0]
        self.fallbacks = load_all(FALLBACKS, size)
        self.missing = {}
        self.cache = {}
        self.ascent = int(ch * 0.76)

    def has(self, font, ch):
        """Whether the font has the letter itself. For one it lacks a font draws a box, which is not the letter."""
        try:
            mask = font.getmask(ch)
            if mask.getbbox() is None:
                return False
            if id(font) not in self.missing:
                box = font.getmask('\U0010FFFF')         # a place no font has a letter for
                self.missing[id(font)] = (box.size, bytes(box))
            return (mask.size, bytes(mask)) != self.missing[id(font)]
        except Exception:
            return False

    def font_for(self, text, first):
        """The first of these that has the letter: the font asked for, then the others. The font asked for when none has."""
        if self.has(first, text):
            return first
        for font in self.fallbacks:
            if self.has(font, text):
                return font
        return first

    def glyph(self, scalar, letters=0):
        """An L-mode coverage tile for one cell (two cells wide when needed). Bold and italic change a letter; the two
        lines are drawn by render, so that they also run under a space."""
        weight = letters & (BOLD | ITALIC)
        if (scalar, weight) in self.cache:
            return self.cache[(scalar, weight)]
        cw, ch = self.cw, self.ch
        tile = Image.new('L', (cw, ch), 0)
        draw = ImageDraw.Draw(tile)
        if 0x2800 <= scalar <= 0x28FF:
            bits = scalar - 0x2800
            order = [(0, 0), (0, 1), (0, 2), (1, 0), (1, 1), (1, 2), (0, 3), (1, 3)]
            r = max(1.0, min(cw / 2, ch / 4) * 0.30)
            for index, (dx, dy) in enumerate(order):
                if bits >> index & 1:
                    cx = (dx + 0.5) * cw / 2
                    cy = (dy + 0.5) * ch / 4
                    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
        elif 0x2580 <= scalar <= 0x259F:
            self.block(draw, scalar)
        elif 0x1FB00 <= scalar <= 0x1FB3B:
            self.sextant(draw, scalar)
        elif self.shape(tile, scalar):
            pass
        else:
            text = chr(scalar)
            font = self.font
            own = self.fonts[weight] if weight else None      # the font's own bold or italic, when it has the letter
            if own is not None and self.has(own, text):
                font, made = own, 0
            else:
                made = weight                                  # to be thickened and slanted here
                font = self.font_for(text, font)
            box = font.getbbox(text)
            advance = box[2] - box[0] if box else cw
            if advance > cw * 1.2:
                # A wide letter has two cells: the one after it in the dump is a space that is not drawn.
                tile = Image.new('L', (cw * 2, ch), 0)
                draw = ImageDraw.Draw(tile)
                x = max(0, (cw * 2 - font.getlength(text)) / 2)
            else:
                x = (cw - font.getlength(text)) / 2
            draw.text((x, self.ascent), text, font=font, fill=255, anchor='ls')
            if made & BOLD:
                draw.text((x + max(1, cw // 10), self.ascent), text, font=font, fill=255, anchor='ls')
            if made & ITALIC:
                lean = 0.2                                      # the top goes right, the foot of the letter stays
                tile = tile.transform(tile.size, Image.AFFINE, (1, lean, -lean * self.ascent, 0, 1, 0), Image.BILINEAR)
        self.cache[(scalar, weight)] = tile
        return tile

    def block(self, draw, scalar):
        cw, ch = self.cw, self.ch
        if scalar == 0x2580:
            draw.rectangle([0, 0, cw, ch // 2 - 1], fill=255)
        elif 0x2581 <= scalar <= 0x2588:
            n = scalar - 0x2580
            draw.rectangle([0, ch - round(ch * n / 8), cw, ch], fill=255)
        elif 0x2589 <= scalar <= 0x258F:
            n = 0x2590 - scalar
            draw.rectangle([0, 0, round(cw * n / 8) - 1, ch], fill=255)
        elif scalar == 0x2590:
            draw.rectangle([cw // 2, 0, cw, ch], fill=255)
        elif 0x2591 <= scalar <= 0x2593:
            draw.rectangle([0, 0, cw, ch], fill=(64, 128, 191)[scalar - 0x2591])
        elif scalar == 0x2594:
            draw.rectangle([0, 0, cw, max(1, ch // 8) - 1], fill=255)
        elif scalar == 0x2595:
            draw.rectangle([cw - max(1, cw // 8), 0, cw, ch], fill=255)
        else:
            quads = {0x2596: 4, 0x2597: 8, 0x2598: 1, 0x2599: 13, 0x259A: 9, 0x259B: 7,
                     0x259C: 11, 0x259D: 2, 0x259E: 6, 0x259F: 14}[scalar]
            hw, hh = cw // 2, ch // 2
            if quads & 1:
                draw.rectangle([0, 0, hw - 1, hh - 1], fill=255)
            if quads & 2:
                draw.rectangle([hw, 0, cw, hh - 1], fill=255)
            if quads & 4:
                draw.rectangle([0, hh, hw - 1, ch], fill=255)
            if quads & 8:
                draw.rectangle([hw, hh, cw, ch], fill=255)

    def sextant(self, draw, scalar):
        index = scalar - 0x1FB00
        bits = index + 1
        if bits >= 21:
            bits += 1
        if bits >= 42:
            bits += 1
        cw, ch = self.cw, self.ch
        for bit in range(6):
            if bits >> bit & 1:
                x0 = (bit % 2) * cw // 2
                y0 = (bit // 2) * ch // 3
                draw.rectangle([x0, y0, x0 + cw // 2 - 1 + (bit % 2), y0 + ch // 3 - 1 + (bit // 2 == 2)], fill=255)


    def shape(self, tile, scalar):
        """Octants and wedges, from the same tables as the painters; False for any other scalar."""
        octants, wedges = outlines()
        cw, ch = self.cw, self.ch
        draw = ImageDraw.Draw(tile)
        if scalar in octants:
            for bit in range(8):
                if octants[scalar] >> bit & 1:
                    x, y = bit % 2, bit // 2
                    draw.rectangle([round(cw * x / 2), round(ch * y / 4), round(cw * (x + 1) / 2) - 1, round(ch * (y + 1) / 4) - 1], fill=255)
            return True
        if scalar not in wedges:
            return False
        big = Image.new('L', (cw * 8, ch * 8), 0)
        ImageDraw.Draw(big).polygon([(round(cw * x / 6) * 8, round(ch * y / 6) * 8) for x, y in wedges[scalar]], fill=255)
        tile.paste(big.resize((cw, ch), Image.BOX))
        return True


OUTLINES = None


def outlines():
    """The octants' parts and the wedges' corners, read from the page's table (tools/glyphs/geometry.py writes it)."""
    global OUTLINES
    if OUTLINES is None:
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'gallery', 'web', 'glyph-geometry.mjs')
        with open(path, encoding='utf-8') as source:
            parts, _, shapes = source.read().partition('export const WEDGES')
        octants = {int(s, 16): int(v) for s, v in re.findall(r'\[(0x[0-9a-f]+), (\d+)\]', parts)}
        wedges = {}
        for s, numbers in re.findall(r'\[(0x[0-9a-f]+), \[([\d, ]+)\]\]', shapes):
            at = [int(v) for v in numbers.split(',')]
            wedges[int(s, 16)] = list(zip(at[::2], at[1::2]))
        OUTLINES = octants, wedges
    return OUTLINES


def render(path, cw, ch, painter=None, default_bg=0x0B0E14):
    width, height, cells = read_cells(path)
    painter = painter or Painter(cw, ch)
    image = Image.new('RGB', (width * cw, height * ch), rgb(default_bg))
    draw = ImageDraw.Draw(image)
    for (x, y), (scalar, fg, bg, letters) in cells.items():
        draw.rectangle([x * cw, y * ch, x * cw + cw - 1, y * ch + ch - 1], fill=rgb(bg))
    thick = max(1, ch // 16)
    for (x, y), (scalar, fg, bg, letters) in sorted(cells.items()):
        if scalar not in (0, 0x20):
            tile = painter.glyph(scalar, letters)
            image.paste(Image.new('RGB', tile.size, rgb(fg)), (x * cw, y * ch), tile)
        # The lines run through the whole cell, a space too, in the colour of the letters.
        for mark, top in ((UNDERLINE, painter.ascent + max(1, ch // 10)), (STRIKE, int(ch * 0.52))):
            if letters & mark:
                draw.rectangle([x * cw, y * ch + top, x * cw + cw - 1, y * ch + top + thick - 1], fill=rgb(fg))
    return image


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('inputs', nargs='+')
    parser.add_argument('output')
    parser.add_argument('--cell', default='9x19')
    parser.add_argument('--columns', type=int, default=1)
    parser.add_argument('--gap', type=int, default=12)
    parser.add_argument('--scale', type=float, default=1.0)
    args = parser.parse_args()
    cw, ch = (int(v) for v in args.cell.split('x'))
    painter = Painter(cw, ch)
    images = [render(path, cw, ch, painter) for path in args.inputs]
    columns = max(1, min(args.columns, len(images)))
    rows = (len(images) + columns - 1) // columns
    widths = [max(im.width for im in images[c::columns]) for c in range(columns)]
    heights = [max(im.height for im in images[r * columns:(r + 1) * columns]) for r in range(rows)]
    sheet = Image.new('RGB', (sum(widths) + args.gap * (columns - 1), sum(heights) + args.gap * (rows - 1)),
                      (5, 6, 10))
    for index, im in enumerate(images):
        c, r = index % columns, index // columns
        sheet.paste(im, (sum(widths[:c]) + args.gap * c, sum(heights[:r]) + args.gap * r))
    if args.scale != 1.0:
        sheet = sheet.resize((int(sheet.width * args.scale), int(sheet.height * args.scale)), Image.LANCZOS)
    sheet.save(args.output)
    print(args.output, sheet.size)


if __name__ == '__main__':
    sys.exit(main())
