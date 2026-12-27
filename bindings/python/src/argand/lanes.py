"""Lanes over time: a line for each thing that goes on, marks for when it did, one axis for all of them."""

from dataclasses import dataclass
from typing import Sequence

from ._base import check, counted
from ._values import cell_style, rgba
from .raw import ffi, lib
from .rows import RowSource

INTENT_LANES = lib.ARGAND_INTENT_LANES
_NONE = lib.ARGAND_LANES_NONE
_CLEAR = (0, 0, 0, 0)


@dataclass(frozen=True)
class Lane:
    name: str
    #: What its marks are filled with, unless they say otherwise. Transparent: as the style.
    ink: tuple[int, int, int, int] = _CLEAR


@dataclass(frozen=True)
class LaneMark:
    lane: int
    start: float
    #: None is a moment, shown as a diamond.
    end: float | None = None
    #: It has not ended yet: it goes on to the end of the view.
    open: bool = False
    label: str = ""
    #: Its filling and its letters. Transparent: as the lane, and dark or light by the filling.
    ground: tuple[int, int, int, int] = _CLEAR
    ink: tuple[int, int, int, int] = _CLEAR


@dataclass(frozen=True)
class LanesStyle:
    """Each style is (foreground, background). Anything left as None keeps the stock color."""
    axis: tuple | None = None
    names: tuple | None = None
    normal: tuple | None = None
    selected: tuple | None = None
    #: The filling of the marks of a lane without an ink.
    mark: tuple | None = None
    cursor: tuple | None = None

    def _native(self):
        native = ffi.new("ArgandLanesStyle *")
        native[0] = lib.argand_lanes_style_default()
        for name in ("axis", "names", "normal", "selected"):
            if getattr(self, name) is not None:
                setattr(native, name, ffi.new("ArgandCellStyle *", cell_style(*getattr(self, name)))[0])
        for name in ("mark", "cursor"):
            if getattr(self, name) is not None:
                setattr(native, name, ffi.new("ArgandRgba *", rgba(getattr(self, name)))[0])
        return native


@dataclass(frozen=True)
class LanesState:
    #: What is in view. Both zero: everything there is, also what is still to come.
    start: float = 0.0
    end: float = 0.0
    #: Where a line goes through all lanes, or None.
    cursor: float | None = None
    selected: int | None = None
    #: Lines scrolled off.
    first_line: int = 0

    def _native(self):
        return ffi.new("ArgandLanesState *", {
            "start": self.start, "end": self.end, "cursor": self.cursor or 0.0, "has_cursor": self.cursor is not None,
            "selected": _NONE if self.selected is None else self.selected, "first_line": self.first_line})


@dataclass(frozen=True)
class LanesView:
    state: LanesState
    #: What is in view, in numbers also when that is everything.
    start: float
    end: float
    #: What everything is.
    first: float
    last: float
    lanes: int
    marks: int
    lines: int
    visible_lines: int
    #: The mark under the pointer, or None.
    pointed: int | None


@dataclass(frozen=True)
class LanesEvent:
    #: lib.ARGAND_LANES_SELECTED, _ACTIVATED, _POINTED, _VIEWED, _CURSOR or _SCROLLED.
    kind: int
    #: Of the first three; None when the pointer went from a mark to an empty place.
    mark: int | None
    line: int
    start: float
    end: float


