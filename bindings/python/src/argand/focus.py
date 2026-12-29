"""Tab: from one thing to click to the next, for a component that draws its own.

While it paints, a component says what there is to click, with `Paint.stop`. With `Tree.dispatch(...,
traverse_focus=True)` Tab goes from one to the next, by section, then by row, then by column, and Enter and Space do
what a click there does. The tree marks the one that has the focus.
"""

from dataclasses import dataclass
from enum import IntEnum

from ._base import check, copy_view, counted, ensure_abi
from ._bridge import Hooks
from ._values import cell_size, rgba, rgba_tuple
from .component import point, rectangle
from .input import Input
from .raw import ffi, lib


class StopKind(IntEnum):
    """What a stop is."""

    #: A click there does something.
    CLICK = lib.ARGAND_STOP_CLICK
    #: No stop: it lies over what was said before it, and takes clicks from it.
    COVER = lib.ARGAND_STOP_COVER
    #: No stop: from here on a dialog is drawn. What was said before is out of reach.
    ALONE = lib.ARGAND_STOP_ALONE
    #: No stop: the one the program's own keys have chosen, from which Tab goes on.
    CHOSEN = lib.ARGAND_STOP_CHOSEN
    #: A click there presses a key: a hint such as "n next" that can be pressed. `KeyHint.stop` makes one.
    KEY = lib.ARGAND_STOP_KEY


class TabUse(IntEnum):
    """What a node does with Tab."""

    #: The component is asked first, as with every key, unless it has stops and nothing is being typed into it.
    AUTOMATIC = lib.ARGAND_TAB_AUTOMATIC
    #: The component is asked first always: an editor in which Tab writes.
    KEPT = lib.ARGAND_TAB_KEPT
    #: The component never gets Tab: an editor that Tab leaves.
    TAKEN = lib.ARGAND_TAB_TAKEN
    #: The component shows a tree of its own, and is asked when Tab comes to it.
    INNER = lib.ARGAND_TAB_INNER
    #: Tab passes it by. A click still gives it the focus.
    PASSED = lib.ARGAND_TAB_PASSED


class FocusMark(IntEnum):
    """How the stop that has the focus is marked."""

    #: Calm: one or two rows are filled, more get a thin line round them.
    AUTOMATIC = lib.ARGAND_FOCUS_MARK_AUTOMATIC
    FILL = lib.ARGAND_FOCUS_MARK_FILL
    #: Strong: a filled edge, one cell wide.
    EDGE = lib.ARGAND_FOCUS_MARK_EDGE
    #: The program draws its own, from `Tree.focus_stop`.
    NONE = lib.ARGAND_FOCUS_MARK_NONE


@dataclass(frozen=True)
class FocusStop:
    """A thing to click. `bounds` is (x, y, columns, rows) in the node's own cells; `id` and `data` say what it is, for
    the program, and two of the same in one section are one stop, in two parts; a lower `section` comes first."""

    bounds: tuple
    id: int = 0
    data: int = 0
    section: int = 0
    kind: StopKind = StopKind.CLICK


@dataclass(frozen=True)
class FocusReveal:
    """Tab is about to go out of section `at` of a node, or into the node (`BEFORE`, `AFTER`). With `asking` it is only
    a question whether Tab would leave: change nothing."""

    at: int
    reverse: bool
    asking: bool

    BEFORE = -(1 << 31)
    AFTER = (1 << 31) - 1


@dataclass(frozen=True)
class FocusOptions:
    """How a tree shows the focus, and where Tab ends. A `color` with alpha zero is amber, or blue on light, or another
    that stands out. With `leaves` Tab is not used after the last stop, nor Shift+Tab before the first, for what is
    around the tree to take. `accent` is a color the program would like, such as its palette's: it is taken where it
    stands out. `ascii` draws the thin line with + - and |."""

    mark: FocusMark = FocusMark.AUTOMATIC
    color: tuple = (0, 0, 0, 0)
    leaves: bool = False
    accent: tuple = (0, 0, 0, 0)
    ascii: bool = False


@dataclass(frozen=True)
class KeyHint:
    """A key that a line of hints names: `text[begin:end]` says so with what the key does, as in "n next". `more` keys
    after it belong to it too: 8 for "1-9", and each press of the hint is the next one."""

    begin: int
    end: int
    key: int
    modifiers: int = 0
    more: int = 0

    def stop(self, bounds, section=0):
        """The `FocusStop` of the hint drawn at (x, y, columns, rows), for `Paint.stop`."""
        native = ffi.new("ArgandKeyHint *", {"begin": self.begin, "end": self.end, "key": self.key,
                                             "modifiers": self.modifiers, "more": self.more})
        made = lib.argand_key_hint_stop(native, rectangle(bounds))
        return FocusStop(tuple(bounds), made.id, made.data, section, StopKind(made.kind))


def key_hints(text):
    """The `KeyHint`s of a line such as "n next   ctrl+s save   1-9 palette", in order. Between two hints are two
    spaces, " \u00b7 " or " | "; what does not begin with a key names none."""
    ensure_abi()
    owner, view = counted(text)
    count = ffi.new("size_t *")
    check(lib.argand_key_hints(view, ffi.NULL, 0, count))
    found = ffi.new("ArgandKeyHint[]", count[0])
    check(lib.argand_key_hints(view, found, count[0], count))
    data = text.encode() if isinstance(text, str) else None

    def at(byte):
        return byte if data is None else len(data[:byte].decode())
    return [KeyHint(at(hint.begin), at(hint.end), hint.key, hint.modifiers, hint.more) for hint in found]


#: What a finger needs, in pixels.
FINGER_PIXELS = lib.ARGAND_FINGER_PIXELS


