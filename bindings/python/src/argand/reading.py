"""What the screen says, in the order a person reads it: for a screen reader, for a test that asks for a button by its
name, for a search, and for a program that has to describe what it shows."""

from dataclasses import dataclass
from enum import IntEnum, IntFlag

from ._base import check, counted
from ._values import text_of
from .raw import ffi, lib


class Role(IntEnum):
    """What something on the screen is. `words` has it as a reading's text does, such as "list item"."""

    TEXT = lib.ARGAND_ROLE_TEXT
    GROUP = lib.ARGAND_ROLE_GROUP
    IMAGE = lib.ARGAND_ROLE_IMAGE
    LINK = lib.ARGAND_ROLE_LINK
    BUTTON = lib.ARGAND_ROLE_BUTTON
    CHECKBOX = lib.ARGAND_ROLE_CHECKBOX
    LIST = lib.ARGAND_ROLE_LIST
    LIST_ITEM = lib.ARGAND_ROLE_LIST_ITEM
    RADIO_GROUP = lib.ARGAND_ROLE_RADIO_GROUP
    RADIO = lib.ARGAND_ROLE_RADIO
    SELECT = lib.ARGAND_ROLE_SELECT
    TAB_LIST = lib.ARGAND_ROLE_TAB_LIST
    TAB = lib.ARGAND_ROLE_TAB
    MENU_BAR = lib.ARGAND_ROLE_MENU_BAR
    MENU = lib.ARGAND_ROLE_MENU
    MENU_ITEM = lib.ARGAND_ROLE_MENU_ITEM
    SLIDER = lib.ARGAND_ROLE_SLIDER
    PROGRESS = lib.ARGAND_ROLE_PROGRESS
    SCROLLBAR = lib.ARGAND_ROLE_SCROLLBAR
    TEXT_FIELD = lib.ARGAND_ROLE_TEXT_FIELD
    TABLE = lib.ARGAND_ROLE_TABLE
    COLUMN_HEADER = lib.ARGAND_ROLE_COLUMN_HEADER
    ROW = lib.ARGAND_ROLE_ROW
    CELL = lib.ARGAND_ROLE_CELL
    FORM = lib.ARGAND_ROLE_FORM
    DIALOG = lib.ARGAND_ROLE_DIALOG
    WINDOW = lib.ARGAND_ROLE_WINDOW
    ALERT = lib.ARGAND_ROLE_ALERT
    STATUS = lib.ARGAND_ROLE_STATUS
    TOOLTIP = lib.ARGAND_ROLE_TOOLTIP
    SECTION = lib.ARGAND_ROLE_SECTION
    TERMINAL = lib.ARGAND_ROLE_TERMINAL
    HEADING = lib.ARGAND_ROLE_HEADING

    @property
    def words(self):
        return ffi.string(lib.argand_role_name(int(self))).decode("ascii")


class ReadingState(IntFlag):
    """The states of an item, any of them together."""

    FOCUSED = lib.ARGAND_READING_FOCUSED
    DISABLED = lib.ARGAND_READING_DISABLED
    SELECTED = lib.ARGAND_READING_SELECTED
    CHECKED = lib.ARGAND_READING_CHECKED
    EXPANDED = lib.ARGAND_READING_EXPANDED
    COLLAPSED = lib.ARGAND_READING_COLLAPSED
    HIGHLIGHTED = lib.ARGAND_READING_HIGHLIGHTED
    SECRET = lib.ARGAND_READING_SECRET
    INVALID = lib.ARGAND_READING_INVALID
    BUSY = lib.ARGAND_READING_BUSY
    BEHIND = lib.ARGAND_READING_BEHIND
    ASCENDING = lib.ARGAND_READING_ASCENDING
    DESCENDING = lib.ARGAND_READING_DESCENDING


@dataclass(frozen=True)
class ReadingItem:
    """One thing on the screen. `node` is the component it is a part of, `level` how many items it is in, and `bounds`
    what can be seen of it, (x, y, columns, rows) in cells of the screen. `place` of `places` is "the third of seven", 0
    of 0 when nothing is counted."""

    node: object
    role: Role
    state: ReadingState
    level: int
    bounds: tuple
    name: str
    value: str
    place: int
    places: int


@dataclass(frozen=True)
class Reading:
    """A copy of what the screen said. `str(reading)` is the whole of it, a line for each item, the same for the same
    screen."""

    items: tuple
    text: str

    def __str__(self):
        return self.text

    def __iter__(self):
        return iter(self.items)

    def __len__(self):
        return len(self.items)


class ReadingMixin:
    """Tree methods that tell what the screen says."""

    def read(self, *, front_only=False):
        """Tell what the tree published last, as a `Reading`. `front_only` leaves out what a dialog keeps the keys from.
        Refused with WRONG_PHASE before the first publish."""
        with self._lock:
            out = ffi.new("ArgandReading **")
            check(self._call(lib.argand_tree_read, ffi.new("ArgandReadingOptions *", {"front_only": front_only}), out))
            reading = ffi.gc(out[0], lib.argand_reading_destroy)
            item, items = ffi.new("ArgandReadingItem *"), []
            for index in range(lib.argand_reading_count(reading)):
                check(lib.argand_reading_item(reading, index, item))
                at = item.bounds
                items.append(ReadingItem(self._node(item.node), Role(item.role), ReadingState(item.state), int(item.level),
                                         (at.origin.x, at.origin.y, at.size.columns, at.size.rows), text_of(item.name),
                                         text_of(item.value), int(item.place), int(item.places)))
            required = ffi.new("size_t *")
            asked = lib.argand_reading_text(reading, ffi.NULL, 0, required)
            if asked != lib.ARGAND_RESULT_INSUFFICIENT_BUFFER:
                check(asked)
            text = ffi.new("char[]", max(int(required[0]), 1))
            check(lib.argand_reading_text(reading, text, required[0], ffi.NULL))
            return Reading(tuple(items), bytes(ffi.buffer(text, required[0])).decode("utf-8"))

    def set_name(self, node, name):
        """Say what a component is called, for one that has no words of its own, such as a slider or a drawing, or in
        place of those it has. An empty name takes it away."""
        _owner, view = counted(name)
        self._update_stock(lib.argand_tree_set_name, node, view)

    def name(self, node):
        """The name given with `set_name`, empty for none."""
        with self._lock:
            out = ffi.new("ArgandByteView *")
            check(lib.argand_tree_name(self._handle(), self._id(node), out))
            return text_of(out)
