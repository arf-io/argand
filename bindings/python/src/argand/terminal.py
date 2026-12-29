"""The screen of a program that runs in a pseudoterminal, and a view of it. Neither starts a program or opens anything."""

from dataclasses import dataclass
from threading import RLock

from ._base import check, copy_view, counted, ensure_abi
from ._cells import Cell, cell_of
from ._values import cell_style, rgba, rgba_tuple
from .input import Input
from .raw import ffi, lib

INTENT_TERMINAL = lib.ARGAND_INTENT_TERMINAL
_END = lib.ARGAND_TERMINAL_END


@dataclass(frozen=True)
class TerminalColorScheme:
    """What the program's colors are. None is stock: ink of 220, 220, 220, no ground, a cursor in the ink."""
    foreground: tuple | None = None
    #: Of a cell the program gave no ground. None: what lies under it shows.
    background: tuple | None = None
    cursor: tuple | None = None
    #: The colors 0 to 255 by number, as many as are given.
    palette: tuple = ()

    def _native(self, keep):
        palette = ffi.new("ArgandRgba[]", [rgba(color) for color in self.palette])
        keep.append(palette)
        clear = (0, 0, 0, 0)
        return {"foreground": rgba(self.foreground or clear), "background": rgba(self.background or clear),
                "cursor": rgba(self.cursor or clear), "palette": palette if self.palette else ffi.NULL,
                "palette_count": len(self.palette)}


@dataclass(frozen=True)
class TerminalInfo:
    size: tuple[int, int]
    #: Lines are counted from the first the program ever wrote. The screen begins at `top`, and what was scrolled out of it
    #: is kept from `first` on. A resize to other columns gives the lines new, higher numbers.
    first: int
    top: int
    #: On the screen.
    cursor: tuple[int, int]
    cursor_visible: bool
    cursor_blinks: bool
    #: lib.ARGAND_TERMINAL_CURSOR_BLOCK, _UNDERLINE or _BAR.
    cursor_shape: int
    cursor_color: tuple
    #: A program that uses the whole screen has the alternate one.
    alternate: bool
    #: The program is in the middle of a picture and asks to wait with showing it.
    updating: bool
    bracketed_paste: bool
    focus_events: bool
    #: On the alternate screen the wheel is sent as arrow keys.
    wheel_keys: bool
    #: What of the mouse the program asked for: lib.ARGAND_TERMINAL_MOUSE_NONE and up.
    mouse: int
    title: str
    #: The folder the program is in as it says so: an address such as file://host/path.
    directory: str
    bells: int
    #: What the program last asked to copy, and how often it did.
    copied: str
    copies: int
    #: Grows with every change.
    revision: int


@dataclass(frozen=True)
class TerminalLine:
    #: That of the terminal when the line last changed.
    revision: int
    #: How many cells are in use, from the first on.
    columns: int
    #: The next line goes on with this one.
    wraps: bool


@dataclass(frozen=True)
class TerminalRange:
    """From one cell up to and without another, in reading order, or with `block` the columns between two on every line."""
    first_line: int
    first_column: int
    #: This line belongs to it, up to and without this column.
    last_line: int
    last_column: int
    block: bool = False

    def _native(self):
        return ffi.new("ArgandTerminalRange *", {
            "first_line": self.first_line, "last_line": self.last_line, "first_column": self.first_column,
            "last_column": self.last_column, "block": self.block})


