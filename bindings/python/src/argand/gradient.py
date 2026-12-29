"""Gradients in characters: on the ground, on the letters, on both, or finer than a cell.

    sky = Gradient.of((20, 30, 90), (250, 120, 60))
    with Tree() as tree:
        tree.mount_gradient_fill(GradientFill(sky, target=GradientTarget.CELL))
        tree.mount_gradient_text("Good morning", GradientFill(Gradient.of("oklch 0.8 0.2 30", "oklch 0.8 0.2 260")))

`Surface.fill_gradient` lays the same fill over a frame.
"""

from dataclasses import dataclass
from enum import IntEnum

from ._values import array, point2, rgba
from .animation import Easing
from .blend import Composite
from .color import ColorSpace, GamutPolicy, SpaceColor, TerminalColors, parse_color
from .raw import ffi, lib


class GradientShape(IntEnum):
    """The way a gradient runs. Rows count for the height they have, so that circles are round."""

    #: Along the line from `start` to `end`.
    LINEAR = lib.ARGAND_GRADIENT_LINEAR
    #: Out from `start` in circles, the last through `end`.
    RADIAL = lib.ARGAND_GRADIENT_RADIAL
    #: Around `start`, beginning at `end`.
    CONIC = lib.ARGAND_GRADIENT_CONIC
    DIAMOND = lib.ARGAND_GRADIENT_DIAMOND


class GradientTarget(IntEnum):
    """What takes the color: the ground of each cell, the letters that are there, both, or the inside of the cells, drawn
    with characters."""

    BACKGROUND = lib.ARGAND_GRADIENT_BACKGROUND
    FOREGROUND = lib.ARGAND_GRADIENT_FOREGROUND
    BOTH = lib.ARGAND_GRADIENT_BOTH
    CELL = lib.ARGAND_GRADIENT_CELL


class GradientAddress(IntEnum):
    """Beyond the ends of the line: hold the last color, start again, or run back."""

    PAD = lib.ARGAND_PAINT_PAD
    REPEAT = lib.ARGAND_PAINT_REPEAT
    REFLECT = lib.ARGAND_PAINT_REFLECT


@dataclass(frozen=True)
class Interpolation:
    """How colors mix between two stops. `hue` and `alpha` are `lib.ARGAND_HUE_*` and `lib.ARGAND_ALPHA_*`. The default
    `space` is OKLAB, or OKLCH with another `hue` than the shorter way, and the default `gamut` REDUCE_CHROMA."""

    space: int = ColorSpace.DEFAULT
    gamut: int = GamutPolicy.DEFAULT
    hue: int = lib.ARGAND_HUE_SHORTER
    alpha: int = lib.ARGAND_ALPHA_PREMULTIPLIED

    def _record(self):
        return {"space": self.space, "gamut": self.gamut, "hue": self.hue, "alpha": self.alpha}


def _color(value):
    if isinstance(value, str):
        value = parse_color(value)
    if isinstance(value, SpaceColor):
        return value._native()
    return lib.argand_color_from_rgba(rgba(value))


@dataclass(frozen=True)
class GradientStop:
    """A color at a place from 0 to 1. Two stops at one place make a hard edge. `color` is (r, g, b), (r, g, b, a),
    0xRRGGBB, an `argand.color.SpaceColor` or its text; `easing` is how the color moves to the next stop."""

    position: float
    color: object
    easing: Easing = Easing.LINEAR


@dataclass(frozen=True)
class Gradient:
    """Colors along a line, in order."""

    stops: tuple
    address: GradientAddress = GradientAddress.PAD
    interpolation: "Interpolation | None" = None

    @classmethod
    def of(cls, *colors, **options):
        """The colors at equal distances."""
        last = max(1, len(colors) - 1)
        return cls(tuple(GradientStop(index / last, color) for index, color in enumerate(colors)), **options)

    def _record(self, keep):
        stops = array("ArgandGradientStop", [{"position": stop.position, "color": _color(stop.color), "from_here": stop.easing}
                                             for stop in self.stops], keep)
        record = {"stops": stops, "count": len(self.stops), "address": self.address}
        if self.interpolation is not None:
            record["interpolation"] = self.interpolation._record()
        return record


