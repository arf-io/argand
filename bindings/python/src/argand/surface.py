"""Owned frames, surface views with taps, and frame post-processing.

`OffscreenFrame` owns a native frame and is closed explicitly or by its
context manager. A `Surface` is a clipped view that borrows a frame; a
`SurfaceTap` is offered every glyph and fill written through a view, or any
view derived from it, before clipping and blending. A tap callback receives
a plain mutable record and can change what is drawn or clear `keep`.
"""

from dataclasses import dataclass
from threading import RLock

from ._base import check, counted, ensure_abi
from ._bridge import Call, CallbackOwner, Hooks, run
from ._cells import read_background, read_cell, read_links
from ._values import cell_point, cell_size, rgba, rgba_tuple, style_tuple, text_of, write_rgba, write_style
from .paint import set_glyph_bytes
from .raw import ffi, lib


@dataclass
class TapGlyph:
    """A glyph about to be written through a tapped surface. `position` is relative to the tap origin."""

    position: tuple
    glyph: str
    columns: int
    foreground: tuple
    background: tuple
    owner: int
    keep: bool = True


@dataclass
class TapFill:
    bounds: tuple
    color: tuple
    owner: int
    keep: bool = True


@dataclass
class TapBlend:
    """One cell a write is about to change, offered to a tap's compositor after the glyph and fill
    callbacks. Set `glyph`, `foreground` and `background` to what the cell holds afterwards; they are
    stored exactly."""

    position: tuple
    fill: bool
    beneath_glyph: str
    beneath_foreground: tuple
    beneath_background: tuple
    glyph: str
    foreground: tuple
    background: tuple
    owner: int


