"""One cell of a frame, copied out of the native view."""

from dataclasses import dataclass
from enum import IntFlag

from ._base import check, copy_view
from ._values import cell_point, rgba_tuple
from .raw import ffi, lib


class Letters(IntFlag):
    """How the letters of a glyph look, beside its two colors: any of these together, and `Letters(0)` for plain. A
    terminal shows those it knows, a window and a page draw them. A mark that is none of these is refused."""

    BOLD = lib.ARGAND_LETTERS_BOLD
    ITALIC = lib.ARGAND_LETTERS_ITALIC
    UNDERLINE = lib.ARGAND_LETTERS_UNDERLINE
    STRIKE = lib.ARGAND_LETTERS_STRIKE


@dataclass(frozen=True)
class Cell:
    glyph: str
    lead: tuple
    columns: int
    owner: int
    foreground: tuple
    background: tuple
    #: The address the glyph leads to, "" for none.
    link: str = ""
    #: How the glyph's letters look.
    letters: Letters = Letters(0)


@dataclass(frozen=True)
class LinkRun:
    """Cells side by side that lead to one address."""

    at: tuple
    columns: int
    address: str


def read_cell(frame, at):
    """The cell at (x, y) of a native ArgandFrame pointer."""
    result = ffi.new("ArgandCellView *")
    check(lib.argand_frame_cell(frame, ffi.new("ArgandCellPoint *", cell_point(at))[0], result))
    return cell_of(result)


def read_background(frame, at):
    """The ground of the cell at (x, y) of a native ArgandFrame pointer, and its owner."""
    result = ffi.new("ArgandCellBackground *")
    check(lib.argand_frame_background(frame, ffi.new("ArgandCellPoint *", cell_point(at))[0], result))
    return rgba_tuple(result.color), int(result.owner)


def cell_of(result):
    """A copy of what a native ArgandCellView pointer says."""
    return Cell(copy_view(result.glyph).decode("utf-8"), (result.lead.x, result.lead.y), result.glyph_columns,
                result.owner, rgba_tuple(result.style.foreground), rgba_tuple(result.style.background),
                copy_view(result.link).decode("ascii"), Letters(result.letters))


def read_links(frame):
    """The links of a native ArgandFrame pointer, in reading order."""
    run, out = ffi.new("ArgandLinkRun *"), []
    while lib.argand_frame_next_link(frame, run):
        out.append(LinkRun((run.at.x, run.at.y), int(run.columns), copy_view(run.address).decode("ascii")))
    return out
