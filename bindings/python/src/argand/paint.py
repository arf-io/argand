"""Paint hooks: restyle, augment or replace what one mounted node draws.

A hook works on a stock component as much as on a custom one. Every member
is optional.

- `glyph(cell)` runs for each glyph the node writes and may change the
  glyph, its columns, colors and position, or set `cell.keep = False`.
- `fill(fill)` runs for each background fill with the same powers.
- `before(paint, assigned)` paints beneath the node's own output and
  `after(paint, assigned)` above it; `paint` is the usual `Paint` context.
- `replace` skips the node's own paint, leaving before and after.
- `repaint_us` repaints the node on that cadence under full motion.
- `blend(cell)` replaces the stock compositing of every cell the node
  writes: it decides the glyph and colors the cell keeps.

Callbacks receive plain mutable values, so there is nothing to expire. An
exception in a callback fails the frame and arrives as `CallError` from the
native call that ran the hook (`publish`).
"""

from dataclasses import dataclass

from ._base import counted
from ._bridge import Hooks, run
from ._values import rgba_tuple, style_tuple, text_of, write_style
from .component import Paint
from .raw import ffi, lib


@dataclass
class PaintCell:
    """One glyph a node is about to write, by any route. Change fields to restyle it."""

    lead: tuple
    glyph: str
    columns: int
    foreground: tuple
    background: tuple
    assigned: tuple
    now: int
    motion: int
    sequence: int
    keep: bool = True


@dataclass
class PaintFill:
    """One background fill a node is about to write."""

    bounds: tuple
    color: tuple
    assigned: tuple
    now: int
    motion: int
    keep: bool = True


@dataclass
class PaintBlend:
    """One cell a glyph or fill is about to change, for a hook that composites by its own rule.

    `beneath_*` is what the cell holds now. Set `glyph`, `foreground` and
    `background` to what the cell holds afterwards; they are stored exactly."""

    lead: tuple
    fill: bool
    beneath_glyph: str
    beneath_foreground: tuple
    beneath_background: tuple
    glyph: str
    foreground: tuple
    background: tuple
    assigned: tuple
    now: int
    motion: int


@dataclass(frozen=True)
class PaintHook:
    glyph: object = None
    fill: object = None
    before: object = None
    after: object = None
    blend: object = None
    replace: bool = False
    repaint_us: int = 0


def set_glyph_bytes(hooks, view, text):
    """Point an ArgandByteView at text, kept alive until the outermost native call returns."""
    owner, native = counted(text)
    hooks.lend(owner)
    view.data = native.data
    view.count = native.count


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_hook_glyph(user, cell, keep):
    def body(hooks):
        value = PaintCell((cell.lead.x, cell.lead.y), text_of(cell.glyph), cell.columns,
                          *style_tuple(cell.style), (cell.assigned.columns, cell.assigned.rows),
                          int(cell.now), int(cell.motion), int(cell.sequence))
        before = value.glyph
        hooks.callables["glyph"](value)
        cell.lead.x, cell.lead.y = value.lead
        cell.columns = value.columns
        write_style(cell.style, value.foreground, value.background)
        if value.glyph != before:
            set_glyph_bytes(hooks, cell.glyph, value.glyph)
        keep[0] = value.keep

    return run(user, "paint hook glyph", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_hook_fill(user, fill, keep):
    def body(hooks):
        bounds = fill.bounds
        value = PaintFill((bounds.origin.x, bounds.origin.y, bounds.size.columns, bounds.size.rows),
                          rgba_tuple(fill.color), (fill.assigned.columns, fill.assigned.rows),
                          int(fill.now), int(fill.motion))
        hooks.callables["fill"](value)
        x, y, columns, rows = value.bounds
        bounds.origin.x, bounds.origin.y, bounds.size.columns, bounds.size.rows = x, y, columns, rows
        fill.color.red, fill.color.green, fill.color.blue, fill.color.alpha = value.color
        keep[0] = value.keep

    return run(user, "paint hook fill", body)


def _run_pass(user, name, paint, assigned):
    def body(hooks):
        context = Paint(paint)
        try:
            hooks.callables[name](context, (assigned.columns, assigned.rows))
        finally:
            context._expire()

    return run(user, f"paint hook {name}", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_hook_before(user, paint, assigned):
    return _run_pass(user, "before", paint, assigned)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_hook_after(user, paint, assigned):
    return _run_pass(user, "after", paint, assigned)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_hook_blend(user, cell):
    def body(hooks):
        value = PaintBlend((cell.lead.x, cell.lead.y), bool(cell.fill), text_of(cell.beneath_glyph),
                           *style_tuple(cell.beneath), text_of(cell.glyph), *style_tuple(cell.style),
                           (cell.assigned.columns, cell.assigned.rows), int(cell.now), int(cell.motion))
        hooks.callables["blend"](value)
        set_glyph_bytes(hooks, cell.glyph, value.glyph)
        write_style(cell.style, value.foreground, value.background)

    return run(user, "paint hook blend", body)


def build_hook(owner, hook):
    """The native ArgandPaintHook for a PaintHook and the Hooks that must stay alive with it."""
    hooks = Hooks(owner, glyph=hook.glyph, fill=hook.fill, before=hook.before, after=hook.after,
                  blend=hook.blend)
    native = ffi.new("ArgandPaintHook *", {"replace": hook.replace, "repaint_us": hook.repaint_us,
                                       "user": hooks.handle})
    for name in ("glyph", "fill", "before", "after", "blend"):
        if getattr(hook, name) is not None:
            setattr(native, name, getattr(lib, f"argand_py_hook_{name}"))
    return native, hooks


class PaintHookMixin:
    """`Tree.set_paint_hook`."""

    def set_paint_hook(self, node, hook):
        """Install, change or clear (None) the paint hook of one node.

        The hook leaves measurement, layout, input and events with the
        component. The tree keeps the hook alive until the node is removed
        or the hook is replaced."""
        with self._lock:
            if hook is None:
                self._finish(self._call(lib.argand_tree_set_paint_hook, self._id(node), ffi.NULL))
                self.retain(node, "paint_hook")
                return
            native, hooks = build_hook(self, hook)
            self._finish(self._call(lib.argand_tree_set_paint_hook, self._id(node), native))
            self.retain(node, "paint_hook", hook, hooks, native)
