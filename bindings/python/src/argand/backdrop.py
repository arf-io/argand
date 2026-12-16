"""Backdrops: a sky or scene field rendered into cells beneath other components.

A `FieldLayer` paints a scalar field sampled in cell units, colored by a callback and reached into cells by a
grid (samples reduced by a sampling mode, half or vertical blocks, one sample per cell, or a braille dither).
A `StarLayer` is a stock starfield as data: a lattice or a list of stars drawn as glyphs or dots in a
`StarStyle` (color, palette by hue, peak color, glyph, alpha, trail and twinkle), optionally drifting under a still
camera. A `CellStarsLayer` draws stock twinkling cells (`twinkle.CellStars`) fixed to the screen. A view with a
`flight` samples its `camera.FlightPlan` at every render, and `exposure_us` earlier for trails.
`render` draws layers into an owned frame and `Tree.mount_backdrop` mounts them as a leaf that repaints on a
cadence, or 30 times a second when it flies or twinkles and no cadence is given (`backdrop_animates`).
Callbacks receive plain values: `scalar(BackdropSample, view) -> float`, `color(scalar, view) ->
color`, `threshold(x, y, dot) -> float` and `contrast(pixels) -> bit mask of foreground samples`.
Starfields with star, look, project or visible callbacks, cell layers with a cell callback, and paint layers are
in the raw layer.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._bridge import Call, Hooks, run
from ._components import require
from ._values import cell_size, rgba, rgba_tuple, vec3, write_rgba
from .camera import CameraPose, FlightPlan
from .canvas import SampleAverage, SamplingMode
from .raw import ffi, lib
from .surface import OffscreenFrame
from .twinkle import CellStars, Twinkle

require("spatial")


class BackdropGrid(IntEnum):
    """SAMPLES: 2 x 4 samples per cell reduced by `sampling` and `average`; HALF and VERTICAL: halves as
    U+2580 and U+258C; CELL: one sample per cell as the background; DITHER: a braille dot per sample where
    the scalar's fractional part exceeds the threshold."""

    SAMPLES = lib.ARGAND_BACKDROP_SAMPLES
    HALF = lib.ARGAND_BACKDROP_HALF
    VERTICAL = lib.ARGAND_BACKDROP_VERTICAL
    CELL = lib.ARGAND_BACKDROP_CELL
    DITHER = lib.ARGAND_BACKDROP_DITHER


@dataclass(frozen=True)
class BackdropSample:
    """The top-left corner and extent of one sample, in cell units."""

    x: float
    y: float
    width: float
    height: float


@dataclass(frozen=True)
class BackdropView:
    """How the layers are seen: the size in cells, the clock, the background, the camera pose and its
    previous pose (for trails), the field of view and depth range.

    With a `flight` (a `camera.FlightPlan`) the camera moves by itself: every render samples the plan at
    time - `flight_start_us` into the camera, and `exposure_us` earlier into the previous pose, so a mounted
    backdrop flies and leaves trails with no per-frame work; `camera` and `previous` are then not used."""

    size: tuple
    time: int = 0
    background: tuple = (0, 0, 0, 255)
    camera: CameraPose = field(default_factory=CameraPose)
    previous: CameraPose | None = None
    fov_degrees: float = 90.0
    near_depth: float = 0.1
    far_depth: float = 100.0
    flight: FlightPlan | None = None
    flight_start_us: int = 0
    exposure_us: int = 0

    def _record(self, keep):
        """The ArgandBackdropView fields; a flight plan and its steps are appended to keep."""
        return {"size": cell_size(self.size), "time": self.time, "background": rgba(self.background),
                "camera": self.camera._native()[0], "previous": (self.previous or CameraPose())._native()[0],
                "has_previous": self.previous is not None, "fov_degrees": self.fov_degrees,
                "near_depth": self.near_depth, "far_depth": self.far_depth,
                "flight": self.flight._native(keep) if self.flight is not None else ffi.NULL,
                "flight_start_us": self.flight_start_us, "exposure_us": self.exposure_us}


