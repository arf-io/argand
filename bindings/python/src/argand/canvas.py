"""Clipped subcell canvas, cell sampling rules and depth-tested fragments.

A canvas encodes 2 by 4 sample tiles as terminal cells. Reducing the
samples behind a cell takes `SampleOptions`: a sampling mode and the
averaging rule that combines mixed samples. A canvas gains a depth plane
the first time `depth_clear` is called; `fragment` then draws one sample
through a depth test, a mix and a conditional depth write, while the
two-dimensional primitives ignore the plane.
"""

from dataclasses import dataclass
from enum import IntEnum, IntFlag
from threading import RLock

from ._base import check, ensure_abi
from ._bridge import Call, run
from ._values import cell_point, cell_size, rgba, rgba_tuple, write_rgba
from .blend import Composite
from .raw import ffi, lib
from .surface import OffscreenFrame


class GlyphStyle(IntEnum):
    """What pictures are drawn with: 3D views, simulations, plots, big digits, layers, skies and backgrounds. AS_DRAWN
    leaves each its own sampling; any other takes the place of all of them. A part takes the styles it draws: a canvas
    CELL to HYBRID, a backdrop's grid SAMPLES, HALF_BLOCK, HALF_COLUMNS, CELL and DITHER, a tree AS_DRAWN to
    SHAPES_SEXTANTS."""

    AS_DRAWN = lib.ARGAND_GLYPHS_AS_DRAWN
    CELL = lib.ARGAND_GLYPHS_CELL
    HALF_BLOCK = lib.ARGAND_GLYPHS_HALF_BLOCK
    QUADRANT = lib.ARGAND_GLYPHS_QUADRANT
    SEXTANT = lib.ARGAND_GLYPHS_SEXTANT
    OCTANT = lib.ARGAND_GLYPHS_OCTANT
    WEDGE = lib.ARGAND_GLYPHS_WEDGE
    BRAILLE = lib.ARGAND_GLYPHS_BRAILLE
    FINEST = lib.ARGAND_GLYPHS_FINEST
    SHAPES = lib.ARGAND_GLYPHS_SHAPES
    GLOW = lib.ARGAND_GLYPHS_GLOW
    SHADES = lib.ARGAND_GLYPHS_SHADES
    SHAPES_SEXTANTS = lib.ARGAND_GLYPHS_SHAPES_SEXTANTS
    HYBRID = lib.ARGAND_GLYPHS_HYBRID
    HALF_COLUMNS = lib.ARGAND_GLYPHS_HALF_COLUMNS
    SAMPLES = lib.ARGAND_GLYPHS_SAMPLES
    DITHER = lib.ARGAND_GLYPHS_DITHER


class CellGlyphs(IntFlag):
    """The sets of characters `cell_fit` may choose from. FINEST is every set but the octants, which many fonts lack."""

    QUADRANTS = lib.ARGAND_GLYPH_SET_QUADRANTS
    SEXTANTS = lib.ARGAND_GLYPH_SET_SEXTANTS
    OCTANTS = lib.ARGAND_GLYPH_SET_OCTANTS
    EIGHTHS = lib.ARGAND_GLYPH_SET_EIGHTHS
    WEDGES = lib.ARGAND_GLYPH_SET_WEDGES
    FINEST = lib.ARGAND_GLYPH_SET_FINEST
    SHAPES = lib.ARGAND_GLYPH_SET_SHAPES
    SHADES = lib.ARGAND_GLYPH_SET_SHADES
    SHAPES_SEXTANTS = lib.ARGAND_GLYPH_SET_SHAPES_SEXTANTS
    GLOW = lib.ARGAND_GLYPH_SET_GLOW
    HALF_BLOCKS = lib.ARGAND_GLYPH_SET_HALF_BLOCKS
    BRAILLE = lib.ARGAND_GLYPH_SET_BRAILLE


class SampleAverage(IntEnum):
    """How the samples behind one cell color combine; every rule weights a sample by its alpha."""

    LINEAR = lib.ARGAND_AVERAGE_LINEAR
    SRGB = lib.ARGAND_AVERAGE_SRGB
    SRGB_FLOOR = lib.ARGAND_AVERAGE_SRGB_FLOOR
    OKLAB = lib.ARGAND_AVERAGE_OKLAB
    OKLCH = lib.ARGAND_AVERAGE_OKLCH
    HSL = lib.ARGAND_AVERAGE_HSL
    LAST = lib.ARGAND_AVERAGE_LAST
    NEWEST = lib.ARGAND_AVERAGE_NEWEST


