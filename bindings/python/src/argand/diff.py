"""What became of a text: a difference of two texts or out of a patch, and the view of one."""

from dataclasses import dataclass
from enum import IntEnum
from threading import RLock

from ._base import check, copy_view, counted, ensure_abi
from ._values import cell_style
from .raw import ffi, lib
from .rows import RowSource

INTENT_DIFF = lib.ARGAND_INTENT_DIFF
_NONE = lib.ARGAND_DIFF_NONE


class DiffKind(IntEnum):
    SAME = lib.ARGAND_DIFF_SAME
    REMOVED = lib.ARGAND_DIFF_REMOVED
    ADDED = lib.ARGAND_DIFF_ADDED


class DiffSectionKind(IntEnum):
    #: Lines that changed with a few around them.
    CHANGED = lib.ARGAND_DIFF_CHANGED
    UNCHANGED = lib.ARGAND_DIFF_UNCHANGED
    #: The name of a file, without lines. The sections up to the next one are its own.
    FILE = lib.ARGAND_DIFF_FILE


class DiffLayout(IntEnum):
    ONE_COLUMN = lib.ARGAND_DIFF_ONE_COLUMN
    SIDE_BY_SIDE = lib.ARGAND_DIFF_SIDE_BY_SIDE
    #: Side by side from 100 columns on.
    BY_WIDTH = lib.ARGAND_DIFF_BY_WIDTH


@dataclass(frozen=True)
class DiffLine:
    kind: DiffKind
    #: Its number in each text, from 1. Zero where it is not.
    before: int
    after: int
    #: Without its end. Bytes that are no UTF-8 are escaped as `errors="surrogateescape"` does.
    text: str
    #: It is the last of its text and no line end follows it.
    unended: bool
    #: The line it was, or that it became, by index, or None.
    other: int | None
    #: The parts that are not in the other one, as (start, stop) of `text`.
    marks: tuple[tuple[int, int], ...]


@dataclass(frozen=True)
class DiffSection:
    kind: DiffSectionKind
    #: Its lines.
    first: int
    count: int
    #: The numbers of its first line in each text.
    before: int
    after: int
    removed: int
    added: int
    title: str
    #: The name a file had, if that was another one.
    old_title: str


@dataclass(frozen=True)
class DiffInfo:
    lines: int
    sections: int
    files: int
    removed: int
    added: int


def _text(value):
    return value.decode("utf-8", "surrogateescape")


def _bytes(value):
    return value.encode("utf-8", "surrogateescape") if isinstance(value, str) else value


def _info(native):
    return DiffInfo(int(native.lines), int(native.sections), int(native.files), int(native.removed), int(native.added))


def _read_info(diff):
    out = ffi.new("ArgandDiffInfo *")
    check(lib.argand_diff_info(diff, out))
    return _info(out)


def _read_lines(diff, first, count):
    lines, line, span = [], ffi.new("ArgandDiffLine *"), ffi.new("ArgandByteSpan *")
    for index in range(first, _read_info(diff).lines if count is None else first + count):
        check(lib.argand_diff_line(diff, index, line))
        text, marks = copy_view(line.text), []
        for mark in range(line.marks):
            check(lib.argand_diff_mark(diff, index, mark, span))
            marks.append((len(_text(text[:span.begin])), len(_text(text[:span.end]))))
        lines.append(DiffLine(DiffKind(line.kind), int(line.before), int(line.after), _text(text), bool(line.unended),
                              _index(line.other), tuple(marks)))
    return tuple(lines)


def _read_sections(diff):
    sections, out = [], ffi.new("ArgandDiffSection *")
    for index in range(_read_info(diff).sections):
        check(lib.argand_diff_section(diff, index, out))
        sections.append(DiffSection(DiffSectionKind(out.kind), int(out.first), int(out.count), int(out.before), int(out.after),
                                    int(out.removed), int(out.added), _text(copy_view(out.title)), _text(copy_view(out.old_title))))
    return tuple(sections)


def _index(value):
    return None if value == _NONE else int(value)