@dataclass(frozen=True)
class SurfaceTap:
    glyph: object = None
    fill: object = None
    blend: object = None
    origin: tuple = (0, 0)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_tap_glyph(user, glyph, keep):
    def body(hooks):
        foreground, background = style_tuple(glyph.style)
        value = TapGlyph((glyph.position.x, glyph.position.y), text_of(glyph.glyph), glyph.columns,
                         foreground, background, int(glyph.owner))
        before = value.glyph
        hooks.callables["glyph"](value)
        glyph.position.x, glyph.position.y = value.position
        glyph.columns = value.columns
        write_style(glyph.style, value.foreground, value.background)
        glyph.owner = value.owner
        if value.glyph != before:
            set_glyph_bytes(hooks, glyph.glyph, value.glyph)
        keep[0] = value.keep

    return run(user, "surface tap glyph", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_tap_fill(user, fill, keep):
    def body(hooks):
        bounds = fill.bounds
        value = TapFill((bounds.origin.x, bounds.origin.y, bounds.size.columns, bounds.size.rows),
                        rgba_tuple(fill.color), int(fill.owner))
        hooks.callables["fill"](value)
        bounds.origin.x, bounds.origin.y, bounds.size.columns, bounds.size.rows = value.bounds
        write_rgba(fill.color, value.color)
        fill.owner = value.owner
        keep[0] = value.keep

    return run(user, "surface tap fill", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_tap_blend(user, cell):
    def body(hooks):
        value = TapBlend((cell.position.x, cell.position.y), bool(cell.fill), text_of(cell.beneath_glyph),
                         *style_tuple(cell.beneath), text_of(cell.glyph), *style_tuple(cell.style),
                         int(cell.owner))
        hooks.callables["blend"](value)
        set_glyph_bytes(hooks, cell.glyph, value.glyph)
        write_style(cell.style, value.foreground, value.background)

    return run(user, "surface tap blend", body)


@dataclass(frozen=True)
class FrameColor:
    """One color of a finished frame, offered to a color map."""

    cell: tuple
    foreground: bool
    color: tuple


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_frame_color_map(user, color, out):
    def body(hooks):
        value = FrameColor((color.cell.x, color.cell.y), bool(color.foreground), rgba_tuple(color.color))
        write_rgba(out[0], hooks.callables["map"](value))

    return run(user, "frame color map", body)


class _FrameApi:
    """Cell access shared by an owned frame and the frame a post-process edits."""

    def _frame(self):
        raise NotImplementedError

    def _scope(self):
        return Call()

    @property
    def size(self):
        result = lib.argand_frame_size(self._frame())
        return result.columns, result.rows

    def cell(self, at):
        return read_cell(self._frame(), at)

    @property
    def links(self):
        """The frame's links as `LinkRun`s, in reading order."""
        return read_links(self._frame())

    def picture(self, at):
        """The `argand.picture.PicturePlace` of the cell at (x, y), or None where it shows no picture."""
        from .picture import read_picture
        return read_picture(self._frame(), at)

    def copy(self):
        """An `OffscreenFrame` of its own, with the links and the pictures."""
        return OffscreenFrame._copy(self._frame())

    def background(self, at):
        return read_background(self._frame(), at)

    def set_glyph(self, lead, glyph, columns, foreground, background=(0, 0, 0, 0), owner=0):
        owner_bytes, view = counted(glyph)
        style = {"foreground": rgba(foreground), "background": rgba(background)}
        check(lib.argand_frame_set_glyph(self._frame(), ffi.new("ArgandCellPoint *", cell_point(lead))[0], view, columns,
                                     style, owner))

    def link(self, address):
        """What is written from here on leads to an address, until the next call; "" ends it."""
        owner, view = counted(address)
        check(lib.argand_frame_link(self._frame(), view))

    def letters(self, letters):
        """What is written from here on has these `Letters`, until the next call; `Letters(0)` is plain again."""
        check(lib.argand_frame_letters(self._frame(), letters))

    def clear_glyph(self, at):
        check(lib.argand_frame_clear_glyph(self._frame(), ffi.new("ArgandCellPoint *", cell_point(at))[0]))

    def map_colors(self, color_map):
        """Rewrite the foreground of every glyph and the background of every cell through
        `color_map(FrameColor) -> color`. A failure leaves the frame as it was."""
        scope = Call()
        hooks = scope.hooks(map=color_map)
        scope._finish(lib.argand_frame_map_colors(self._frame(), lib.argand_py_frame_color_map, hooks.handle))

    def rows(self):
        """The glyphs of every row, a space for each empty cell."""
        columns, rows = self.size
        return ["".join(self.cell((x, y)).glyph or " " for x in range(columns)) for y in range(rows)]


class OffscreenFrame(_FrameApi):
    """An owned native frame."""

    def __init__(self, columns, rows):
        ensure_abi()
        out = ffi.new("ArgandFrame **")
        check(lib.argand_frame_create(ffi.NULL, cell_size((columns, rows)), out))
        self._init(out[0])

    @classmethod
    def _adopt(cls, native):
        frame = cls.__new__(cls)
        frame._init(native)
        return frame

    @classmethod
    def _copy(cls, native):
        out = ffi.new("ArgandFrame **")
        check(lib.argand_frame_copy(ffi.NULL, native, out))
        return cls._adopt(out[0])

    def _init(self, native):
        self._native = ffi.gc(native, lib.argand_frame_destroy)
        self._lock = RLock()

    def _frame(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand frame is closed")
        return self._native

    def resize(self, columns, rows):
        check(lib.argand_frame_resize(self._frame(), ffi.new("ArgandCellSize *", cell_size((columns, rows)))[0]))

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._frame()
        return self

    def __exit__(self, *_):
        self.close()


class FrameEdit(_FrameApi):
    """The frame a post-process may change. It expires when the callback returns."""

    def __init__(self, native):
        self._native = native

    def _frame(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand frame edit expired")
        return self._native

    def _expire(self):
        self._native = ffi.NULL


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_post_process(user, frame, now, motion):
    def body(hooks):
        edit = FrameEdit(frame)
        try:
            hooks.callables["process"](edit, int(now), int(motion))
        finally:
            edit._expire()

    return run(user, "post-process", body)


class PostProcessMixin:
    """`Tree.set_post_process`."""

    def set_post_process(self, process):
        """Run `process(frame, now, motion)` on each frame a publish has painted, before it becomes the
        published frame (palette reduction, a tint, a dim). None clears it. A failure fails the publish
        and keeps the last frame."""
        with self._lock:
            if process is None:
                self._finish(self._call(lib.argand_tree_set_post_process, ffi.NULL, ffi.NULL))
                self._tree_retained.pop("post_process", None)
                return
            hooks = Hooks(self, process=process)
            self._finish(self._call(lib.argand_tree_set_post_process, lib.argand_py_post_process, hooks.handle))
            self._tree_retained["post_process"] = hooks


class Surface(CallbackOwner):
    """A clipped view onto a frame. Views borrow their frame and parent, which this object keeps alive.

    Writes obey the clip and mask; a tap, when given at the root, sees every write through the view and
    its children."""

    def __init__(self):
        raise TypeError("use Surface.root")

    @classmethod
    def root(cls, frame, *, tap=None):
        surface = cls.__new__(cls)
        surface._init_callbacks()
        surface._frame_owner = frame
        surface._parent = None
        surface._native = ffi.new("ArgandSurfaceView *")
        check(lib.argand_surface_root(frame._frame(), surface._native))
        surface._tap = None
        if tap is not None:
            hooks = Hooks(surface, glyph=tap.glyph, fill=tap.fill, blend=tap.blend)
            record = ffi.new("ArgandSurfaceTap *", {"user": hooks.handle, "origin": cell_point(tap.origin)})
            for name in ("glyph", "fill", "blend"):
                if getattr(tap, name) is not None:
                    setattr(record, name, getattr(lib, f"argand_py_tap_{name}"))
            surface._tap = (tap, hooks, record)
            surface._native.tap = record
        return surface

    def child(self, placement):
        """A view at (x, y, columns, rows), parent-local. It inherits the tap."""
        child = Surface.__new__(Surface)
        child._init_callbacks()
        child._frame_owner = self._frame_owner
        child._parent = self
        child._native = ffi.new("ArgandSurfaceView *")
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(placement[:2]), "size": cell_size(placement[2:])})
        check(lib.argand_surface_child(self._native, rect[0], ffi.NULL, child._native))
        child._tap = None
        # The tap's callbacks report to the root's failures.
        child._failures = self._root()._failures
        child._scratch = self._root()._scratch
        return child

    def _root(self):
        return self._parent._root() if self._parent is not None else self

    def fill(self, bounds, color, owner=0):
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        self._finish(lib.argand_surface_fill(self._native, rect[0], rgba(color), owner))

    def glyph(self, at, glyph, columns, foreground, background=(0, 0, 0, 0), owner=0):
        glyph_owner, view = counted(glyph)
        style = {"foreground": rgba(foreground), "background": rgba(background)}
        self._finish(lib.argand_surface_glyph(self._native, ffi.new("ArgandCellPoint *", cell_point(at))[0], view,
                                          columns, style, owner))

    def link(self, address):
        """What is written into the frame from here on leads to an address, until the next call; "" ends it."""
        owner, view = counted(address)
        self._finish(lib.argand_surface_link(self._native, view))

    def letters(self, letters):
        """What is written into the frame from here on has these `Letters`, until the next call; `Letters(0)` is plain
        again."""
        self._finish(lib.argand_surface_letters(self._native, letters))

    def picture(self, bounds, picture, options=None, owner=0):
        """Draw an `argand.picture.Picture` over (x, y, columns, rows), as a `PicturePaint` says. Where it is clear, what
        is beneath stays."""
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        native = options._native() if options is not None else ffi.NULL
        self._finish(lib.argand_surface_picture(self._native, rect[0], picture._handle(), native, owner))

    def fill_gradient(self, bounds, fill):
        """Color (x, y, columns, rows) as an `argand.gradient.GradientFill` says. What is refused changes nothing."""
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        keep = []
        self._finish(lib.argand_surface_fill_gradient(self._native, rect[0], fill._native(keep)))

    def glass(self, bounds, glass, owner=0):
        """Lay an `argand.glass.Glass` over (x, y, columns, rows). With the owner zero each cell keeps the one it has."""
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        self._finish(lib.argand_surface_glass(self._native, rect[0], ffi.new("ArgandGlass *", glass._record()), owner))

    def blend_fill(self, bounds, color, composite=None, owner=0):
        """Lay one color over (x, y, columns, rows) as an `argand.blend.Composite` says. None is normal, in linear light."""
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        options = ffi.new("ArgandCompositeOptions *", composite._record()) if composite is not None else ffi.NULL
        self._finish(lib.argand_surface_blend_fill(self._native, rect[0], ffi.new("ArgandRgba *", rgba(color))[0], options, owner))

    def blend_cells(self, bounds, cells, composite=None, owner=0):
        """Lay cells (`argand.shade.ShadeCell`), row by row, over (x, y, columns, rows). The cell after a wide character
        gives only its background."""
        if len(cells) != bounds[2] * bounds[3]:
            raise ValueError(f"{bounds[2]} by {bounds[3]} cells are not {len(cells)}")
        rect = ffi.new("ArgandCellRect *", {"origin": cell_point(bounds[:2]), "size": cell_size(bounds[2:])})
        keep = []
        native = ffi.new("ArgandShadeCell[]", max(1, len(cells)))
        for index, cell in enumerate(cells):
            native[index] = cell._native(keep)
        options = ffi.new("ArgandCompositeOptions *", composite._record()) if composite is not None else ffi.NULL
        self._finish(lib.argand_surface_blend_cells(self._native, rect[0], native, options, owner))

    def erase_glyph(self, at):
        self._finish(lib.argand_surface_erase_glyph(self._native, ffi.new("ArgandCellPoint *", cell_point(at))[0]))

    @property
    def clip(self):
        """The effective clip in frame coordinates as (x, y, columns, rows)."""
        out = ffi.new("ArgandCellRect *")
        check(lib.argand_surface_clip(self._native, out))
        return out.origin.x, out.origin.y, out.size.columns, out.size.rows

    def coverage(self, at):
        out = ffi.new("double *")
        check(lib.argand_surface_coverage(self._native, ffi.new("ArgandCellPoint *", cell_point(at))[0], out))
        return out[0]