class CellRule(IntEnum):
    """What cell sampling writes for a tile with geometric coverage."""

    MEAN = lib.ARGAND_CELL_RULE_MEAN
    BLOCK = lib.ARGAND_CELL_RULE_BLOCK


class LineRule(IntEnum):
    ROUNDED = lib.ARGAND_LINE_ROUNDED
    BRESENHAM = lib.ARGAND_LINE_BRESENHAM
    CUT_BRESENHAM = lib.ARGAND_LINE_CUT_BRESENHAM


class DepthCompare(IntEnum):
    LESS = lib.ARGAND_DEPTH_LESS
    LESS_EQUAL = lib.ARGAND_DEPTH_LESS_EQUAL
    GREATER = lib.ARGAND_DEPTH_GREATER
    GREATER_EQUAL = lib.ARGAND_DEPTH_GREATER_EQUAL
    ALWAYS = lib.ARGAND_DEPTH_ALWAYS


class CanvasCoverage(IntEnum):
    """Which samples count as lit when a tile becomes a cell."""

    GEOMETRIC = lib.ARGAND_COVERAGE_GEOMETRIC
    CONTRAST = lib.ARGAND_COVERAGE_CONTRAST


def parse_glyph_style(name):
    """The style of a name: as-drawn, cell, half-block, quadrant, sextant, octant, wedge, braille, finest, shapes, glow,
    shades, shapes-sextants, hybrid, half-columns, samples or dither."""
    out = ffi.new("ArgandGlyphStyle *")
    check(lib.argand_glyph_style_parse(name.encode("ascii"), out))
    return GlyphStyle(out[0])


@dataclass(frozen=True)
class SampleOptions:
    mode: int = GlyphStyle.CELL
    average: int = SampleAverage.LINEAR

    def _native(self):
        return {"mode": self.mode, "average": self.average}


@dataclass(frozen=True)
class CanvasPixel:
    color: tuple
    owner: int = 0
    covered: bool = False
    stamp: int = 0


@dataclass(frozen=True)
class SampledCell:
    glyph: str
    foreground: tuple
    background: tuple
    owner: int


def _sampled(native):
    return SampledCell(ffi.string(native.glyph, native.glyph_size).decode("utf-8"),
                       rgba_tuple(native.style.foreground), rgba_tuple(native.style.background), int(native.owner))


def cell_sample(pixels, options=SampleOptions(), *, background=None, rule=None):
    """Reduce one 2 by 4 tile (eight `CanvasPixel`, row-major, top-left first) to a cell.

    `background` is the eight colors beneath geometric fragments. `rule` is a `CellRule` for what a
    tile with coverage writes (`argand_cell_sample_rule`); None is `argand_cell_sample_with`."""
    if len(pixels) != 8:
        raise ValueError("a tile has eight samples")
    samples = ffi.new("ArgandCellSamples *")
    for i, pixel in enumerate(pixels):
        samples.pixels[i].color = rgba(pixel.color)
        samples.pixels[i].owner = pixel.owner
        samples.pixels[i].covered = pixel.covered
        samples.pixels[i].stamp = pixel.stamp
    for i, color in enumerate(background or ()):
        samples.background[i] = rgba(color)
    out = ffi.new("ArgandSampledCell *")
    if rule is None:
        check(lib.argand_cell_sample_with(samples, options._native(), out))
    else:
        check(lib.argand_cell_sample_rule(samples, options._native(), rule, out))
    return _sampled(out)


