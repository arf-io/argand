"""The text of a program in color, and Markdown, which may still be arriving."""

from dataclasses import dataclass, field, fields
from typing import Sequence

from ._base import counted
from .raw import ffi, lib

Rgba = tuple[int, int, int, int]
STOCK: Rgba = (0, 0, 0, 0)


@dataclass(frozen=True)
class CodeLanguage:
    """A language as far as its colors go: lists of words and marks with spaces between, and pairs of what opens and
    what closes. `names` is what it is called, in any case: "c h"."""
    names: str
    keywords: str = ""
    types: str = ""
    constants: str = ""
    #: What begins a comment that ends with its line: "//".
    comments: str = ""
    comment_pairs: str = ""
    #: Pairs around a string of one line, in which a backslash takes the next character with it.
    strings: str = ""
    #: The same over many lines.
    long_strings: str = ""
    #: Over many lines, and a backslash is only itself.
    raw_strings: str = ""
    #: Marks around one character.
    characters: str = ""
    #: A word right after one of these is a name: "@" or "$".
    marks: str = ""
    nested_comments: bool = False
    capital_types: bool = False
    #: A string before a colon is a name.
    keys: bool = False
    any_case: bool = False


@dataclass(frozen=True)
class CodeStyle:
    """The colors of code. A color of zeroes is the stock one."""
    plain: Rgba = STOCK
    comment: Rgba = STOCK
    keyword: Rgba = STOCK
    type: Rgba = STOCK
    constant: Rgba = STOCK
    string: Rgba = STOCK
    number: Rgba = STOCK
    name: Rgba = STOCK
    function: Rgba = STOCK
    background: Rgba = STOCK
    numbers: Rgba = STOCK
    #: Cells of ambiguous characters and of emoji, 1 or 2. Zero is one and two.
    width: tuple[int, int] = (0, 0)

    def _native(self, keep):
        kinds = [getattr(self, each.name) for each in fields(self)][:lib.ARGAND_CODE_KINDS]
        native = ffi.new("ArgandCodeStyle *", {"foreground": kinds, "background": self.background, "numbers": self.numbers, "width": self.width})
        keep.append(native)
        return native


@dataclass(frozen=True)
class CodeOptions:
    text: str
    #: Empty for plain text. A name that nobody has is refused.
    language: str = ""
    #: Yours, asked before the stock ones.
    languages: Sequence[CodeLanguage] = field(default_factory=tuple)
    style: CodeStyle | None = None
    #: A line that is too long goes on in the next row. Otherwise it ends in an ellipsis.
    wrap: bool = False
    numbers: bool = False
    first_number: int = 0
    tab_stop: int = 0
    max_bytes: int = 0

    def _native(self, keep):
        return ffi.new("ArgandCodeOptions *", {
            "text": _view(self.text, keep), "language": _view(self.language, keep), "languages": _languages(self.languages, keep),
            "language_count": len(self.languages), "style": ffi.NULL if self.style is None else self.style._native(keep), "wrap": self.wrap,
            "numbers": self.numbers, "first_number": self.first_number, "tab_stop": self.tab_stop, "max_bytes": self.max_bytes,
        })


@dataclass(frozen=True)
class MarkdownStyle:
    """The colors of Markdown. A color of zeroes is the stock one; without a background, what is there stays."""
    text: Rgba = STOCK
    marks: Rgba = STOCK
    #: Up to six, from the largest heading down.
    headings: Sequence[Rgba] = field(default_factory=tuple)
    strong: Rgba = STOCK
    emphasis: Rgba = STOCK
    strike: Rgba = STOCK
    link: Rgba = STOCK
    code: Rgba = STOCK
    code_background: Rgba = STOCK
    background: Rgba = STOCK
    blocks: CodeStyle | None = None
    width: tuple[int, int] = (0, 0)

    def _native(self, keep):
        if len(self.headings) > 6:
            raise ValueError("There are six headings")
        native = ffi.new("ArgandMarkdownStyle *", {
            "text": self.text, "marks": self.marks, "heading": list(self.headings), "strong": self.strong, "emphasis": self.emphasis, "strike": self.strike,
            "link": self.link, "code": self.code, "code_background": self.code_background, "background": self.background,
            "blocks": ffi.NULL if self.blocks is None else self.blocks._native(keep), "width": self.width,
        })
        keep.append(native)
        return native


@dataclass(frozen=True)
class MarkdownOptions:
    text: str = ""
    #: More of it is on its way: what is begun at its end is shown as if it were finished.
    open: bool = False
    style: MarkdownStyle | None = None
    languages: Sequence[CodeLanguage] = field(default_factory=tuple)
    ascii: bool = False
    tab_stop: int = 0
    max_bytes: int = 0
    max_depth: int = 0
    max_columns: int = 0
    #: Emphasis as colors alone: nothing bold, slanted, underlined or struck.
    plain: bool = False

    def _native(self, keep):
        return ffi.new("ArgandMarkdownOptions *", {
            "text": _view(self.text, keep), "open": self.open, "style": ffi.NULL if self.style is None else self.style._native(keep),
            "languages": _languages(self.languages, keep), "language_count": len(self.languages), "ascii": self.ascii, "tab_stop": self.tab_stop,
            "max_bytes": self.max_bytes, "max_depth": self.max_depth, "max_columns": self.max_columns,
            "plain": self.plain,
        })


@dataclass(frozen=True)
class MarkdownView:
    #: How much text has come, and in how many blocks.
    bytes: int
    blocks: int
    open: bool


def _view(text, keep):
    owner, native = counted(text)
    keep.append(owner)
    return native


def _languages(languages, keep):
    if not languages:
        return ffi.NULL
    native = ffi.new("ArgandCodeLanguage[]", [
        {each.name: _view(value, keep) if isinstance(value := getattr(own, each.name), str) else value for each in fields(own)} for own in languages
    ])
    keep.append(native)
    return native


class MarkdownMixin:
    def mount_code(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        """Mount the text of a program, in color. Put it into a viewport to scroll it."""
        keep = []
        return self._mount_stock(lib.argand_code_mount, parent, (enabled, focusable, hit_testable), options._native(keep))

    def configure_code(self, node, options):
        """Replace the text and how it is shown."""
        keep = []
        self._update_stock(lib.argand_code_configure, node, options._native(keep))

    def mount_markdown(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        """Mount Markdown, laid out for the width there is. Put it into a viewport to scroll it."""
        keep = []
        return self._mount_stock(lib.argand_markdown_mount, parent, (enabled, focusable, hit_testable), options._native(keep))

    def configure_markdown(self, node, options):
        """Replace everything."""
        keep = []
        self._update_stock(lib.argand_markdown_configure, node, options._native(keep))

    def set_markdown(self, node, text, *, open=False):
        """Replace the text. When it begins with the text that is there, only what is new is read."""
        keep = []
        self._update_stock(lib.argand_markdown_set, node, _view(text, keep), open)

    def append_markdown(self, node, more, *, open=False):
        """Add to the text as it arrives: str, or bytes, which may end within a character while it is open."""
        keep = []
        self._update_stock(lib.argand_markdown_append, node, _view(more, keep), open)

    def markdown(self, node):
        """Read how much text has come."""
        view = self._read_stock(lib.argand_markdown_view, node, ffi.new("ArgandMarkdownView *"))
        return MarkdownView(int(view.bytes), int(view.blocks), bool(view.open))
