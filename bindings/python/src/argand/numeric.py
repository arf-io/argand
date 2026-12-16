"""Deterministic math: the same bits on every platform.

The functions here never call an approximating libm function. `Math` is the one source of the elementary
functions that colour conversion, eased tracks, camera rigs, flight and backdrops, graph layouts, ribbons,
surface waves and sweeps take: a stock, tabulated or bundled source, with optional Python replacements for
individual functions.
"""

from dataclasses import dataclass
from enum import IntEnum

from ._bridge import Call, Hooks
from .raw import ffi, lib


class MathSource(IntEnum):
    """STOCK is each component's own stock; TABLE takes sine and cosine from the 4096-segment table;
    BUNDLED takes sine, cosine and arc tangent from the bundled fdlibm."""

    STOCK = lib.ARGAND_MATH_STOCK
    TABLE = lib.ARGAND_MATH_TABLE
    BUNDLED = lib.ARGAND_MATH_BUNDLED


class AngleUnit(IntEnum):
    DEGREES = lib.ARGAND_ANGLE_DEGREES
    RADIANS = lib.ARGAND_ANGLE_RADIANS


def hash32(value):
    """The lowbias32 integer finalizer: a bijection on 32 bits."""
    return int(lib.argand_hash32(value & 0xFFFFFFFF))


def table_sin(degrees):
    return lib.argand_table_sin(degrees)


def table_cos(degrees):
    return lib.argand_table_cos(degrees)


def series_sin(radians):
    return lib.argand_series_sin(radians)


def series_cos(radians):
    return lib.argand_series_cos(radians)


def series_exp_negative(x):
    """e^-x for x >= 0; NaN for a negative or non-finite x."""
    return lib.argand_series_exp_negative(x)


def series_pow(x, power):
    return lib.argand_series_pow(x, power)


def series_pow_unit(x, power):
    return lib.argand_series_pow_unit(x, power)


def newton_sqrt(x):
    return lib.argand_newton_sqrt(x)


# Transcendental functions bundled from fdlibm 5.3, identical on every conforming platform.
sin = lib.argand_sin
cos = lib.argand_cos
tan = lib.argand_tan
atan = lib.argand_atan
atan2 = lib.argand_atan2
exp = lib.argand_exp
expm1 = lib.argand_expm1
log = lib.argand_log
log1p = lib.argand_log1p
pow = lib.argand_pow
cbrt = lib.argand_cbrt
hypot = lib.argand_hypot


@ffi.def_extern()
def argand_py_math_sine(user, angle):
    return _call(user, "sine", angle)


@ffi.def_extern()
def argand_py_math_cosine(user, angle):
    return _call(user, "cosine", angle)


@ffi.def_extern()
def argand_py_math_arc_tangent(user, y, x):
    return _call(user, "arc_tangent", y, x)


@ffi.def_extern()
def argand_py_math_square_root(user, value):
    return _call(user, "square_root", value)


@ffi.def_extern()
def argand_py_math_length(user, x, y, z):
    return _call(user, "length", x, y, z)


def _call(user, name, *arguments):
    hooks = ffi.from_handle(user)
    try:
        return float(hooks.callables[name](*arguments))
    except BaseException as cause:
        hooks.fail("math " + name, cause)
        return float("nan")


@dataclass(frozen=True)
class Math:
    """A source of the elementary functions. Each callable, when given, replaces that function and works
    in `unit`: `sine(angle)`, `cosine(angle)`, `arc_tangent(y, x)`, `square_root(value)` and
    `length(x, y, z)`. A default record is the component's own stock."""

    source: int = MathSource.STOCK
    unit: int = AngleUnit.DEGREES
    sine: object = None
    cosine: object = None
    arc_tangent: object = None
    square_root: object = None
    length: object = None

    def _native(self, owner, keep):
        """An owned ArgandMath pointer whose callbacks report to `owner`."""
        hooks = Hooks(owner, sine=self.sine, cosine=self.cosine, arc_tangent=self.arc_tangent,
                      square_root=self.square_root, length=self.length)
        keep.append(hooks)
        native = ffi.new("ArgandMath *", {"source": self.source, "unit": self.unit, "user": hooks.handle})
        for name in ("sine", "cosine", "arc_tangent", "square_root", "length"):
            if getattr(self, name) is not None:
                setattr(native, name, getattr(lib, f"argand_py_math_{name}"))
        keep.append(native)
        return native

    def valid(self):
        keep = []
        return bool(lib.argand_math_valid(self._native(Call(), keep)))

    def sin(self, degrees):
        """Sine of degrees through the record, with the C library as stock."""
        call, keep = Call(), []
        value = lib.argand_math_sin(self._native(call, keep), degrees)
        call._finish(lib.ARGAND_RESULT_OK)
        return value

    def cos(self, degrees):
        call, keep = Call(), []
        value = lib.argand_math_cos(self._native(call, keep), degrees)
        call._finish(lib.ARGAND_RESULT_OK)
        return value
