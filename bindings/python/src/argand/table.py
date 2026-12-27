"""A pinned header over literal rows or a page of a larger table."""

from dataclasses import dataclass, field
from enum import IntEnum
from typing import Sequence

from ._base import check, counted
from ._values import rgba
from .raw import ffi, lib
from .rows import RowSource
from .skin import ControlStyle

INTENT_TABLE = lib.ARGAND_INTENT_TABLE


class TableOrder(IntEnum):
    UNSORTED = lib.ARGAND_TABLE_UNSORTED
    ASCENDING = lib.ARGAND_TABLE_ASCENDING
    DESCENDING = lib.ARGAND_TABLE_DESCENDING


class TableKind(IntEnum):
    """What the cells of a column hold, and so how they look and sort. A cell that holds anything else is shown as it is."""
    TEXT = lib.ARGAND_TABLE_KIND_TEXT
    NUMBER = lib.ARGAND_TABLE_KIND_NUMBER
    #: A count of seconds, shown as 0:42, 3:07 or 5d 02:14:09.
    TIME = lib.ARGAND_TABLE_KIND_TIME
    BAR = lib.ARGAND_TABLE_KIND_BAR
    #: Numbers with spaces between, the last of them as small columns.
    SPARKLINE = lib.ARGAND_TABLE_KIND_SPARKLINE
    #: The name of one of `TableOptions.states`.
    STATE = lib.ARGAND_TABLE_KIND_STATE


@dataclass(frozen=True)
class TableColumn:
    title: str
    width: int = 0
    unsortable: bool = False
    #: Where the title and the cells sit: lib.ARGAND_ALIGN_START, CENTER or END. Numbers go at the end.
    align: int = lib.ARGAND_ALIGN_START
    #: Cells kept after the decimal point of a column aligned to the end, so that points stand under one another.
    decimals: int = 0
    #: Literal rows sort by the number in the cell. Cells without one come last.
    numeric: bool = False
    kind: TableKind = TableKind.TEXT
    #: What an empty and a full bar stand for, and the lowest and highest small column. Both zero: 0 and 1 for a bar, the
    #: least and greatest number of the cell for a sparkline.
    minimum: float = 0.0
    maximum: float = 0.0
    #: Of its cells, unless a cell has its own. Transparent: as the row.
    ink: tuple[int, int, int, int] = (0, 0, 0, 0)
    #: A column that shares the width left over gets at least so many cells.
    least: int = 0
    #: Zero: always there. When the columns do not fit, the one with the greatest number is left out first.
    hide: int = 0


@dataclass(frozen=True)
class TableStateMark:
    """A state that a cell of a `TableKind.STATE` column can name."""
    name: str
    #: Before the name, one glyph, or "". It stands alone where there is no room for both.
    mark: str = ""
    ink: tuple[int, int, int, int] = (0, 0, 0, 0)


@dataclass(frozen=True)
class TableEvent:
    kind: int
    #: A row for `lib.ARGAND_TABLE_SELECTED` and `_SCROLLED`, a column for `_SORTED` and `_RESIZED`, and how many columns
    #: are scrolled off for `_MOVED_SIDEWAYS`.
    index: int
    order: TableOrder
    column: int
    width: int


@dataclass(frozen=True)
class TablePage:
    row_count: int
    start: int = 0


@dataclass(frozen=True)
class TableState:
    selected: int | None = None
    first_row: int = 0
    order: TableOrder = TableOrder.UNSORTED
    sort_column: int = 0
    #: With `select_cells`: of the selected cell.
    column: int = 0
    #: With `sideways`: how many columns after the pinned ones are scrolled off.
    first_column: int = 0

    def _native(self):
        return ffi.new("ArgandTableState *", {
            "selected": lib.ARGAND_TABLE_NONE if self.selected is None else self.selected,
            "first_row": self.first_row,
            "sort": {"order": self.order, "column": self.sort_column},
            "column": self.column, "first_column": self.first_column,
        })


@dataclass(frozen=True)
class TableView:
    state: TableState
    first_row: int
    visible_rows: int
    #: How many there are now.
    rows: int = 0
    #: The rows of `source` are still being put in order: they stand as before.
    sorting: bool = False


