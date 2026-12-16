"""Twinkle: a light's brightness over time, and stock twinkling cells (<argand/twinkle.h>).

A `Twinkle` is a sine, pulse or envelope with a period and a floor and peak; `twinkle_level` evaluates it for one
light at its own phase and period variation. `CellStars` is a flat sky of stars fixed to the screen, one optional
star per cell chosen by a hash of the seed and the cell; `CellStars.sample` is the pure function a backdrop cell
layer and the prompt draw from. Both are plain data and need no optional component.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import check
from ._values import rgba, rgba_tuple
from .raw import ffi, lib


class TwinkleShape(IntEnum):
    """NONE is a steady light. SINE waves between floor and peak; PULSE flares once a period (sharper with
    `exponent`, zero is 8); ENVELOPE is lit for `duty` of the period, rising for `attack` of the lit time."""

    NONE = lib.ARGAND_TWINKLE_NONE
    SINE = lib.ARGAND_TWINKLE_SINE
    PULSE = lib.ARGAND_TWINKLE_PULSE
    ENVELOPE = lib.ARGAND_TWINKLE_ENVELOPE


@dataclass(frozen=True)
class Twinkle:
    """Each light's period is `period_us` plus its variation's share of `period_range_us`. A zero peak is 1;
    NONE, or a zero period, is a steady light at 1."""

    shape: int = TwinkleShape.NONE
    period_us: int = 0
    period_range_us: int = 0
    floor: float = 0.0
    peak: float = 0.0
    exponent: float = 0.0
    duty: float = 0.0
    attack: float = 0.0

    def _record(self):
        return {"shape": self.shape, "period_us": self.period_us, "period_range_us": self.period_range_us,
                "floor": self.floor, "peak": self.peak, "exponent": self.exponent, "duty": self.duty,
                "attack": self.attack}

    def _native(self):
        return ffi.new("ArgandTwinkle *", self._record())

    def valid(self):
        return bool(lib.argand_twinkle_valid(self._native()))

    def level(self, time, phase=0.0, variation=0.0):
        """(level, rise) at `time` for a light with `phase` and `variation` in [0, 1); see `twinkle_level`."""
        return twinkle_level(self, time, phase, variation)


def twinkle_level(twinkle, time, phase=0.0, variation=0.0):
    """The brightness in [0, 1] and how far the light is from floor (0) toward peak (1), as (level, rise)
    (`argand_twinkle_level`). None, or an invalid twinkle, is a steady (1, 0)."""
    rise = ffi.new("double *")
    native = twinkle._native() if twinkle is not None else ffi.NULL
    level = lib.argand_twinkle_level(native, time, phase, variation, rise)
    return level, rise[0]


@dataclass(frozen=True)
class CellStars:
    """A cell holds a star with probability `density` (zero: 0.03). The star draws one of `glyphs` (a string of
    single-scalar glyphs; empty: a middle dot, a period, a plus and an asterisk) in one of `palette` (empty:
    `color`, or a pale white when that is transparent), at `alpha` (zero: 1) times the twinkle."""

    seed: int = 0
    density: float = 0.0
    glyphs: str = ""
    palette: tuple = ()
    color: tuple = (0, 0, 0, 0)
    alpha: float = 0.0
    twinkle: Twinkle = field(default_factory=Twinkle)

    def _record(self, keep):
        """The ArgandCellStars fields; its glyph and palette arrays are appended to keep, which must outlive every
        native read of the record."""
        glyphs = ffi.new("uint32_t[]", [ord(c) for c in self.glyphs]) if self.glyphs else ffi.NULL
        palette = ffi.new("ArgandRgba[]", [rgba(c) for c in self.palette]) if self.palette else ffi.NULL
        keep.extend((glyphs, palette))
        return {"seed": self.seed, "density": self.density, "glyphs": glyphs, "glyph_count": len(self.glyphs),
                "palette": palette, "palette_count": len(self.palette), "color": rgba(self.color),
                "alpha": self.alpha, "twinkle": self.twinkle._record()}

    def _native(self, keep):
        native = ffi.new("ArgandCellStars *", self._record(keep))
        keep.append(native)
        return native

    def valid(self):
        keep = []
        return bool(lib.argand_cell_stars_valid(self._native(keep)))

    def sample(self, time, x, y):
        """The star of cell (x, y) at `time` as (visible, glyph, color, alpha) (`argand_cell_stars_sample`); visible
        is false for an empty cell or a star whose light is out."""
        keep = []
        native = self._native(keep)
        visible, scalar = ffi.new("bool *"), ffi.new("uint32_t *")
        color, alpha = ffi.new("ArgandRgba *"), ffi.new("double *")
        check(lib.argand_cell_stars_sample(native, time, x, y, visible, scalar, color, alpha))
        return bool(visible[0]), chr(scalar[0]) if scalar[0] else "", rgba_tuple(color), alpha[0]
