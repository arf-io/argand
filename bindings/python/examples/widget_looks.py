"""Stock widgets dressed by options, from the Python binding, and a model view.

A Python port of a subset of examples/widget-sheet (progress, the hued rule, segment digits, a donut) and of
examples/model-view (an OBJ string drawn by one stock component). Only stock components are mounted. The
look comes from their skins and options: glyph patterns, a paint hook for the rule's travelling hue, a
segment ink callback and chart options. Run it with the installed wheel:

    python widget_looks.py                        # the widgets and the model, stacked
    python widget_looks.py rule default           # one widget; kinds: text box rule progress digits donut
    python widget_looks.py progress active --dump out.tsv
    python widget_looks.py model --obj cube.obj --dump out.tsv

Each state matches the C widget sheet: an 80 x 24 screen with background 0x101319 and the widget at column 8,
row 5; default states use the 0.3-alpha fill at time zero, active states the 0.7-alpha fill and the active
value at 650 ms. `--dump PATH` writes `x y scalar foreground background` per cell exactly as the C examples
do, so the output can be compared with `widget_sheet KIND STATE --dump PATH` and
`model_view FILE.obj --dump PATH`.
"""

import argparse
import sys
from dataclasses import replace

from argand import Tree
from argand.canvas import CellRule, LineRule, SampleAverage, SampleOptions, SamplingMode
from argand.color import GamutPolicy, Quantize, RgbaConversion, oklch
from argand.controls import PanelOptions, ProgressOptions, RuleOptions
from argand.mix import rgba_mix
from argand.numeric import Math, MathSource
from argand.paint import PaintHook
from argand.plot import (DigitsFace, DigitsInk, DigitsOptions, PlotDatum, PlotGround, PlotGroundKind, PlotInk,
                           PlotKind, PlotOptions, PlotReveal, PlotRevealStyle)
from argand.raw import lib
from argand.skin import GlyphPattern, GlyphRamp, RampKind
from argand.spatial import Light, Mesh, ModelDraw, ModelViewOptions

SCREEN = (80, 24)
ORIGIN = (8, 5)
BACKGROUND = 0x101319
INK = (0x71, 0xC2, 0xBC, 255)
GEOMETRY = {"text": (60, 3), "box": (60, 10), "rule": (60, 3), "progress": (60, 10), "digits": (30, 10),
            "donut": (28, 12), "braille-progress": (60, 3)}

# The example's OKLCH to bytes: the table cosine, 16 chroma bisection steps and the byte nearest in linear light.
TABLE_OKLCH = RgbaConversion(GamutPolicy.REDUCE_CHROMA, Quantize.LINEAR, 16, Math(MathSource.TABLE))

DRAWS = {"faces": ModelDraw.FACES, "wire": ModelDraw.WIRE, "both": ModelDraw.FACES_AND_WIRE,
         "points": ModelDraw.POINTS}
CUBE = ("v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n"
        "v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n"
        "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n")


def rgb(value):
    return (value >> 16 & 255, value >> 8 & 255, value & 255, 255)


def table_oklch(lightness, chroma, hue):
    return oklch(lightness, chroma, float(hue), conversion=TABLE_OKLCH)


def brighten(ink, toward, amount):
    """Blend toward a highlight the way the example's meters brighten with value."""
    return tuple(int(a + (b - a) * amount + .5) for a, b in zip(ink[:3], toward[:3])) + (255,)


class Sheet:
    """The widget's colors and state, as the C sheet keeps them."""

    def __init__(self, active):
        self.active = active
        self.selected = active
        self.now = 650_000 if active else 0
        self.fill = rgba_mix(rgb(BACKGROUND), rgb(0x304844 if self.selected else 0x142029), .7 if active else .3)
        self.ink = INK
        self.reveal = PlotReveal(easing=lib.ARGAND_SMOOTH)

    def plot(self, kind, data):
        """The charts draw on the sample grid over a fixed unit range, with both ends of each axis on a
        sample, and average mixed dots as integers. Each lit cell starts from the cell beneath; cell sampling
        draws a lit cell as a full block of its ink."""
        options = dict(
            kind=kind, data=tuple(data), sampling=SamplingMode.BRAILLE, average=SampleAverage.SRGB,
            foreground=self.ink, background=self.fill, domain=((0, 1), (0, 1)), sample_centers=True,
            ground=PlotGround(PlotGroundKind.BENEATH, 0.0), cell_rule=CellRule.BLOCK, reveal=self.reveal,
            line_rule=LineRule.BRESENHAM)
        if kind == PlotKind.BARS:
            options.update(sample_colors=True, bar_fill=1, bar_gap=2, bar_snap=True,
                           reveal=PlotReveal(easing=lib.ARGAND_SMOOTH, style=PlotRevealStyle.GROW),
                           ink=PlotInk(color=self.bar_ink))
        elif kind in (PlotKind.PIE, PlotKind.DONUT):
            # Slices start at three o'clock, half a sample inside the fitted circle.
            options.update(sample_colors=True, start_degrees=90, visible_degrees=0, rim_inset=.5,
                           hole_ratio=.6164414002968976)
        return PlotOptions(**options)

    def bar_ink(self, at, color):
        """The bars brighten with their level as drawn, so a growing bar brightens as it rises."""
        return brighten(self.ink, rgb(0xE3E1CB), at.point[1] * .3)