def finger_cells(cell, pixels=FINGER_PIXELS):
    """The (columns, rows) a finger takes where a cell has these (width, height) pixels, for `Tree.finger_size`."""
    ensure_abi()
    size = lib.argand_finger_cells(pixels, *cell)
    return size.columns, size.rows


def focus_mark(name):
    """The `FocusMark` called "calm" or "automatic", "fill", "strong" or "edge", or "none"."""
    ensure_abi()
    out = ffi.new("ArgandFocusMark *")
    check(lib.argand_focus_mark_parse(name.encode(), out))
    return FocusMark(out[0])


@ffi.def_extern(error=False)
def argand_py_focus_reveal(user, reveal, section):
    hooks = ffi.from_handle(user)
    try:
        found = hooks.callables["reveal"](FocusReveal(getattr(reveal, "from"), bool(reveal.reverse), bool(reveal.asking)))
        if found is None:
            return False
        section[0] = found
        return True
    except BaseException as cause:
        hooks.fail("focus reveal", cause)
        return False


class FocusMixin:
    """Tree methods for Tab."""

    def set_tab(self, node, use):
        """What a node does with Tab: a `TabUse`."""
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_tab, self._id(node), use))

    def tab(self, node):
        with self._lock:
            return TabUse(lib.argand_tree_tab(self._handle(), self._id(node)))

    def set_focus_reveal(self, node, reveal):
        """Let Tab reach what a node does not show yet; None takes it away. `reveal(FocusReveal)` begins to bring the
        next section into view and returns it, when there is one that is not shown; the focus waits until it has a stop.
        When it returns None the tree goes on with what is shown."""
        with self._lock:
            if reveal is None:
                self._finish(self._call(lib.argand_tree_set_focus_reveal, self._id(node), ffi.NULL, ffi.NULL))
                self.retain(node, "focus_reveal")
                return
            hooks = Hooks(self, reveal=reveal)
            self._finish(self._call(lib.argand_tree_set_focus_reveal, self._id(node), lib.argand_py_focus_reveal,
                                    hooks.handle))
            self.retain(node, "focus_reveal", hooks)

    @property
    def focus_options(self):
        """`FocusOptions`: the mark, and whether Tab goes out of the tree at its ends."""
        with self._lock:
            native = lib.argand_tree_focus_options(self._handle())
            return FocusOptions(FocusMark(native.mark), rgba_tuple(native.color), bool(native.leaves),
                                rgba_tuple(native.accent), bool(native.ascii))

    @focus_options.setter
    def focus_options(self, options):
        native = ffi.new("ArgandFocusOptions *",
                         {"mark": options.mark, "color": rgba(options.color), "leaves": options.leaves,
                          "accent": rgba(options.accent), "ascii": options.ascii})
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_focus_options, native))

    @property
    def focus_stop(self):
        """(node, `FocusStop`) that has the focus. None when none has, or the pointer was used since."""
        with self._lock:
            node, stop = ffi.new("ArgandNodeId *"), ffi.new("ArgandFocusStop *")
            if not lib.argand_tree_focus_stop(self._handle(), node, stop):
                return None
            at = stop.bounds
            return self._node(node[0]), FocusStop((at.origin.x, at.origin.y, at.size.columns, at.size.rows), stop.id,
                                                  stop.data, stop.section, StopKind(stop.kind))

    @property
    def focus_by_key(self):
        """Whether the focus was moved by a key, and not by the pointer since."""
        with self._lock:
            return bool(lib.argand_tree_focus_by_key(self._handle()))

    def stop_at(self, at):
        """(node, `FocusStop`) that a press at this cell of the tree is on; the stop is None for a node that says none,
        which takes every press on it. None where nothing can be pressed. For a pointer that changes its shape."""
        with self._lock:
            node, stop = ffi.new("ArgandNodeId *"), ffi.new("ArgandFocusStop *")
            if not lib.argand_tree_stop_at(self._handle(), point(at), node, stop):
                return None
            place = stop.bounds
            return self._node(node[0]), (FocusStop((place.origin.x, place.origin.y, place.size.columns, place.size.rows),
                                                   stop.id, stop.data, stop.section, StopKind(stop.kind))
                                         if place.size.columns else None)

    def take_pressed_key(self):
        """The key that a press of a hint has made since the last call, as an `Input` to dispatch, or None. A loop of
        your own asks after each `dispatch`, until there is none; the library's hosts do it by themselves."""
        with self._lock:
            key, text = ffi.new("ArgandKeyInput *"), ffi.new("ArgandByteView *")
            if not lib.argand_tree_take_pressed_key(self._handle(), key, text):
                return None
            return Input.key(key.key, modifiers=key.modifiers, state=key.state, text=copy_view(text[0]))

    @property
    def finger_size(self):
        """(columns, rows) that a hint of a key has at least, however small it is drawn; (0, 0): as it is drawn. A host
        sets it before the events of a finger, see `finger_cells`, and to (0, 0) before those of a mouse."""
        with self._lock:
            size = lib.argand_tree_finger_size(self._handle())
            return size.columns, size.rows

    @finger_size.setter
    def finger_size(self, cells):
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_finger_size, cell_size(cells)))

    def tab_leaves(self, reverse=False):
        """Whether Tab, or Shift+Tab, would now go out of the tree (`FocusOptions.leaves`)."""
        with self._lock:
            leaves = bool(self._call(lib.argand_tree_tab_leaves, reverse))
            self._finish(lib.ARGAND_RESULT_OK)
            return leaves

    def focus_outside(self):
        """The focus is elsewhere: the next Tab comes to the first stop, Shift+Tab to the last."""
        with self._lock:
            self._finish(self._call(lib.argand_tree_focus_outside))