class Terminal:
    """A terminal without a program: its bytes go in with `write`, cells come out, and what a person types comes out of
    `output` as the bytes the program expects. Read and write the pseudoterminal yourself. It needs no tree; `TerminalView`
    shows it in one. All on one thread at a time."""

    def __init__(self, columns=80, rows=24, *, scrollback=lib.ARGAND_TERMINAL_SCROLLBACK, width=(0, 0), colors=None,
                 ignore_copies=False):
        """Keep `scrollback` lines above the screen. `width` is an (ambiguous, emoji) policy, zero for one and two columns.
        With `ignore_copies` the program may not hand over text to copy."""
        ensure_abi()
        keep, out = [], ffi.new("ArgandTerminal **")
        options = ffi.new("ArgandTerminalOptions *", {
            "size": {"columns": columns, "rows": rows}, "scrollback": scrollback or lib.ARGAND_TERMINAL_NO_SCROLLBACK,
            "widths": {"ambiguous": width[0], "emoji": width[1]}, "colors": (colors or TerminalColorScheme())._native(keep),
            "ignore_copies": ignore_copies})
        self._native, self._lock = ffi.NULL, RLock()
        check(lib.argand_terminal_create(ffi.NULL, options, out))
        self._native = ffi.gc(out[0], lib.argand_terminal_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand terminal is closed")
        return self._native

    def close(self):
        """Let go of the screen. A view that shows it is empty then."""
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def write(self, data):
        """What the program wrote, cut wherever it was cut."""
        with self._lock:
            owner, view = counted(data)
            check(lib.argand_terminal_write(self._handle(), view, ffi.NULL))

    def resize(self, columns, rows):
        """Give the screen another size; tell the program's pseudoterminal yourself."""
        with self._lock:
            check(lib.argand_terminal_resize(self._handle(), {"columns": columns, "rows": rows}))

    def set_colors(self, colors):
        """Other colors, also for what is on the screen. What the program set itself is forgotten."""
        keep = []
        with self._lock:
            check(lib.argand_terminal_set_colors(self._handle(), ffi.new("ArgandTerminalColorScheme *", colors._native(keep))))

    def reset(self):
        """As new, in the size and the colors it has. The lines above the screen go too."""
        with self._lock:
            check(lib.argand_terminal_reset(self._handle()))

    def info(self):
        """What there is beside the cells, as a `TerminalInfo`."""
        with self._lock:
            out = ffi.new("ArgandTerminalInfo *")
            check(lib.argand_terminal_info(self._handle(), out))
            return TerminalInfo(
                (out.size.columns, out.size.rows), out.first, out.top, (out.cursor.x, out.cursor.y), out.cursor_visible,
                out.cursor_blinks, out.cursor_shape, rgba_tuple(out.cursor_color), out.alternate, out.updating,
                out.bracketed_paste, out.focus_events, out.wheel_keys, out.mouse, _text(out.title), _text(out.directory),
                out.bells, _text(out.copied), out.copies, out.revision)

    def line(self, line):
        """How a line that is kept or on the screen is, as a `TerminalLine`."""
        with self._lock:
            out = ffi.new("ArgandTerminalLine *")
            check(lib.argand_terminal_line(self._handle(), line, out))
            return TerminalLine(out.revision, out.columns, out.wraps)

    def cell(self, line, column) -> Cell:
        """A cell as it is to be drawn, its colors resolved. One without a glyph is empty. The cursor is not in it."""
        with self._lock:
            out = ffi.new("ArgandCellView *")
            check(lib.argand_terminal_cell(self._handle(), line, column, out))
            return cell_of(out)

    def text(self, range):
        """The text in a `TerminalRange`, wrapped lines as one."""
        with self._lock:
            native, count = range._native(), ffi.new("size_t *")
            check(lib.argand_terminal_text(self._handle(), native, ffi.NULL, 0, count))
            text = ffi.new("char[]", max(count[0], 1))
            check(lib.argand_terminal_text(self._handle(), native, text, count[0], count))
            return ffi.buffer(text, count[0])[:].decode("utf-8")

    def event(self, event):
        """An `Input` as the bytes the program expects now; a pointer is on the screen's cells. Whether the program has a use
        for it. Give a key its text: without one a key that types a character is not used, and its text comes by itself."""
        if not isinstance(event, Input):
            raise TypeError("event must be an Input")
        with self._lock:
            keep, native, key_text = event._native(0)
            return self._event(native, key_text)

    def focus(self, gained):
        """The program's terminal has the focus now, or lost it. Whether the program asked to be told."""
        with self._lock:
            kind = lib.ARGAND_EVENT_FOCUS_GAIN if gained else lib.ARGAND_EVENT_FOCUS_LOSS
            return self._event(ffi.new("ArgandEvent *", {"kind": kind}), counted(b"")[1])

    def _event(self, native, key_text):
        used = ffi.new("bool *")
        check(lib.argand_terminal_event(self._handle(), native, key_text, used))
        return used[0]

    @property
    def output(self):
        """The bytes that wait to be written to the program: what was typed, and answers to its questions."""
        with self._lock:
            return copy_view(lib.argand_terminal_output(self._handle()))

    def sent(self, count):
        """The first `count` bytes of `output` were written and go."""
        with self._lock:
            check(lib.argand_terminal_sent(self._handle(), count))


@dataclass(frozen=True)
class TerminalView:
    """How a terminal is shown. It takes the keys, text, pastes and the pointer to the program, and lets a person scroll,
    select and copy."""
    terminal: Terminal
    #: Preferred by layout, (columns, rows). None: the size of a fixed terminal, else 80 by 24.
    preferred: tuple[int, int] | None = None
    #: The terminal keeps its size, and what has no room is cut off. Otherwise it gets the size of the view: compare
    #: `Terminal.info().size` after a publication and tell the pseudoterminal.
    fixed: bool = False
    read_only: bool = False
    #: Tab goes on to the next element in place of the program.
    tab_leaves: bool = False
    #: The cursor never blinks.
    steady: bool = False
    #: (foreground, background) of what is selected. None is stock.
    selected: tuple | None = None

    def _native(self):
        if not isinstance(self.terminal, Terminal):
            raise TypeError("terminal must be a Terminal")
        columns, rows = self.preferred or (0, 0)
        clear = (0, 0, 0, 0)
        return ffi.new("ArgandTerminalViewOptions *", {
            "terminal": self.terminal._handle(), "preferred": {"columns": columns, "rows": rows}, "fixed": self.fixed,
            "read_only": self.read_only, "tab_leaves": self.tab_leaves, "steady": self.steady,
            "selected": cell_style(*(self.selected or (clear, clear)))})


@dataclass(frozen=True)
class TerminalShown:
    size: tuple[int, int]
    #: The first line shown.
    line: int
    #: It shows the screen, and stays with it.
    follows: bool
    selection: TerminalRange | None


@dataclass(frozen=True)
class TerminalEvent:
    #: lib.ARGAND_TERMINAL_VIEW_OUTPUT, _SCROLLED or _SELECTED.
    kind: int
    #: Scrolled: the first line shown now, None when it follows the screen.
    line: int | None
    #: The bytes that wait for the program, or that are selected.
    count: int


class TerminalMixin:
    def mount_terminal(self, view, *, parent=None, enabled=True, focusable=True, hit_testable=True):
        """Mount a `TerminalView`."""
        node = self._mount_stock(lib.argand_terminal_view_mount, parent, (enabled, focusable, hit_testable), view._native())
        self.retain(node, "terminal", view.terminal)
        return node

    def configure_terminal(self, node, view):
        """Replace the options. With the same terminal the place and the selection stay."""
        self._update_stock(lib.argand_terminal_view_configure, node, view._native())
        self.retain(node, "terminal", view.terminal)

    def terminal_shown(self, node):
        """What of the terminal is in view, as a `TerminalShown`."""
        out = self._read_stock(lib.argand_terminal_view_shown, node, ffi.new("ArgandTerminalShown *"))
        chosen = out.selection
        return TerminalShown((out.size.columns, out.size.rows), out.line, out.follows, TerminalRange(
            chosen.first_line, chosen.first_column, chosen.last_line, chosen.last_column, chosen.block) if out.selected else None)

    def scroll_terminal(self, node, line=None):
        """Show from this line on, as near as there is, without an event. None follows the screen."""
        self._update_stock(lib.argand_terminal_view_scroll, node, _END if line is None else line)

    def select_terminal(self, node, range=None):
        """Select a `TerminalRange` without an event and without scrolling, or nothing."""
        self._update_stock(lib.argand_terminal_view_select, node, ffi.NULL if range is None else range._native())

    def peek_terminal_event(self):
        """The event of a terminal at the head of the intent queue as a `TerminalEvent`, or None; it stays queued until
        `pop_intent`."""
        out = self._peek_stock(INTENT_TERMINAL, lib.argand_terminal_view_event_decode, "ArgandTerminalViewEvent *")
        return out and TerminalEvent(int(out.kind), None if out.line == _END else int(out.line), int(out.count))


def _text(view):
    return copy_view(view).decode("utf-8")


__all__ = ["INTENT_TERMINAL", "Terminal", "TerminalColorScheme", "TerminalEvent", "TerminalInfo", "TerminalLine", "TerminalRange",
           "TerminalShown", "TerminalView"]
