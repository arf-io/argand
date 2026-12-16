"""Per-cell shading over what is already drawn.

A shade rewrites cells from the cells beneath them: glass, tints, dimmed
backdrops, procedural fills, scanlines. The callback receives a
`ShadeSample` whose `out` starts as the cell below and whose `keep` starts
True; change `out`, or clear `keep` to leave the cell unchanged.
"""

from dataclasses import dataclass, replace

from ._base import counted
from ._bridge import Call, Hooks, run
from ._values import rgba, style_tuple, text_of, write_style
from .paint import set_glyph_bytes
from .raw import ffi, lib


@dataclass
class ShadeCell:
    """One drawn cell as a shade reads and writes it. An empty glyph is a cell with a background only."""

    glyph: str
    columns: int
    foreground: tuple
    background: tuple

    @classmethod
    def _read(cls, native):
        foreground, background = style_tuple(native.style)
        return cls(text_of(native.glyph), native.columns, foreground, background)

    def _write(self, hooks, native):
        set_glyph_bytes(hooks, native.glyph, self.glyph)
        native.columns = self.columns
        write_style(native.style, self.foreground, self.background)

    def _native(self, keep):
        cell = ffi.new("ArgandShadeCell *")
        owner, view = counted(self.glyph)
        keep.append(owner)
        cell.glyph = view
        cell.columns = self.columns
        write_style(cell.style, self.foreground, self.background)
        return cell[0]

    def tint(self, color, alpha, *, flatten=False, rules=None):
        """This cell with its background mixed toward color by alpha (argand_shade_tint)."""
        keep, call = [], Call()
        native = lib.argand_shade_tint(self._native(keep), ffi.new("ArgandRgba *", rgba(color))[0], alpha, flatten,
                                   rules._native(keep, call) if rules else ffi.NULL)
        call._finish(lib.ARGAND_RESULT_OK)
        return ShadeCell._read(native)

    def with_glyph(self, glyph, color, alpha, *, rules=None):
        """This cell with one glyph written in color mixed over it at alpha (argand_shade_glyph)."""
        keep, call = [], Call()
        owner, view = counted(glyph)
        keep.append(owner)
        native = lib.argand_shade_glyph(self._native(keep), view, ffi.new("ArgandRgba *", rgba(color))[0], alpha,
                                    rules._native(keep, call) if rules else ffi.NULL)
        call._finish(lib.ARGAND_RESULT_OK)
        return ShadeCell._read(native)


@dataclass
class ShadeSample:
    position: tuple
    size: tuple
    now: int
    motion: int
    below: ShadeCell
    cell: tuple
    out: ShadeCell
    keep: bool = True


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_cell_shade(user, sample, out, keep):
    def body(hooks):
        below = ShadeCell._read(sample.below)
        value = ShadeSample((sample.position.x, sample.position.y), (sample.size.columns, sample.size.rows),
                            int(sample.now), int(sample.motion), below, (sample.cell.x, sample.cell.y),
                            replace(below))
        hooks.callables["shade"](value)
        value.out._write(hooks, out)
        keep[0] = value.keep

    return run(user, "shade", body)


def shade_native(owner, fn):
    """(ArgandCellShade function pointer, Hooks) for a Python shade callable."""
    hooks = Hooks(owner, shade=fn)
    return lib.argand_py_cell_shade, hooks


def paint_shade(paint, local, fn):
    """argand_paint_shade through a `Paint` context: rewrite a region from what is drawn there."""
    from .component import rectangle
    call = Call()
    hooks = call.hooks(shade=fn)
    result = lib.argand_paint_shade(paint._handle(), rectangle(local), lib.argand_py_cell_shade, hooks.handle)
    call._finish(result)