def mount_region(tree, parent, columns, rows):
    """A fixed-size region at the parent's upper left, for a one-row meter inside a larger rectangle."""
    return tree.mount_box(parent=parent, kind=lib.ARGAND_BOX_LAYOUT_STACK,
                          fallback=((columns, columns), (rows, rows), False, False))


def build(tree, sheet, kind, slot, columns):
    """Mount one widget kind inside the slot."""
    active = sheet.active
    if kind == "text":
        tree.mount_label("Text active" if active else "Text", parent=slot, foreground=sheet.ink,
                         background=sheet.fill)
    elif kind == "box":
        pass                                        # The slot panel is the box.
    elif kind == "rule":
        # The rule inks each cell with an OKLCH hue that advances along the rule and with time.
        def hue(cell):
            cell.foreground = table_oklch(.70, .065, (cell.lead[0] * 7 + cell.now // 20000) % 360)

        rule = tree.mount_rule(RuleOptions(color=(sheet.ink, sheet.fill), pattern=GlyphPattern.of("─·_‾-━", 150000)),
                               parent=slot)
        tree.set_paint_hook(rule, PaintHook(glyph=hue, repaint_us=20000))
    elif kind == "progress":
        # The progress meter is a chart: one bar across the top row of the box, extending from the left.
        value = .8 if active else .35
        datum = PlotDatum(0, value, brighten(sheet.ink, rgb(0xE4E8BF), value * .3))
        row = mount_region(tree, slot, columns, 1)
        tree.mount_plot(replace(sheet.plot(PlotKind.BARS, [datum]), bar_horizontal=True, bar_gap=0, ink=PlotInk()),
                        parent=row)
    elif kind == "braille-progress":
        # The stock progress bar with a braille coverage ramp.
        tree.mount_progress(ProgressOptions(value=20 if not active else 52, maximum=64,
                                            filled=(sheet.ink, sheet.fill),
                                            remaining=((41, 66, 70, 255), sheet.fill),
                                            ramp=GlyphRamp.stock(RampKind.BRAILLE_RIGHT)), parent=slot)
    elif kind == "digits":
        # Two seven-segment digits that fill the box, each segment its own hue.
        def segment_hue(at, color):
            return table_oklch(.78, .11, (at.segment * 47 + at.slot * 90 + at.now // 20000) % 360)

        tree.mount_digits(DigitsOptions(
            value=92 if active else 67, foreground=sheet.ink, background=sheet.fill, face=DigitsFace.SEGMENTS,
            minimum_digits=2, sampling=SamplingMode.BRAILLE, average=SampleAverage.SRGB,
            ink=DigitsInk(color=segment_hue, repaint_us=20000), reveal=sheet.reveal,
            ground=PlotGround(PlotGroundKind.BENEATH, 0.0), cell_rule=CellRule.BLOCK), parent=slot)
    elif kind == "donut":
        # Slice hues step around OKLCH. The active state reverses the weights.
        weights = (3, 5, 2, 4)
        data = [PlotDatum(i, weights[3 - i if active else i], table_oklch(.72, .09, (i * 79 + 180) % 360))
                for i in range(4)]
        tree.mount_plot(sheet.plot(PlotKind.DONUT, data), parent=slot)
    else:
        raise ValueError(f"unknown kind {kind}")


def mount_sheet(tree, sheet, kind, origin, parent=None):
    """The fixed-size slot panel at the widget's place, with the widget mounted inside."""
    columns, rows = GEOMETRY[kind]
    place = tree.mount_box(parent=parent, kind=lib.ARGAND_BOX_LAYOUT_STACK,
                           padding=(origin[0], origin[1], 0, 0), fallback=((columns, columns), (rows, rows), False, False))
    slot = tree.mount_panel(PanelOptions(fill=sheet.fill), parent=place)
    build(tree, sheet, kind, slot, columns)


def scalar(glyph):
    """The Unicode scalar the C dump writes: one to three bytes decode, anything longer is U+FFFD."""
    encoded = glyph.encode("utf-8")
    return ord(glyph) if 0 < len(encoded) <= 3 and len(glyph) == 1 else (32 if not encoded else 0xFFFD)


def dump(frame, path):
    columns, rows = frame.size
    with open(path, "w") as out:
        for y in range(rows):
            for x in range(columns):
                cell = frame.cell((x, y))
                fg, bg = cell.foreground, cell.background
                out.write(f"{x}\t{y}\t{scalar(cell.glyph)}\t{fg[0] << 16 | fg[1] << 8 | fg[2]}\t"
                          f"{bg[0] << 16 | bg[1] << 8 | bg[2]}\n")


def present(frame, out):
    """Truecolor ANSI rows for a terminal."""
    columns, rows = frame.size
    for y in range(rows):
        parts = []
        for x in range(columns):
            cell = frame.cell((x, y))
            fg, bg = cell.foreground, cell.background
            parts.append(f"\x1b[38;2;{fg[0]};{fg[1]};{fg[2]};48;2;{bg[0]};{bg[1]};{bg[2]}m{cell.glyph or ' '}")
        out.write("".join(parts) + "\x1b[0m\n")


def render_sheet(kind, state, emit):
    sheet = Sheet(state == "active")
    with Tree() as tree:
        root = tree.mount_panel(PanelOptions(fill=rgb(BACKGROUND)))
        mount_sheet(tree, sheet, kind, ORIGIN, parent=root)
        tree.tick(sheet.now)
        tree.publish(*SCREEN)
        emit(tree.frame)


def render_model(source, size, draw, time_ms, background, average, unlit, emit):
    """The whole 3D path: decode the OBJ, take the recommended options, mount one component."""
    with Mesh.from_obj(source) as mesh, Tree() as tree:
        options = ModelViewOptions.recommended(mesh)
        options = replace(options, draw=DRAWS[draw], sample=SampleOptions(options.sample.mode, average),
                          background=rgb(background), light=Light() if unlit else options.light)
        tree.mount_model_view(options, hit_testable=True)
        tree.tick(time_ms * 1000)
        tree.publish(*size)
        emit(tree.frame)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("kind", nargs="?", choices=(*GEOMETRY, "model"))
    parser.add_argument("state", nargs="?", choices=("default", "active"), default="default")
    parser.add_argument("--dump", metavar="PATH", help="write x, y, scalar, foreground and background per cell")
    parser.add_argument("--obj", metavar="FILE", help="the OBJ file of the model (default: a colored cube)")
    parser.add_argument("--size", default="80x32", help="cells of the model view")
    parser.add_argument("--draw", default="faces", choices=("faces", "wire", "both", "points"))
    parser.add_argument("--time", type=int, default=0, help="clock in milliseconds for the model")
    parser.add_argument("--background", default="0b0f16", help="model background, RRGGBB")
    parser.add_argument("--unlit", action="store_true", help="keep the mesh colors as they are")
    parser.add_argument("--average", default="linear", choices=[a.name.lower().replace("_", "-") for a in SampleAverage])
    args = parser.parse_args(argv)
    emit = (lambda frame: dump(frame, args.dump)) if args.dump else (lambda frame: present(frame, sys.stdout))
    if args.kind is None:
        return gallery(emit)
    if args.kind == "model":
        columns, rows = (int(part) for part in args.size.split("x"))
        source = open(args.obj, "rb").read() if args.obj else CUBE
        render_model(source, (columns, rows), args.draw, args.time, int(args.background, 16),
                     SampleAverage[args.average.upper().replace("-", "_")], args.unlit, emit)
    else:
        render_sheet(args.kind, args.state, emit)
    return 0


def gallery(emit):
    """Every widget in one column, the model view beneath."""
    sheet = Sheet(False)
    with Tree() as tree:
        root = tree.mount_panel(PanelOptions(fill=rgb(BACKGROUND)))
        column = tree.mount_box(parent=root, kind=lib.ARGAND_BOX_LAYOUT_COLUMN, padding=(2, 1, 0, 0))
        for kind in ("rule", "braille-progress", "progress", "digits", "donut"):
            columns, rows = GEOMETRY[kind]
            slot = tree.mount_box(parent=column, kind=lib.ARGAND_BOX_LAYOUT_STACK,
                                  fallback=((min(columns, 60), min(columns, 60)), (min(rows, 5), min(rows, 5)), False, False))
            build(tree, sheet, kind, tree.mount_panel(PanelOptions(fill=sheet.fill), parent=slot), min(columns, 60))
        tree.tick(0)
        tree.publish(80, 30)
        emit(tree.frame)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
