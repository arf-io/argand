"""Rows that may change while tables show them."""

from dataclasses import dataclass
from threading import RLock

from ._base import check, counted, ensure_abi
from .raw import ffi, lib


@dataclass(frozen=True)
class RowCell:
    """What one column of one row says. A plain string stands for a cell that looks as its row does."""
    text: str = ""
    #: Where it leads, or "".
    link: str = ""
    #: Its ink, and what lies under it. Transparent: as its row.
    foreground: tuple[int, int, int, int] = (0, 0, 0, 0)
    background: tuple[int, int, int, int] = (0, 0, 0, 0)


@dataclass(frozen=True)
class RowSourceView:
    rows: int
    #: Grows with every change.
    revision: int
    columns: int


class RowSource:
    """A source that holds its rows, for `TableOptions.source`. Only the cells that a write changes are drawn again.

    Several tables can show one source, also of different trees, all on one thread. A table keeps its source; closed,
    explicitly or as a context manager, the source leaves the table without rows."""

    def __init__(self, columns, rows=0, *, max_cell_bytes=0):
        ensure_abi()
        out = ffi.new("ArgandRowSource **")
        options = ffi.new("ArgandRowSourceOptions *", {"columns": columns, "rows": rows, "max_cell_bytes": max_cell_bytes})
        self._native, self._lock = ffi.NULL, RLock()
        check(lib.argand_row_source_create(ffi.NULL, options, out))
        self._native = ffi.gc(out[0], lib.argand_row_source_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand row source is closed")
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

    def write(self, first, rows):
        """Put rows in from the row `first` on, which is at most the count there is. Rows after the last are added.
        Every row is one string or `RowCell` per column. A refused call leaves the source as it was."""
        rows, keep = [list(row) for row in rows], []
        with self._lock:
            width = self.view().columns
            if any(len(row) != width for row in rows):
                raise ValueError("Every row needs one cell per column")

            def view(value):
                owner, native = counted(value)
                keep.append(owner)
                return native

            cells = [cell if isinstance(cell, RowCell) else RowCell(cell) for row in rows for cell in row]
            native = ffi.new("ArgandRowCell[]", [
                {"text": view(cell.text), "link": view(cell.link), "foreground": cell.foreground, "background": cell.background}
                for cell in cells])
            check(lib.argand_row_source_write(self._handle(), first, native if cells else ffi.NULL, len(cells)))

    def resize(self, rows):
        """Make the rows more, with empty ones, or fewer: the last ones go."""
        with self._lock:
            check(lib.argand_row_source_resize(self._handle(), rows))

    def view(self):
        """How many rows there are now, as a `RowSourceView`."""
        with self._lock:
            out = ffi.new("ArgandRowSourceView *")
            check(lib.argand_row_source_view(self._handle(), out))
            return RowSourceView(int(out.rows), int(out.revision), int(out.columns))