class Diff:
    """The lines of two texts, which of them are new, which are gone, and what in a line is another word now.

    Close it, explicitly or as a context manager, when it is no longer needed."""

    def __init__(self, before, after, *, context=0, whole=False, max_bytes=0):
        """Compare two texts, `str` or bytes. `context` unchanged lines stay with a change, zero is 3; with `whole` the
        unchanged ones get no sections of their own."""
        self._make(lib.argand_diff_create, (before, after), context, whole, max_bytes)

    @classmethod
    def of_patch(cls, patch, *, max_bytes=0):
        """Read a patch as `diff -u` and git write them, with one file or many."""
        self = cls.__new__(cls)
        self._make(lib.argand_diff_create_patch, (patch,), 0, False, max_bytes)
        return self

    def _make(self, create, texts, context, whole, max_bytes):
        ensure_abi()
        self._native, self._lock = ffi.NULL, RLock()
        given, out = [counted(_bytes(text)) for text in texts], ffi.new("ArgandDiff **")
        options = ffi.new("ArgandDiffOptions *", {"context": context, "whole": whole, "max_bytes": max_bytes})
        check(create(ffi.NULL, *(view for _, view in given), options, out))
        self._native = ffi.gc(out[0], lib.argand_diff_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand difference is closed")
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
    def info(self):
        with self._lock:
            return _read_info(self._handle())

    def lines(self, first=0, count=None):
        """`count` lines from `first` on, or all that follow, as `DiffLine`s."""
        with self._lock:
            return _read_lines(self._handle(), first, count)

    def sections(self):
        with self._lock:
            return _read_sections(self._handle())

    def apply(self, before, *, file=0):
        """The bytes of the text after, out of the text before. `file` is one of a patch. Raises `NativeError` if the lines
        it takes out or leaves are not where it says."""
        with self._lock:
            owner, view = counted(_bytes(before))
            count = ffi.new("size_t *")
            result = lib.argand_diff_apply(self._handle(), file, view, ffi.NULL, 0, count)
            if result != lib.ARGAND_RESULT_INSUFFICIENT_BUFFER:
                check(result)
            out = ffi.new("char[]", max(count[0], 1))
            check(lib.argand_diff_apply(self._handle(), file, view, out, count[0], count))
            del owner
            return bytes(ffi.buffer(out, count[0]))


@dataclass(frozen=True)
class DiffStyle:
    """Each style is (foreground, background). Anything left as None keeps the stock colors."""
    normal: tuple | None = None
    #: Whole lines.
    removed: tuple | None = None
    added: tuple | None = None
    #: What changed within them.
    removed_mark: tuple | None = None
    added_mark: tuple | None = None
    numbers: tuple | None = None
    heading: tuple | None = None
    selected: tuple | None = None

    def _native(self):
        native = ffi.new("ArgandDiffStyle *")
        native[0] = lib.argand_diff_style_default()
        for name in self.__dataclass_fields__:
            if getattr(self, name) is not None:
                setattr(native, name, ffi.new("ArgandCellStyle *", cell_style(*getattr(self, name)))[0])
        return native


@dataclass(frozen=True)
class DiffState:
    #: What is selected by its index: a line, a section, or neither. A line given without its section finds it.
    section: int | None = None
    line: int | None = None
    #: Rows and columns scrolled off.
    first_row: int = 0
    first_column: int = 0

    def _native(self):
        return ffi.new("ArgandDiffState *", {
            "section": _NONE if self.section is None else self.section, "line": _NONE if self.line is None else self.line,
            "first_row": self.first_row, "first_column": self.first_column})


@dataclass(frozen=True)
class DiffShown:
    state: DiffState
    info: DiffInfo
    #: As they are folded now, and from the last published frame.
    rows: int
    visible_rows: int
    #: Of the longest line, or a few more.
    columns: int
    side_by_side: bool


@dataclass(frozen=True)
class DiffEvent:
    #: lib.ARGAND_DIFF_SELECTED, _ACTIVATED, _FOLDED, _UNFOLDED or _SCROLLED.
    kind: int
    section: int | None
    line: int | None
    row: int
    column: int


@dataclass(frozen=True)
class DiffViewOptions:
    """Two texts, either one a `RowSource` with a line in each row, or a patch in place of both."""
    before: str | bytes | RowSource = ""
    after: str | bytes | RowSource = ""
    patch: str | bytes = ""
    #: How many unchanged lines stay with a change, zero is 3, and whether all of them do.
    context: int = 0
    whole: bool = False
    max_bytes: int = 0
    layout: DiffLayout = DiffLayout.ONE_COLUMN
    #: A row above every changed part of two texts too. A patch always has them.
    headings: bool = False
    #: No line numbers. The signs stay.
    bare: bool = False
    ascii: bool = False
    tab_stop: int = 0
    preferred_rows: int = 0
    #: What stands after the count of lines that are folded away, and after a changed last line without a line end.
    unchanged: str = ""
    unended: str = ""
    style: DiffStyle | None = None
    #: None: the beginning and nothing selected, or as the mounted view stands.
    state: DiffState | None = None

    def _sources(self):
        return tuple(text for text in (self.before, self.after) if isinstance(text, RowSource))

    def _native(self, keep):
        def view(value):
            owner, native = counted("" if isinstance(value, RowSource) else value)
            keep.append(owner)
            return native

        def source(value):
            return value._handle() if isinstance(value, RowSource) else ffi.NULL

        style = ffi.NULL if self.style is None else self.style._native()
        state = ffi.NULL if self.state is None else self.state._native()
        keep.extend((style, state))
        return ffi.new("ArgandDiffViewOptions *", {
            "before": view(self.before), "after": view(self.after), "patch": view(self.patch),
            "before_source": source(self.before), "after_source": source(self.after),
            "compare": {"context": self.context, "whole": self.whole, "max_bytes": self.max_bytes}, "layout": self.layout,
            "headings": self.headings, "bare": self.bare, "ascii": self.ascii, "tab_stop": self.tab_stop,
            "preferred_rows": self.preferred_rows, "unchanged": view(self.unchanged), "unended": view(self.unended),
            "style": style, "state": state})


class DiffMixin:
    def mount_diff(self, options, *, parent=None, enabled=True, focusable=True, hit_testable=True):
        """Mount a view of two texts or of a patch."""
        keep = []
        node = self._mount_stock(lib.argand_diff_view_mount, parent, (enabled, focusable, hit_testable), options._native(keep))
        self.retain(node, "rows", *options._sources())
        return node

    def configure_diff(self, node, options):
        """Replace everything. With no state the place and the selection stay as far as they are still there."""
        keep = []
        self._update_stock(lib.argand_diff_view_configure, node, options._native(keep))
        self.retain(node, "rows", *options._sources())

    def set_diff(self, node, state):
        """Replace the state without an event. What is newly selected is brought into view, unfolded if it has to be."""
        self._update_stock(lib.argand_diff_view_set, node, state._native()[0])

    def fold_diff(self, node, section=None, folded=True):
        """Fold or unfold a section, or all that have a heading, without an event."""
        self._update_stock(lib.argand_diff_view_fold, node, _NONE if section is None else section, folded)

    def diff_folded(self, node, section):
        return bool(self._read_stock_with(lib.argand_diff_view_folded, node, section, ffi.new("bool *"))[0])

    def diff(self, node):
        """What is shown of the difference, as a `DiffShown`."""
        out = self._read_stock(lib.argand_diff_view_shown, node, ffi.new("ArgandDiffShown *"))
        state = DiffState(_index(out.state.section), _index(out.state.line), int(out.state.first_row), int(out.state.first_column))
        return DiffShown(state, _info(out.info), int(out.rows), int(out.visible_rows), int(out.columns), bool(out.side_by_side))

    def diff_lines(self, node, first=0, count=None):
        """Lines of the difference that is shown, as `Diff.lines` gives them."""
        with self._lock:
            return _read_lines(self._read_stock(lib.argand_diff_view_diff, node, ffi.new("ArgandDiff **"))[0], first, count)

    def diff_sections(self, node):
        with self._lock:
            return _read_sections(self._read_stock(lib.argand_diff_view_diff, node, ffi.new("ArgandDiff **"))[0])

    def peek_diff_event(self):
        """The view's event at the head of the intent queue as a `DiffEvent`, or None; it stays queued until `pop_intent`."""
        out = self._peek_stock(INTENT_DIFF, lib.argand_diff_event_decode, "ArgandDiffEvent *")
        return out and DiffEvent(int(out.kind), _index(out.section), _index(out.line), int(out.row), int(out.column))


__all__ = ["INTENT_DIFF", "Diff", "DiffEvent", "DiffInfo", "DiffKind", "DiffLayout", "DiffLine", "DiffSection",
           "DiffSectionKind", "DiffShown", "DiffState", "DiffStyle", "DiffViewOptions"]
