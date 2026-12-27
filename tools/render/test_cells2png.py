#!/usr/bin/env python3
"""Tests of tools/render/cells2png.py: what a dump may hold, the marks of letters, and letters the font lacks.

It needs Pillow, as the tool does; without it the test is skipped (77), by name. The fonts of the computer are not
asked: the checks use the font that comes with Pillow, and the one about wide letters is left out, with a line that
says so, where no font here has them."""
import os
import sys
import tempfile

try:
    from PIL import ImageFont
except ImportError:
    print("cells2png: skipped, no Pillow here")
    sys.exit(77)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cells2png  # noqa: E402

failures = 0
CW, CH = 12, 24
INK, PAPER = 0xE6E6E6, 0x0A0C14


def expect(condition, what):
    global failures
    if not condition:
        failures += 1
        print("FAILED:", what)


def painter():
    """A painter that draws with Pillow's own font, whatever the computer has."""
    made = cells2png.Painter(CW, CH)
    made.fonts = [ImageFont.load_default(int(CH * 0.74)), None, None, None]
    made.font = made.fonts[0]
    made.fallbacks = []
    made.cache, made.missing = {}, {}
    return made


def picture(lines):
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "frame.cells")
        with open(path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        return cells2png.render(path, CW, CH, painter())


def inked(image, x, rows=range(CH)):
    """How many pixels of cell x (in row 0 of the frame) have the ink's colour, in these pixel rows."""
    ink = cells2png.rgb(INK)
    return sum(image.getpixel((x * CW + dx, dy)) == ink for dy in rows for dx in range(CW))


# A font has a letter, or draws a box for it: the box is not the letter.
p = painter()
expect(p.has(p.font, "A") and p.has(p.font, "g"), "the font has A and g")
expect(not p.has(p.font, "\u65e5") and not p.has(p.font, "\U0010FFFF"), "a letter the font lacks is not taken for one it has")
expect(not p.has(p.font, " "), "a space has nothing to draw")
expect(p.font_for("\u65e5", p.font) is p.font, "with no other font the first one stays")
p.fallbacks = [p.font]
expect(p.font_for("A", p.font) is p.font, "a letter the first font has comes from it")

# The same letter plain, bold, italic and both: four different pictures of it, each with ink.
line = lambda x, scalar, letters=None: f"{x} 0 {scalar} {INK} {PAPER} 1" + ("" if letters is None else f" {letters}")
image = picture([line(0, 65), line(1, 65, 1), line(2, 65, 2), line(3, 65, 3), line(4, 65, 0)])
tiles = [image.crop((x * CW, 0, x * CW + CW, CH)).tobytes() for x in range(5)]
expect(len(set(tiles[:4])) == 4, "plain, bold, italic and bold italic are drawn differently")
expect(tiles[0] == tiles[4], "a seventh number of zero is plain")
expect(inked(image, 1) > inked(image, 0) > 0, "bold has more ink than plain")

# The two lines run through the whole cell, a space too, and are in the ink.
image = picture([line(0, 32), line(1, 32, 4), line(2, 32, 8), line(3, 32, 12), line(4, 65, 4)])
expect(inked(image, 0) == 0, "a plain space has no ink")
under = [y for y in range(CH) if inked(image, 1, [y]) == CW]
struck = [y for y in range(CH) if inked(image, 2, [y]) == CW]
expect(len(under) >= 1 and min(under) > CH * 0.7, f"a line under a space, low in its cell: {under}")
expect(len(struck) >= 1 and CH * 0.35 < min(struck) < CH * 0.65, f"a line through a space, in its middle: {struck}")
expect(sorted(y for y in range(CH) if inked(image, 3, [y]) == CW) == sorted(under + struck), "both lines together")
expect(all(inked(image, 4, [y]) == CW for y in under), "the line runs under a letter too")

# What a dump may hold: five numbers a line, six, seven; a line with fewer is left out; marks beyond the four are not marks.
with tempfile.TemporaryDirectory() as folder:
    path = os.path.join(folder, "frame.cells")
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"0 0 65 {INK} {PAPER}\n1 0 66 {INK} {PAPER} 1\n2 0 67 {INK} {PAPER} 1 5\n3 0 68 {INK} {PAPER} 1 255\n\n7 7\n")
    width, height, cells = cells2png.read_cells(path)
expect((width, height) == (4, 1), f"four cells in one row: {width} x {height}")
expect([cells[(x, 0)][3] for x in range(4)] == [0, 0, 5, 15], "the marks are the seventh number, and only its four bits")
expect(cells[(0, 0)][:3] == (65, INK, PAPER), "the glyph and its two colours are as before")

# A wide letter has two cells. Only where some font here has one.
wide = cells2png.Painter(CW, CH)
if any(wide.has(font, "\u65e5") for font in [wide.font] + wide.fallbacks):
    expect(wide.glyph(0x65E5).size == (CW * 2, CH), "a wide letter is drawn two cells wide")
    expect(wide.glyph(65).size == (CW, CH), "a narrow one in one")
else:
    print("cells2png: no font with wide letters here, that check is left out")

print("cells2png: %s" % ("%d failed" % failures if failures else "all pass"))
sys.exit(1 if failures else 0)
