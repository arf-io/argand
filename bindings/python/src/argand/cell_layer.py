"""Cell layers: a grid of one scalar per cell with ink and background, stamped by particle and backdrop painters.

A `CellLayer` is an owned grid whose cells are (scalar, foreground, background); scalar 32 is a space. Glyphs,
tints, braille dots and lines mix over what is there by `MixRules` with exact coverage, and a layer composites
over another with an origin, a pivot, an optional placement callback and per-channel weights. Layers read from
and write to an `OffscreenFrame` or a published frame.
"""

from dataclasses import dataclass, field
from threading import RLock

from ._base import check, ensure_abi
from ._bridge import Call, Hooks
from ._values import cell_point, cell_size, rgba, rgba_tuple
from .mix import MixRules
from .raw import ffi, lib


@ffi.def_extern()
def argand_py_cell_place(user, source, destination):
    hooks = ffi.from_handle(user)
    try:
        placed = hooks.callables["place"]((source.x, source.y))
    except BaseException as cause:
        hooks.fail("cell placement", cause)
        return False
    if placed is None:
        return False
    destination.x, destination.y = placed
    return True


@dataclass(frozen=True)
class CompositeOptions:
    """Where and how a source layer lands on a host: `origin` (cells, fractional) and `pivot`, an optional
    `place(source_cell) -> dest_cell | None` callback, the weights of the source's foreground and background (zero
    is full), a color `key` that is skipped (alpha zero for none) and the mix `rules`."""

    origin: tuple = (0.0, 0.0)
    pivot: tuple = (0, 0)
    place: object = None
    foreground_weight: float = 0.0
    background_weight: float = 0.0
    key: tuple = (0, 0, 0, 0)
    rules: MixRules = field(default_factory=MixRules)

    def _native(self, call, keep):
        native = ffi.new("ArgandCellCompositeOptions *")
        native[0] = lib.argand_cell_composite_options_default()
        hooks = Hooks(call, place=self.place)
        keep.append(hooks)
        native.origin_x, native.origin_y = self.origin
        native.pivot = cell_point(self.pivot)
        if self.place is not None:
            native.placement.place = lib.argand_py_cell_place
            native.placement.context = hooks.handle
        native.foreground_weight, native.background_weight = self.foreground_weight, self.background_weight
        native.key = rgba(self.key)
        native.rules = ffi.new("ArgandMixRules *", self.rules._record(call, keep))[0]
        keep.append(native)
        return native


class CellLayer:
    """An owned cell layer. Close it explicitly or use it as a context manager."""

    def __init__(self, columns, rows):
        ensure_abi()
        out = ffi.new("ArgandCellLayer **")
        check(lib.argand_cell_layer_create(ffi.NULL, cell_size((columns, rows)), out))
        self._native = ffi.gc(out[0], lib.argand_cell_layer_destroy)
        self._lock = RLock()

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand cell layer is closed")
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
        size = lib.argand_cell_layer_size(self._handle())
        return size.columns, size.rows

    @staticmethod
    def _cell(scalar, foreground, background):
        return {"scalar": scalar, "foreground": rgba(foreground), "background": rgba(background)}

    def fill(self, scalar=32, foreground=(255, 255, 255, 255), background=(0, 0, 0, 255)):
        check(lib.argand_cell_layer_fill(self._handle(), self._cell(scalar, foreground, background)))

    def get(self, at):
        """(scalar, foreground, background) of one cell."""
        out = ffi.new("ArgandDrawnCell *")
        check(lib.argand_cell_layer_get(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], out))
        return int(out.scalar), rgba_tuple(out.foreground), rgba_tuple(out.background)

    def set(self, at, scalar, foreground=(255, 255, 255, 255), background=(0, 0, 0, 255)):
        check(lib.argand_cell_layer_set(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0],
                                    self._cell(scalar, foreground, background)))

    def read_frame(self, frame):
        """Take every cell of a frame (`OffscreenFrame`)."""
        check(lib.argand_cell_layer_read_frame(self._handle(), frame._frame()))

    def write_frame(self, frame):
        check(lib.argand_cell_layer_write_frame(self._handle(), frame._frame()))

    def _rules(self, rules, call, keep):
        return ffi.new("ArgandMixRules *", (rules or MixRules())._record(call, keep))[0]

    def glyph(self, at, scalar, color, alpha=1.0, rules=None):
        """Write one glyph whose ink is `color` mixed over the cell at `alpha` (`argand_cell_layer_glyph`)."""
        call, keep = Call(), []
        call._finish(lib.argand_cell_layer_glyph(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], scalar,
                                             rgba(color), alpha, self._rules(rules, call, keep)))

    def tint(self, at, color, alpha, *, flatten=False, rules=None):
        call, keep = Call(), []
        call._finish(lib.argand_cell_layer_tint(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], rgba(color),
                                            alpha, flatten, self._rules(rules, call, keep)))

    def dot(self, sample, color, alpha=1.0, rules=None):
        """Light one braille sample (2 by 4 per cell)."""
        call, keep = Call(), []
        call._finish(lib.argand_cell_layer_dot(self._handle(), ffi.new("ArgandCellPoint *", cell_point(sample))[0],
                                           rgba(color), alpha, self._rules(rules, call, keep)))

    def line(self, start, end, color, alpha=1.0, rules=None):
        call, keep = Call(), []
        call._finish(lib.argand_cell_layer_line(self._handle(), start[0], start[1], end[0], end[1], rgba(color), alpha,
                                            self._rules(rules, call, keep)))

    def composite(self, source, options=CompositeOptions()):
        """Composite another layer onto this one."""
        call, keep = Call(), []
        call._finish(lib.argand_cell_layer_composite(self._handle(), source._handle(), options._native(call, keep)))

    def text(self):
        columns, rows = self.size
        return ["".join(chr(self.get((x, y))[0]) for x in range(columns)) for y in range(rows)]