def cell_fit(samples, grid, glyphs=None, *, terminal=None, cell=(0, 0), space=None, gamut=0):
    """The character and the two colors closest to the samples of a cell.

    `samples` are colors row by row from the upper left, `grid` is their (columns, rows): (2, 2), (2, 3), (2, 4) or
    (4, 8). Without `glyphs` they are FINEST. An `argand.color.TerminalColors` finds what comes closest on that terminal;
    `cell` is where the cell is, so that the dots which mix two colors of a palette do not line up with its neighbors'.

    `space` is the `argand.color.ColorSpace` the samples are averaged and compared in: OKLAB without one, or OKLCH,
    LINEAR_SRGB or SRGB. `gamut` is what becomes of a mean in OKLAB that lies outside sRGB: it is clipped, or takes a
    `GamutPolicy`."""
    columns, rows = grid
    if len(samples) != columns * rows:
        raise ValueError("one sample for each part of the grid")
    native = ffi.new("ArgandRgba[]", max(1, len(samples)))
    for i, color in enumerate(samples):
        native[i] = rgba(color)
    out = ffi.new("ArgandSampledCell *")
    if terminal is None and space is None and not gamut:
        check(lib.argand_cell_fit(native, cell_size(grid), int(glyphs or 0), out))
    else:
        keep = []
        options = ffi.new("ArgandCellFitOptions *", {"glyphs": int(glyphs or 0), "cell": cell_point(cell),
                                                     "gamut": int(gamut)})
        if terminal is not None:
            options.terminal = terminal._record(keep)
        if space is not None:
            options.set, options.space = lib.ARGAND_CELL_FIT_SET_SPACE, int(space)
        check(lib.argand_cell_fit_for(native, cell_size(grid), options, out))
    return _sampled(out)


def cell_shape(character, width, height):
    """How much of each pixel of a cell a character covers, as bytes row by row from the upper left, 0 to 255.

    Lines, blocks, shades, dots, sextants, octants and wedges are geometry and no letters: a host that draws its own cells
    draws them from here, so that they meet. None for a character that a font draws. Give one that is two columns wide the
    width of both."""
    scalar, drawn = ord(character), ffi.new("bool *")
    check(lib.argand_cell_shape(scalar, width, height, ffi.NULL, 0, drawn))
    if not drawn[0]:
        return None
    coverage = ffi.new("uint8_t[]", width * height)
    check(lib.argand_cell_shape(scalar, width, height, coverage, width * height, drawn))
    return bytes(ffi.buffer(coverage))


@dataclass(frozen=True)
class CanvasInk:
    color: tuple
    owner: int = 0
    composite: Composite | None = None

    def _native(self, keep):
        return {"color": rgba(self.color), "owner": self.owner,
                "composite": self.composite._native(keep) if self.composite else ffi.NULL}


@dataclass(frozen=True)
class CanvasRender:
    sample: SampleOptions = SampleOptions()
    coverage: int = CanvasCoverage.GEOMETRIC

    def _native(self):
        return {"sample": self.sample._native(), "coverage": self.coverage}


@dataclass(frozen=True)
class CanvasFragment:
    """One depth-tested sample. `opacity` is a numerator over the rule's `opacity_scale`."""

    sample: tuple
    depth: float
    ink: CanvasInk
    opacity: int = 0


@dataclass(frozen=True)
class FragmentBlend:
    """What a depth rule's blend callback sees for a passing fragment."""

    sample: tuple
    backdrop: tuple
    source: tuple
    depth: float
    stored_depth: float
    opacity: int
    opacity_scale: int


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_depth_blend(user, fragment, out):
    def body(hooks):
        value = FragmentBlend((fragment.sample.x, fragment.sample.y), rgba_tuple(fragment.backdrop),
                              rgba_tuple(fragment.source), fragment.depth, fragment.stored_depth,
                              int(fragment.opacity), int(fragment.opacity_scale))
        write_rgba(out[0], hooks.callables["blend"](value))

    return run(user, "depth blend", body)


@dataclass(frozen=True)
class DepthRule:
    """A zero rule passes nearer-is-smaller fragments, composites by ink alpha and always writes depth.

    `mix` is a `MixRounding`: STOCK composites the ink (the opacity scaling its alpha); any other rounding
    mixes the encoded channels by opacity over `opacity_scale`, ignoring ink alpha. `opacity_scale` zero
    ignores `opacity`. A passing fragment stores its depth only when its opacity is at least
    `write_threshold`. `blend(FragmentBlend) -> color` replaces the mix."""

    compare: int = DepthCompare.LESS
    mix: int = 0
    opacity_scale: int = 0
    write_threshold: int = 0
    blend: object = None

    def _native(self, call, keep):
        hooks = call.hooks(blend=self.blend)
        keep.append(hooks)
        native = ffi.new("ArgandDepthRule *", {
            "compare": self.compare, "mix": self.mix, "opacity_scale": self.opacity_scale,
            "write_threshold": self.write_threshold, "user": hooks.handle,
            "blend": lib.argand_py_depth_blend if self.blend else ffi.NULL})
        keep.append(native)
        return native