@dataclass(frozen=True)
class GradientFill:
    """A gradient over a rectangle of cells. `start` and `end` are in cells from its upper left; both zero run from the
    left edge to the right, or from the center to the middle of the right edge.

    Without an `interpolation` colors mix in OKLab and come into the gamut by their chroma; without a `composite` the
    gradient lies over what is there the same way. CELL: `glyphs` are `argand.canvas.CellGlyphs`, by default the glyph
    style of the tree, and `terminal` is what the terminal shows, by default what the tree was told. BOTH: `background` is
    another gradient for the ground, and `offset` how far the ground is ahead. `aspect` is the height of a cell over its
    width, by default what the host told, or 2. `owner` is read by `Surface.fill_gradient` alone."""

    gradient: Gradient
    shape: GradientShape = GradientShape.LINEAR
    start: tuple = (0, 0)
    end: tuple = (0, 0)
    interpolation: "Interpolation | None" = None
    target: GradientTarget = GradientTarget.BACKGROUND
    glyphs: int = 0
    composite: "Composite | None" = None
    background: "Gradient | None" = None
    offset: float = 0.0
    aspect: float = 0.0
    owner: int = 0
    terminal: "TerminalColors | None" = None

    def _native(self, keep):
        record = {"gradient": self.gradient._record(keep), "shape": self.shape, "from": point2(self.start), "to": point2(self.end),
                  "target": self.target, "glyphs": int(self.glyphs), "offset": self.offset, "aspect": self.aspect,
                  "owner": self.owner, "set": 0}
        if self.interpolation is not None:
            record["interpolation"] = self.interpolation._record()
            record["set"] |= lib.ARGAND_GRADIENT_SET_INTERPOLATION
        if self.composite is not None:
            record["composite"] = self.composite._record()
            record["set"] |= lib.ARGAND_GRADIENT_SET_COMPOSITE
        if self.background is not None:
            record["background"] = array("ArgandGradient", [self.background._record(keep)], keep)
        if self.terminal is not None:
            record["terminal"] = self.terminal._native(keep)
        native = ffi.new("ArgandGradientFill *", record)
        keep.append(native)
        return native


def _text(text, ink, under, foreground, link, letters):
    from .tree import _label
    owner, label = _label(text, foreground, (0, 0, 0, 0), link, letters)
    keep = [owner, label]
    return keep, ffi.new("ArgandGradientTextOptions *", {
        "label": label[0], "ink": ink._native(keep)[0], "under": under._native(keep) if under is not None else ffi.NULL})


class GradientMixin:
    """Tree methods that show gradients."""

    def mount_gradient_fill(self, fill, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        """Mount a `GradientFill` that colors all of its rectangle over what lies beneath."""
        keep = []
        return self._mount_stock(lib.argand_gradient_fill_mount, parent, (enabled, focusable, hit_testable), fill._native(keep))

    def set_gradient_fill(self, node, fill):
        keep = []
        self._update_stock(lib.argand_gradient_fill_set, node, fill._native(keep))

    def mount_gradient_text(self, text, ink, *, under=None, foreground=(255, 255, 255), link="", letters=0, parent=None,
                            enabled=True, focusable=False, hit_testable=False):
        """Mount a label whose letters take the gradient of `ink`, along the text as it is laid out. `under` is a
        `GradientFill` for the ground of the whole component, with the target BACKGROUND or CELL. `foreground` shows where
        the gradient is translucent."""
        keep, native = _text(text, ink, under, foreground, link, letters)
        return self._mount_stock(lib.argand_gradient_text_mount, parent, (enabled, focusable, hit_testable), native)

    def set_gradient_text(self, node, text, ink, *, under=None, foreground=(255, 255, 255), link="", letters=0):
        """Change all of a gradient text: what is left out is gone."""
        keep, native = _text(text, ink, under, foreground, link, letters)
        self._update_stock(lib.argand_gradient_text_set, node, native)

    @property
    def terminal_colors(self):
        """What the terminal shows (`argand.color.TerminalColors`); the palette without the entries that repeat."""
        with self._lock:
            out = ffi.new("ArgandTerminalColors *")
            self._finish(self._call(lib.argand_tree_terminal_colors, out))
            return TerminalColors._read(out)

    def set_terminal_colors(self, colors):
        """Say what the terminal shows. A gradient with the target CELL chooses its characters and colors by it;
        everything else is drawn as in true color, and the presenter reduces it. A terminal host sets it as it opens."""
        keep = []
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_terminal_colors, colors._native(keep)))