@dataclass(frozen=True)
class FieldLayer:
    """A NULL scalar is zero everywhere and a NULL color is the view background."""

    scalar: object = None
    color: object = None
    threshold: object = None
    contrast: object = None
    grid: int = BackdropGrid.SAMPLES
    sampling: int = SamplingMode.CELL
    average: int = SampleAverage.LINEAR
    background: tuple = (0, 0, 0, 255)

    def _record(self, owner, keep):
        hooks = Hooks(owner, scalar=self.scalar, color=self.color, threshold=self.threshold,
                      contrast=self.contrast)
        keep.append(hooks)
        field_record = {"user": hooks.handle, "grid": self.grid, "sampling": self.sampling,
                        "average": self.average, "background": rgba(self.background)}
        for name in ("scalar", "color", "threshold", "contrast"):
            if getattr(self, name) is not None:
                field_record[name] = getattr(lib, f"argand_py_backdrop_{name}")
        return {"kind": lib.ARGAND_BACKDROP_LAYER_FIELD, "field": field_record}


class StarSource(IntEnum):
    """LATTICE fills space with `per_cell` stars in each cell of `cell_size` within `radius` of the camera; LIST
    places `count` stars uniformly in the cube of half-size `radius` around the camera."""

    LATTICE = lib.ARGAND_STARS_LATTICE
    LIST = lib.ARGAND_STARS_LIST


class StarCull(IntEnum):
    SPHERE = lib.ARGAND_STARS_SPHERE
    CUBE = lib.ARGAND_STARS_CUBE


class StarOutput(IntEnum):
    """GLYPHS paints cells; DOTS adds braille fragments to the view's layer raster."""

    GLYPHS = lib.ARGAND_STARS_GLYPHS
    DOTS = lib.ARGAND_STARS_DOTS


@dataclass(frozen=True)
class StarStyle:
    """The stock star look as data. A star takes `palette[floor(hue * len(palette))]` when a palette is given,
    else `color` (transparent: a pale white); its alpha fades toward the layer's radius, scaled by its luminance,
    by `alpha` (zero: 1) and by the twinkle, and as the twinkle rises the color moves toward `peak` (transparent:
    no change). `glyph` (empty: U+00B7) is for glyph layers; a nonzero `trail_alpha` draws a trail when the view
    or the star has a previous position."""

    color: tuple = (0, 0, 0, 0)
    palette: tuple = ()
    peak: tuple = (0, 0, 0, 0)
    glyph: str = ""
    alpha: float = 0.0
    trail_alpha: float = 0.0
    twinkle: Twinkle = field(default_factory=Twinkle)
    #: Glyph layers: up to three glyphs for stars whose light reaches 0.45, 0.62 and 0.8, in place of `glyph`
    #: (an empty string keeps the glyph below it), so near bright stars read as larger ones.
    glyphs: tuple = ()
    #: The trail's alpha is `trail_alpha` times the star's light, so near stars streak and far ones barely do.
    trail_by_light: bool = False

    def _record(self, keep):
        if len(self.glyphs) > 3:
            raise ValueError("a star style takes at most three graded glyphs")
        graded = [ord(g) if g else 0 for g in self.glyphs] + [0] * (3 - len(self.glyphs))
        palette = ffi.new("ArgandRgba[]", [rgba(c) for c in self.palette]) if self.palette else ffi.NULL
        keep.append(palette)
        return {"color": rgba(self.color), "palette": palette, "palette_count": len(self.palette),
                "peak": rgba(self.peak), "glyph": ord(self.glyph) if self.glyph else 0, "alpha": self.alpha,
                "trail_alpha": self.trail_alpha, "twinkle": self.twinkle._record(), "glyphs": graded,
                "trail_by_light": bool(self.trail_by_light)}


@dataclass(frozen=True)
class StarDrift:
    """Stars that move under a still camera: carried along `velocity` (world units a second) by the view's time
    and wrapped into the cube of half-size `wrap` (zero: the layer's radius) around the camera. With `trail_us`
    each star also reports where it was that much earlier, which a style's `trail_alpha` draws as a streak."""

    velocity: tuple = (0.0, 0.0, 0.0)
    wrap: float = 0.0
    trail_us: int = 0


