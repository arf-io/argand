"""One cell of a frame, copied out of the native view."""

from dataclasses import dataclass

from ._base import check, copy_view
from ._values import cell_point, rgba_tuple
from .raw import ffi, lib


@dataclass(frozen=True)
class Cell:
    glyph: str
    lead: tuple
    columns: int
    owner: int
    foreground: tuple
    background: tuple


def read_cell(frame, at):
    """The cell at (x, y) of a native ArgandFrame pointer."""
    result = ffi.new("ArgandCellView *")
    check(lib.argand_frame_cell(frame, ffi.new("ArgandCellPoint *", cell_point(at))[0], result))
    return Cell(copy_view(result.glyph).decode("utf-8"), (result.lead.x, result.lead.y), result.glyph_columns,
                result.owner, rgba_tuple(result.style.foreground), rgba_tuple(result.style.background))