@dataclass(frozen=True)
class LanesOptions:
    lanes: Sequence[Lane] = ()
    marks: Sequence[LaneMark] = ()
    #: The marks as rows, in place of `marks`: the name of the lane, start, end, and if there is a fourth column, the label.
    #: An empty end is a moment, and "+" goes on.
    source: RowSource | None = None
    #: What everything reaches over at least. Both zero: from the first mark to the last.
    first: float = 0.0
    last: float = 0.0
    #: The numbers are seconds, and the axis says 0:42 and 2h 14m.
    time: bool = False
    #: When the end of everything is in view and later marks come, so are they.
    follow: bool = False
    #: No axis.
    bare: bool = False
    #: A line at the bottom about the mark under the pointer, or else the selected one.
    detail: bool = False
    #: Marks of a lane that overlap stand under one another, in up to so many lines.
    stack: int = 0
    name_columns: int = 0
    preferred_lines: int = 0
    ascii: bool = False
    style: LanesStyle | None = None
    #: None: everything in view and nothing selected, or as the mounted view stands.
    state: LanesState | None = None

    def _native(self, keep):
        def view(value):
            owner, native = counted(value)
            keep.append(owner)
            return native

        lanes = ffi.new("ArgandLane[]", [{"name": view(lane.name), "ink": rgba(lane.ink)} for lane in self.lanes])
        marks = ffi.new("ArgandLaneMark[]", [
            {"lane": mark.lane, "start": mark.start, "end": mark.start if mark.end is None else mark.end, "open": mark.open,
             "label": view(mark.label), "ground": rgba(mark.ground), "ink": rgba(mark.ink)} for mark in self.marks])
        style = ffi.NULL if self.style is None else self.style._native()
        state = ffi.NULL if self.state is None else self.state._native()
        keep.extend((lanes, marks, style, state))
        return ffi.new("ArgandLanesOptions *", {
            "lanes": lanes if len(lanes) else ffi.NULL, "lane_count": len(lanes),
            "marks": marks if len(marks) else ffi.NULL, "mark_count": len(marks),
            "source": ffi.NULL if self.source is None else self.source._handle(),
            "first": self.first, "last": self.last, "time": self.time, "follow": self.follow, "bare": self.bare,
            "detail": self.detail, "stack": self.stack, "name_columns": self.name_columns,
            "preferred_lines": self.preferred_lines, "ascii": self.ascii, "style": style, "state": state})


class LanesMixin:
    def mount_lanes(self, options, *, parent=None, enabled=True, focusable=True, hit_testable=True):
        """Mount lanes over time."""
        keep = []
        node = self._mount_stock(lib.argand_lanes_mount, parent, (enabled, focusable, hit_testable), options._native(keep))
        self.retain(node, "rows", *(() if options.source is None else (options.source,)))
        return node

    def configure_lanes(self, node, options):
        """Replace everything. With no state what is in view, the cursor and the selection stay."""
        keep = []
        self._update_stock(lib.argand_lanes_configure, node, options._native(keep))
        self.retain(node, "rows", *(() if options.source is None else (options.source,)))

    def set_lanes(self, node, state):
        """Replace the state without an event. A mark that is newly selected is brought into view."""
        self._update_stock(lib.argand_lanes_set, node, state._native()[0])

    def lanes(self, node):
        """What is in view and what there is, as a `LanesView`."""
        view = self._read_stock(lib.argand_lanes_view, node, ffi.new("ArgandLanesView *"))
        state = LanesState(view.state.start, view.state.end, view.state.cursor if view.state.has_cursor else None,
                           _index(view.state.selected), int(view.state.first_line))
        return LanesView(state, view.start, view.end, view.first, view.last, int(view.lanes), int(view.marks),
                         int(view.lines), int(view.visible_lines), _index(view.pointed))

    def lane_mark_place(self, node, mark):
        """Where a mark stands on the last published frame as (x, y, columns, rows) in the view, or None out of it."""
        with self._lock:
            visible, out = ffi.new("bool *"), ffi.new("ArgandCellRect *")
            check(lib.argand_lanes_place(self._handle(), self._id(node), mark, visible, out))
            return (out.origin.x, out.origin.y, out.size.columns, out.size.rows) if visible[0] else None

    def peek_lanes_event(self):
        """The lanes' event at the head of the intent queue as a `LanesEvent`, or None; it stays queued until `pop_intent`."""
        out = self._peek_stock(INTENT_LANES, lib.argand_lanes_event_decode, "ArgandLanesEvent *")
        return out and LanesEvent(int(out.kind), _index(out.mark), int(out.line), out.start, out.end)


def _index(value):
    return None if value == _NONE else int(value)


__all__ = ["INTENT_LANES", "Lane", "LaneMark", "LanesEvent", "LanesOptions", "LanesState", "LanesStyle", "LanesView"]