@dataclass(frozen=True)
class TableOptions:
    columns: Sequence[TableColumn]
    rows: Sequence[Sequence[str]] = field(default_factory=tuple)
    page: TablePage | None = None
    state: TableState | None = None
    style: ControlStyle | None = None
    preferred_rows: int = 0
    max_columns: int = 0
    max_loaded_rows: int = 0
    max_cell_bytes: int = 0
    ascii: bool = False
    #: A mark at the right edge says which rows are in view.
    position: bool = False
    #: Where each cell leads, in the shape of `rows`; "" for nowhere.
    links: Sequence[Sequence[str]] | None = None
    #: Text of a cell that leads somewhere, outside the selected row. Transparent: as its row.
    link_foreground: tuple[int, int, int, int] = (0, 0, 0, 0)
    #: How the letters of the headings look, `argand.Letters`.
    header_letters: int = 0
    #: Gives the rows in place of `rows`, `links` and `page`. The table shows its first columns, and none once it is closed.
    source: RowSource | None = None
    #: With `source`: when the last row is in view and rows are added, so are they.
    follow: bool = False
    #: What the state columns name.
    states: Sequence[TableStateMark] = ()
    #: Select one cell of a row. Left and Right go to the next column.
    select_cells: bool = False
    #: Columns that do not fit keep their width and are scrolled, but the first `pinned_columns`.
    sideways: bool = False
    pinned_columns: int = 0
    #: A drag on the end of a heading changes the width of its column.
    resizable: bool = False
    bare: bool = False
    """No headings: one column, a source and follow make a list or a log."""

    def _native(self, keep):
        width = len(self.columns)
        if any(len(row) != width for row in self.rows):
            raise ValueError("Every row needs one cell per column")
        if self.links is not None and (len(self.links) != len(self.rows) or any(len(row) != width for row in self.links)):
            raise ValueError("links has the shape of rows")

        def view(value):
            owner, native = counted(value)
            keep.append(owner)
            return native

        columns = ffi.new("ArgandTableColumn[]", [
            {"title": view(column.title), "columns": column.width, "unsortable": column.unsortable,
             "align": column.align, "decimals": column.decimals, "numeric": column.numeric,
             "kind": column.kind, "minimum": column.minimum, "maximum": column.maximum, "ink": rgba(column.ink),
             "least": column.least, "hide": column.hide}
            for column in self.columns
        ])
        cells = ffi.new("ArgandByteView[]", [view(cell) for row in self.rows for cell in row])
        links = ffi.NULL if self.links is None else ffi.new("ArgandByteView[]", [view(to) for row in self.links for to in row])
        native_style = ffi.NULL
        if self.style is not None:
            style = self.style._native()
            native_style = ffi.new("ArgandTableStyle *", {
                "header": style.focused, "normal": style.normal, "selected": style.engaged, "width": style.width,
            })
        state = self.state._native() if self.state is not None else ffi.NULL
        states = ffi.new("ArgandTableStateMark[]", [
            {"name": view(given.name), "mark": view(given.mark), "ink": rgba(given.ink)} for given in self.states])
        keep.extend((columns, cells, links, native_style, state, states))
        return ffi.new("ArgandTableOptions *", {
            "columns": columns, "column_count": width, "cells": cells if len(cells) else ffi.NULL, "links": links, "cell_count": len(cells),
            "row_count": self.page.row_count if self.page is not None else len(self.rows),
            "paged": self.page is not None, "page_start": self.page.start if self.page is not None else 0,
            "state": state, "style": native_style, "preferred_rows": self.preferred_rows,
            "max_columns": self.max_columns, "max_loaded_rows": self.max_loaded_rows,
            "max_cell_bytes": self.max_cell_bytes, "ascii": self.ascii, "position": self.position,
            "link_foreground": self.link_foreground, "header_letters": self.header_letters,
            "source": ffi.NULL if self.source is None else self.source._handle(), "follow": self.follow,
            "states": states if len(states) else ffi.NULL, "state_count": len(states), "select_cells": self.select_cells,
            "sideways": self.sideways, "pinned_columns": self.pinned_columns, "resizable": self.resizable, "bare": self.bare,
        })


class TableMixin:
    def mount_table(self, options, *, parent=None, enabled=True, focusable=True, hit_testable=True):
        """Mount a table. A page supplies only a range of its display rows."""
        keep = []
        node = self._mount_stock(lib.argand_table_mount, parent, (enabled, focusable, hit_testable), options._native(keep))
        self._keep_rows(node, options)
        return node

    def configure_table(self, node, options):
        """Replace the rows or supply another page, keeping the node and focus."""
        keep = []
        self._update_stock(lib.argand_table_configure, node, options._native(keep))
        self._keep_rows(node, options)

    def _keep_rows(self, node, options):
        self.retain(node, "rows", *(() if options.source is None else (options.source,)))

    def table_row(self, node, index):
        """Which row of the literal data, or of the source, a display index is now: what an event's index stands for once
        the table has sorted."""
        return int(self._read_stock_with(lib.argand_table_row, node, index, ffi.new("uint32_t *"))[0])

    def resize_table_column(self, node, column, width):
        """The width of a column, as a person's drag gives it. Zero goes back to what it was configured with."""
        self._update_stock(lib.argand_table_resize, node, column, width)

    def table_widths(self, node, count):
        """How wide the first `count` columns are on the last published frame. Zero is one that is not there."""
        with self._lock:
            out = ffi.new("uint32_t[]", max(count, 1))
            check(lib.argand_table_widths(self._handle(), self._id(node), out, count))
            return tuple(out[0:count])

    def peek_table_event(self):
        """The table event at the head of the intent queue as a `TableEvent`, or None; it stays queued until `pop_intent`."""
        out = self._peek_stock(INTENT_TABLE, lib.argand_table_event_decode, "ArgandTableEvent *")
        return out and TableEvent(int(out.kind), int(out.index), TableOrder(out.order), int(out.column), int(out.width))

    def table(self, node):
        """Read the state and the row range in the last published frame."""
        view = self._read_stock(lib.argand_table_view, node, ffi.new("ArgandTableView *"))
        selected = None if view.state.selected == lib.ARGAND_TABLE_NONE else int(view.state.selected)
        state = TableState(selected, int(view.state.first_row), TableOrder(view.state.sort.order), int(view.state.sort.column),
                           int(view.state.column), int(view.state.first_column))
        return TableView(state, int(view.first_row), int(view.visible_rows), int(view.rows), bool(view.sorting))

    def set_table(self, node, state):
        """Replace the table state without emitting an intent."""
        self._update_stock(lib.argand_table_set, node, state._native()[0])