class Canvas:
    """An owned canvas of samples. Close it explicitly or use it as a context manager."""

    def __init__(self, columns, rows):
        ensure_abi()
        out = ffi.new("ArgandCanvas **")
        check(lib.argand_canvas_create(ffi.NULL, cell_size((columns, rows)), out))
        self._native = ffi.gc(out[0], lib.argand_canvas_destroy)
        self._lock = RLock()

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand canvas is closed")
        return self._native

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    @property
    def size(self):
        """The size in samples."""
        size = lib.argand_canvas_size(self._handle())
        return size.columns, size.rows

    def clear(self, background):
        check(lib.argand_canvas_clear(self._handle(), rgba(background)))

    def pixel(self, at):
        out = ffi.new("ArgandCanvasPixel *")
        check(lib.argand_canvas_pixel(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], out))
        return CanvasPixel(rgba_tuple(out.color), int(out.owner), bool(out.covered), int(out.stamp))

    def _ink(self, ink, keep):
        return ffi.new("ArgandCanvasInk *", ink._native(keep))[0]

    def point(self, at, ink):
        keep = []
        check(lib.argand_canvas_point(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0],
                                  self._ink(ink, keep)))

    def line(self, a, b, ink, rule=None):
        keep = []
        start, end = (ffi.new("ArgandCellPoint *", cell_point(p))[0] for p in (a, b))
        if rule is None:
            check(lib.argand_canvas_line(self._handle(), start, end, self._ink(ink, keep)))
        else:
            check(lib.argand_canvas_line_with(self._handle(), start, end, self._ink(ink, keep), rule))

    def triangle(self, a, b, c, ink):
        keep = []
        points = [ffi.new("ArgandCellPoint *", cell_point(p))[0] for p in (a, b, c)]
        check(lib.argand_canvas_triangle(self._handle(), *points, self._ink(ink, keep)))

    def _rect(self, bounds):
        return ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})[0]

    def fill(self, bounds, ink):
        keep = []
        check(lib.argand_canvas_fill(self._handle(), self._rect(bounds), self._ink(ink, keep)))

    def border(self, bounds, ink):
        keep = []
        check(lib.argand_canvas_border(self._handle(), self._rect(bounds), self._ink(ink, keep)))

    def depth_clear(self, depth):
        """Allocate the depth plane if needed and set every sample to depth."""
        check(lib.argand_canvas_depth_clear(self._handle(), depth))

    def depth(self, at):
        """The depth at a sample; NativeError WRONG_PHASE until `depth_clear` has run."""
        out = ffi.new("double *")
        check(lib.argand_canvas_depth(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], out))
        return out[0]

    def fragment(self, fragment, rule=None):
        """Draw one fragment through the depth test; True when it passed and drew."""
        call = Call()
        keep = []
        native_rule = (rule or DepthRule())._native(call, keep) if rule is not None else ffi.NULL
        keep_ink = []
        native = ffi.new("ArgandCanvasFragment *", {
            "sample": cell_point(fragment.sample), "depth": fragment.depth,
            "ink": fragment.ink._native(keep_ink), "opacity": fragment.opacity})
        drawn = ffi.new("bool *")
        call._finish(lib.argand_canvas_fragment(self._handle(), native_rule, native[0], drawn))
        return bool(drawn[0])

    def cell(self, at, options=CanvasRender()):
        """Reduce the tile of one cell without building a frame."""
        out = ffi.new("ArgandSampledCell *")
        check(lib.argand_canvas_cell(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0],
                                 options._native(), out))
        return _sampled(out)

    def render(self, options=CanvasRender()):
        """An `OffscreenFrame` with one cell per 2 by 4 tile (`argand_canvas_render_with`)."""
        out = ffi.new("ArgandFrame **")
        check(lib.argand_canvas_render_with(self._handle(), options._native(), ffi.NULL, out))
        return OffscreenFrame._adopt(out[0])
