"""Blend modes and Porter-Duff compositing options."""

from dataclasses import dataclass

from ._base import check
from ._values import rgba, rgba_tuple
from .raw import ffi, lib

def parse_blend_mode(name):
    out = ffi.new("ArgandBlendMode *")
    check(lib.argand_blend_mode_parse(name.encode("ascii"), out))
    return int(out[0])


def parse_composite_operator(name):
    out = ffi.new("ArgandCompositeOperator *")
    check(lib.argand_composite_operator_parse(name.encode("ascii"), out))
    return int(out[0])


@dataclass(frozen=True)
class Composite:
    """How a color joins the color behind it: blend mode, Porter-Duff operator and the space it mixes in.

    All fields are the native enumerators (`lib.ARGAND_BLEND_*`, `lib.ARGAND_COMPOSITE_*`, `lib.ARGAND_COLOR_*`).
    `method` CHANNELS mixes the ground with the ground and the ink with the ink. SUBCELL mixes the pictures inside the cells
    and draws the result with the characters of `glyphs` (`argand.canvas.CellGlyphs`); a single color, a canvas and a mesh
    refuse it."""

    blend: int = lib.ARGAND_BLEND_NORMAL
    operation: int = lib.ARGAND_COMPOSITE_SOURCE_OVER
    space: int = lib.ARGAND_COLOR_LINEAR_SRGB
    gamut: int = 0
    hue: int = 0
    seed: int = 0
    sample_index: int = 0
    method: int = lib.ARGAND_COMPOSITE_METHOD_CHANNELS
    glyphs: int = 0

    def _record(self):
        return {"blend": self.blend, "operation": self.operation, "space": self.space, "gamut": self.gamut,
                "hue": self.hue, "seed": self.seed, "sample_index": self.sample_index, "method": self.method,
                "glyphs": int(self.glyphs)}

    def _native(self, keep):
        native = ffi.new("ArgandCompositeOptions *", self._record())
        keep.append(native)
        return native


def composite_rgba(backdrop, source, options=None):
    """The straight RGBA8 of `source` composited over `backdrop` (argand_rgba_composite)."""
    keep = []
    out = ffi.new("ArgandRgba *")
    check(lib.argand_rgba_composite(rgba(backdrop), rgba(source), options._native(keep) if options else ffi.NULL,
                                out))
    return rgba_tuple(out)