@dataclass(frozen=True)
class StarLayer:
    """A stock starfield with no callbacks. Zero values are stock: a cell size of 10, a radius of 100, one star
    per cell. `trail_limit` is the longest trail in cells (zero: no limit). The stock stars come from a hash of
    their lattice cell; the layer's mix rules and dot tag are stock."""

    source: int = StarSource.LATTICE
    cell_size: float = 0.0
    radius: float = 0.0
    per_cell: int = 0
    max_extent: int = 0
    cull: int = StarCull.SPHERE
    mirror_z: bool = False
    count: int = 0
    output: int = StarOutput.GLYPHS
    trail_limit: float = 0.0
    style: StarStyle = field(default_factory=StarStyle)
    drift: StarDrift = field(default_factory=StarDrift)

    def _record(self, owner, keep):
        return {"kind": lib.ARGAND_BACKDROP_LAYER_STARS, "stars": {
            "source": self.source, "cell_size": self.cell_size, "radius": self.radius, "per_cell": self.per_cell,
            "max_extent": self.max_extent, "cull": self.cull, "mirror_z": self.mirror_z, "count": self.count,
            "output": self.output, "trail_limit": self.trail_limit, "style": self.style._record(keep),
            "drift": {"velocity": vec3(self.drift.velocity), "wrap": self.drift.wrap,
                      "trail_us": self.drift.trail_us}}}


@dataclass(frozen=True)
class CellStarsLayer:
    """A cell layer drawing stock twinkling cells, one optional glyph per cell (a zero `CellStars` is a sparse
    steady sky)."""

    stars: CellStars = field(default_factory=CellStars)

    def _record(self, owner, keep):
        return {"kind": lib.ARGAND_BACKDROP_LAYER_CELLS, "cells": {"stars": self.stars._record(keep)}}


def backdrop_animates(layers, view):
    """Whether a render of these layers under this view changes with time by itself: the view flies, a stock
    layer twinkles or a starfield drifts (`argand_backdrop_animates`)."""
    call, keep = Call(), []
    records = ffi.new("ArgandBackdropLayer[]", [layer._record(call, keep) for layer in layers]) if layers else ffi.NULL
    native_view = ffi.new("ArgandBackdropView *", view._record(keep))
    return bool(lib.argand_backdrop_animates(records, len(layers), native_view))


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_backdrop_scalar(user, view, sample, out):
    def body(hooks):
        out[0] = hooks.callables["scalar"](BackdropSample(sample.x, sample.y, sample.width, sample.height))

    return run(user, "backdrop scalar", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_backdrop_color(user, view, scalar, out):
    def body(hooks):
        write_rgba(out[0], hooks.callables["color"](scalar))

    return run(user, "backdrop color", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_backdrop_threshold(user, x, y, dot, out):
    def body(hooks):
        out[0] = hooks.callables["threshold"](int(x), int(y), int(dot))

    return run(user, "backdrop threshold", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_backdrop_contrast(user, pixels, dots):
    def body(hooks):
        dots[0] = hooks.callables["contrast"]([rgba_tuple(pixels[i]) for i in range(8)])

    return run(user, "backdrop contrast", body)


def render(layers, view):
    """Render layers in order into an owned frame of `view.size` (`argand_backdrop_render`). Every callback failure
    stops the render and arrives as `CallError`."""
    call, keep = Call(), []
    records = ffi.new("ArgandBackdropLayer[]", [layer._record(call, keep) for layer in layers])
    native_view = ffi.new("ArgandBackdropView *", view._record(keep))
    frame = OffscreenFrame(*view.size)
    call._finish(lib.argand_backdrop_render(records, len(layers), native_view, frame._frame()))
    return frame


class BackdropMixin:
    """Tree methods for the backdrop component."""

    def _backdrop_options(self, layers, view, repaint_us, keep):
        records = ffi.new("ArgandBackdropLayer[]", [layer._record(self, keep) for layer in layers])
        keep.append(records)
        native = ffi.new("ArgandBackdropOptions *", {"layers": records, "count": len(layers), "view": view._record(keep),
                                                  "repaint_us": repaint_us})
        keep.append(native)
        return native

    def mount_backdrop(self, layers, view, *, repaint_us=0, parent=None, enabled=True, focusable=False,
                       hit_testable=False):
        """A leaf that renders the layers into its own cells at every paint. The view's size becomes the node's
        assigned size and its time the tree time; a nonzero `repaint_us` repaints on that cadence, and a zero one
        repaints 30 times a second when the view flies or a layer twinkles or drifts. The layers' palettes,
        glyph lists and the flight plan stay alive until the node is removed or set again."""
        keep = []
        native = self._backdrop_options(layers, view, repaint_us, keep)
        node = self._mount_stock(lib.argand_backdrop_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "backdrop", *keep)
        return node

    def set_backdrop(self, node, layers, view, *, repaint_us=0):
        keep = []
        native = self._backdrop_options(layers, view, repaint_us, keep)
        self._update_stock(lib.argand_backdrop_set, node, native)
        self.retain(node, "backdrop", *keep)
