"""Charts and fixed-point or segment digits.

`PlotOptions` and `DigitsOptions` mirror the C records. The mount owns a
copy of the data; callbacks (`ink`, `turn`, the digits `cells` face) are
kept alive by the tree until the node is removed or its options are set
again. Colors are (r, g, b, a) tuples or 0xRRGGBB. Callback errors fail the
frame and arrive as `CallError` from `publish`.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import counted
from ._bridge import Hooks, run
from ._values import point2, rgba, rgba_tuple, write_rgba
from .animation import Easing
from .canvas import CellRule, LineRule, SampleAverage, GlyphStyle
from .mix import MixOptions
from .raw import ffi, lib
from .skin import glyph_native


class PlotKind(IntEnum):
    BARS = lib.ARGAND_PLOT_BARS
    PIE = lib.ARGAND_PLOT_PIE
    DONUT = lib.ARGAND_PLOT_DONUT
    SCATTER = lib.ARGAND_PLOT_SCATTER
    LINE = lib.ARGAND_PLOT_LINE
    EDGES = lib.ARGAND_PLOT_EDGES


class PlotRevealStyle(IntEnum):
    """A wipe uncovers the plot from its leading edge; grow raises bars from the baseline."""

    WIPE = lib.ARGAND_PLOT_REVEAL_WIPE
    GROW = lib.ARGAND_PLOT_REVEAL_GROW


class PlotMarker(IntEnum):
    POINT = lib.ARGAND_PLOT_MARK_POINT
    PLUS = lib.ARGAND_PLOT_MARK_PLUS


class PlotGroundKind(IntEnum):
    """FILL fills the box with the background; BENEATH draws over the cells already beneath."""

    FILL = lib.ARGAND_PLOT_GROUND_FILL
    BENEATH = lib.ARGAND_PLOT_GROUND_BENEATH


class DigitsFace(IntEnum):
    STROKES = lib.ARGAND_DIGITS_STROKES
    SEGMENTS = lib.ARGAND_DIGITS_SEGMENTS
    BLOCKS = lib.ARGAND_DIGITS_BLOCKS
    CELLS = lib.ARGAND_DIGITS_CELLS


class DigitsFit(IntEnum):
    """How digits meet a box that is not of their size."""

    #: In proportion: segments as large as fit, the other faces at their scale or a smaller one, and plain text where
    #: no shape fits.
    KEEP = lib.ARGAND_DIGITS_FIT_KEEP
    #: The other faces take the largest scale that fits, too.
    GROW = lib.ARGAND_DIGITS_FIT_GROW
    #: Segments are stretched over the whole box, and the other faces are cut off.
    FILL = lib.ARGAND_DIGITS_FIT_FILL


class DigitsPlace(IntEnum):
    """Where digits stand in what is left over. AUTO: the middle for segments, for GROW and for what had to become
    smaller, else the start."""

    AUTO = lib.ARGAND_DIGITS_PLACE_AUTO
    START = lib.ARGAND_DIGITS_PLACE_START
    MIDDLE = lib.ARGAND_DIGITS_PLACE_MIDDLE
    END = lib.ARGAND_DIGITS_PLACE_END


@dataclass(frozen=True)
class PlotDatum:
    x: float
    y: float
    color: tuple = (255, 255, 255, 255)


@dataclass(frozen=True)
class PlotReveal:
    start_us: int = 0
    duration_us: int = 0
    easing: int = Easing.LINEAR
    style: int = PlotRevealStyle.WIPE

    def _native(self):
        return {"start_us": self.start_us, "duration_us": self.duration_us, "easing": self.easing,
                "style": self.style}


@dataclass(frozen=True)
class PlotGround:
    """What a chart's samples are drawn over. `ink_alpha` mixes each covered sample's ink over its
    ground at that coverage (zero selects 1; with FILL and zero, inks are used as given)."""

    kind: int = PlotGroundKind.FILL
    ink_alpha: float = 0.0
    mix: MixOptions = MixOptions()

    def _native(self, owner, keep):
        return {"kind": self.kind, "ink_alpha": self.ink_alpha, "mix": self.mix._record(owner, keep)}


@dataclass(frozen=True)
class InkAt:
    """One datum as it is about to be drawn: its index, the point as drawn (a growing bar's value is
    its revealed end), the reveal progress and the clock."""

    index: int
    point: tuple
    progress: float
    now: int
    motion: int


@dataclass(frozen=True)
class DigitsSegment:
    """One lit segment: its character slot from the left and its place in the order top, upper right,
    lower right, bottom, lower left, upper left, middle (a decimal point is segment 7)."""

    slot: int
    segment: int
    now: int
    motion: int


@dataclass(frozen=True)
class PlotInk:
    """Per-datum ink: `color(InkAt, ink) -> color` receives the datum's ink and returns its replacement.
    A nonzero `repaint_us` repaints on that cadence under full motion."""

    color: object = None
    repaint_us: int = 0


@dataclass(frozen=True)
class DigitsInk:
    """Per-segment ink for the segments and blocks faces: `color(DigitsSegment, ink) -> color`."""

    color: object = None
    repaint_us: int = 0


@dataclass(frozen=True)
class DigitsCellFace:
    """A character slot of `columns` by `rows` face cells, slots `gap` columns apart. `cell(character, x, y)`
    returns the (glyph, segment) of face cell (x, y), an empty glyph leaving the cell untouched."""

    columns: int = 0
    rows: int = 0
    gap: int = 0
    cell: object = None


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_plot_ink(user, at, color):
    def body(hooks):
        value = InkAt(int(at.index), (at.point.x, at.point.y), at.progress, int(at.now), int(at.motion))
        replacement = hooks.callables["ink"](value, rgba_tuple(color[0]))
        if replacement is not None:
            write_rgba(color[0], replacement)

    return run(user, "plot ink", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_plot_turn(user, offset, turn):
    def body(hooks):
        turn[0] = hooks.callables["turn"]((offset.x, offset.y))

    return run(user, "plot turn", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_digits_ink(user, segment, color):
    def body(hooks):
        value = DigitsSegment(int(segment.slot), int(segment.segment), int(segment.now), int(segment.motion))
        replacement = hooks.callables["ink"](value, rgba_tuple(color[0]))
        if replacement is not None:
            write_rgba(color[0], replacement)

    return run(user, "digits ink", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_digits_cell(user, character, x, y, out):
    def body(hooks):
        glyph, segment = hooks.callables["cell"](character.decode("latin-1"), int(x), int(y))
        out.glyph = glyph_native(glyph)
        out.segment = segment

    return run(user, "digits cell", body)


def _datum(datum):
    if not isinstance(datum, PlotDatum):
        datum = PlotDatum(*datum)
    return {"point": point2((datum.x, datum.y)), "color": rgba(datum.color)}


def _bounds(domain):
    (x_min, x_max), (y_min, y_max) = domain
    return {"x": {"min": x_min, "max": x_max}, "y": {"min": y_min, "max": y_max}}


@dataclass(frozen=True)
class PlotOptions:
    """A chart. `data` are `PlotDatum` or (x, y[, color]) tuples. Bars use datum.y, pies and donuts use
    datum.y as weights and scatter, line and edges use (x, y). `domain` is ((x_min, x_max), (y_min, y_max)).
    `turn(offset) -> fraction` is an optional angle rule for each pie sample. `sample_paint` is an optional
    native `ArgandPlotPaint` for dot-by-dot pattern paint (see the raw layer)."""

    kind: int = PlotKind.BARS
    data: tuple = ()
    data_limit: int = 0
    sample_stride: int = 0
    domain: tuple = ((0.0, 0.0), (0.0, 0.0))
    auto_x: bool = False
    auto_y: bool = False
    baseline: float = 0.0
    hole_ratio: float = 0.0
    cell_aspect: float = 0.0
    equal_units: bool = False
    sample_colors: bool = False
    ascii: bool = False
    sampling: int = GlyphStyle.CELL
    preferred: tuple = (0, 0)
    foreground: tuple = (255, 255, 255, 255)
    background: tuple = (0, 0, 0, 0)
    reveal: PlotReveal = field(default_factory=PlotReveal)
    bar_fill: float = 0.0
    bar_gap: int = 0
    bar_snap: bool = False
    bar_horizontal: bool = False
    start_degrees: float = 0.0
    sweep_degrees: float = 0.0
    visible_degrees: float = 0.0
    counterclockwise: bool = False
    rim_inset: float = 0.0
    radius: float = 0.0
    center: tuple = (0.0, 0.0)
    turn: object = None
    sample_centers: bool = False
    marker: int = PlotMarker.POINT
    average: int = SampleAverage.LINEAR
    line_rule: int = LineRule.ROUNDED
    ground: PlotGround = field(default_factory=PlotGround)
    cell_rule: int = CellRule.MEAN
    ink: PlotInk = field(default_factory=PlotInk)
    sample_paint: object = None

    def _native(self, owner, keep):
        data = ffi.new("ArgandPlotDatum[]", [_datum(d) for d in self.data]) if self.data else ffi.NULL
        keep.append(data)
        hooks = Hooks(owner, ink=self.ink.color, turn=self.turn)
        keep.append(hooks)
        native = ffi.new("ArgandPlotOptions *", {
            "kind": self.kind, "data": data, "count": len(self.data), "data_limit": self.data_limit,
            "sample_stride": self.sample_stride, "domain": _bounds(self.domain), "auto_x": self.auto_x,
            "auto_y": self.auto_y, "baseline": self.baseline, "hole_ratio": self.hole_ratio,
            "cell_aspect": self.cell_aspect, "equal_units": self.equal_units,
            "sample_colors": self.sample_colors, "ascii": self.ascii, "sampling": self.sampling,
            "preferred": {"columns": self.preferred[0], "rows": self.preferred[1]},
            "foreground": rgba(self.foreground), "background": rgba(self.background),
            "reveal": self.reveal._native(), "bar_fill": self.bar_fill, "bar_gap": self.bar_gap,
            "bar_snap": self.bar_snap, "bar_horizontal": self.bar_horizontal,
            "start_degrees": self.start_degrees, "sweep_degrees": self.sweep_degrees,
            "visible_degrees": self.visible_degrees, "counterclockwise": self.counterclockwise,
            "rim_inset": self.rim_inset, "radius": self.radius, "center": point2(self.center),
            "turn": lib.argand_py_plot_turn if self.turn else ffi.NULL, "turn_user": hooks.handle,
            "sample_centers": self.sample_centers, "marker": self.marker, "average": self.average,
            "line_rule": self.line_rule, "ground": self.ground._native(owner, keep),
            "cell_rule": self.cell_rule,
            "ink": {"color": lib.argand_py_plot_ink if self.ink.color else ffi.NULL, "user": hooks.handle,
                    "repaint_us": self.ink.repaint_us},
        })
        if self.sample_paint is not None:
            native.sample_paint = self.sample_paint
        keep.append(native)
        return native


@dataclass(frozen=True)
class DigitsOptions:
    """A signed fixed-point number (`value` with `fractional_digits` decimals), or the characters of `text`
    (at most 40 bytes), drawn in the chosen face."""

    value: int = 0
    fractional_digits: int = 0
    ascii: bool = False
    foreground: tuple = (255, 255, 255, 255)
    background: tuple = (0, 0, 0, 0)
    face: int = DigitsFace.STROKES
    minimum_digits: int = 0
    glyph: str = ""
    stroke: int = 0
    sampling: int = GlyphStyle.CELL
    average: int = SampleAverage.LINEAR
    ink: DigitsInk = field(default_factory=DigitsInk)
    text: str = ""
    scale: int = 0
    low_glyph: str = ""
    high_glyph: str = ""
    cells: DigitsCellFace = field(default_factory=DigitsCellFace)
    reveal: PlotReveal = field(default_factory=PlotReveal)
    ground: PlotGround = field(default_factory=PlotGround)
    cell_rule: int = CellRule.MEAN
    sample_paint: object = None
    fit: int = DigitsFit.KEEP
    across: int = DigitsPlace.AUTO
    down: int = DigitsPlace.AUTO

    def _native(self, owner, keep):
        text, text_view = counted(self.text)
        keep.append(text)
        hooks = Hooks(owner, ink=self.ink.color, cell=self.cells.cell)
        keep.append(hooks)
        native = ffi.new("ArgandDigitsOptions *", {
            "value": self.value, "fractional_digits": self.fractional_digits, "ascii": self.ascii,
            "foreground": rgba(self.foreground), "background": rgba(self.background), "face": self.face,
            "minimum_digits": self.minimum_digits, "glyph": glyph_native(self.glyph), "stroke": self.stroke,
            "sampling": self.sampling, "average": self.average,
            "ink": {"color": lib.argand_py_digits_ink if self.ink.color else ffi.NULL, "user": hooks.handle,
                    "repaint_us": self.ink.repaint_us},
            "text": text_view, "scale": self.scale, "low_glyph": glyph_native(self.low_glyph),
            "high_glyph": glyph_native(self.high_glyph),
            "cells": {"columns": self.cells.columns, "rows": self.cells.rows, "gap": self.cells.gap,
                      "cell": lib.argand_py_digits_cell if self.cells.cell else ffi.NULL,
                      "user": hooks.handle},
            "reveal": self.reveal._native(), "ground": self.ground._native(owner, keep),
            "cell_rule": self.cell_rule, "fit": self.fit, "across": self.across, "down": self.down,
        })
        if self.sample_paint is not None:
            native.sample_paint = self.sample_paint
        keep.append(native)
        return native


class PlotMixin:
    """Tree methods for charts and digits."""

    def mount_plot(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_plot_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "plot", *keep)
        return node

    def set_plot(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_plot_set, node, native)
        self.retain(node, "plot", *keep)

    def mount_digits(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_digits_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "digits", *keep)
        return node

    def set_digits(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_digits_set, node, native)
        self.retain(node, "digits", *keep)
