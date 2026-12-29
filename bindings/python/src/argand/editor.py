"""A standalone Unicode editor with selection, undo, history and key maps.

`Editor` owns a native document. Selections and byte offsets count UTF-8 bytes; caret moves step by grapheme
cluster. `stock_keys()` is the SDK's conventional key map as data: pass it to `Editor.input`, or copy its
`bindings` and change them. With no key map, `input` still inserts text and paste but runs no key command.
"""

from dataclasses import dataclass
from enum import IntEnum
from threading import RLock

from ._base import check, copy_view, counted, ensure_abi
from .raw import ffi, lib


class TextMove(IntEnum):
    """Where a caret goes. An editor takes PREVIOUS_CLUSTER to DOCUMENT_END, WORD_NEXT and WORD_PREVIOUS; a modal editor takes them all."""

    PREVIOUS_CLUSTER = lib.ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER
    NEXT_CLUSTER = lib.ARGAND_TEXT_MOVE_NEXT_CLUSTER
    LINE_START = lib.ARGAND_TEXT_MOVE_LINE_START
    LINE_END = lib.ARGAND_TEXT_MOVE_LINE_END
    DOCUMENT_START = lib.ARGAND_TEXT_MOVE_DOCUMENT_START
    DOCUMENT_END = lib.ARGAND_TEXT_MOVE_DOCUMENT_END
    ROW_UP = lib.ARGAND_TEXT_MOVE_ROW_UP
    ROW_DOWN = lib.ARGAND_TEXT_MOVE_ROW_DOWN
    LINE_FIRST = lib.ARGAND_TEXT_MOVE_LINE_FIRST
    LINE_LAST = lib.ARGAND_TEXT_MOVE_LINE_LAST
    WORD_NEXT = lib.ARGAND_TEXT_MOVE_WORD_NEXT
    WORD_PREVIOUS = lib.ARGAND_TEXT_MOVE_WORD_PREVIOUS
    WORD_END = lib.ARGAND_TEXT_MOVE_WORD_END


class EditorAction(IntEnum):
    MOVE = lib.ARGAND_EDITOR_ACTION_MOVE
    DELETE_PREVIOUS = lib.ARGAND_EDITOR_ACTION_DELETE_PREVIOUS
    DELETE_NEXT = lib.ARGAND_EDITOR_ACTION_DELETE_NEXT
    NEWLINE = lib.ARGAND_EDITOR_ACTION_NEWLINE
    UNDO = lib.ARGAND_EDITOR_ACTION_UNDO
    REDO = lib.ARGAND_EDITOR_ACTION_REDO
    HISTORY_OLDER = lib.ARGAND_EDITOR_ACTION_HISTORY_OLDER
    HISTORY_NEWER = lib.ARGAND_EDITOR_ACTION_HISTORY_NEWER
    REGISTER_COPY = lib.ARGAND_EDITOR_ACTION_REGISTER_COPY
    REGISTER_PASTE = lib.ARGAND_EDITOR_ACTION_REGISTER_PASTE
    DELETE_WORD_PREVIOUS = lib.ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS
    DELETE_WORD_NEXT = lib.ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT


@dataclass(frozen=True)
class EditorBinding:
    """One key chord bound to an action; `extend` extends the selection, `repeat` also matches key repeat."""

    key: int
    modifiers: int
    action: EditorAction
    move: TextMove
    slot: int
    extend: bool
    repeat: bool


class EditorKeys:
    """A key map: immutable bindings the editor reads. The stock map is static and shared."""

    def __init__(self, native):
        self._native = native

    @property
    def bindings(self):
        keys = self._native
        return tuple(EditorBinding(int(b.chord.key), int(b.chord.modifiers), EditorAction(b.action),
                                   TextMove(b.move), int(b.slot), bool(b.extend), bool(b.repeat))
                     for b in (keys.bindings[i] for i in range(keys.count)))

    def __len__(self):
        return int(self._native.count)


def stock_keys():
    """The conventional key map: cluster, line and document moves (Shift extends), Backspace and Delete,
    Enter and Shift+Enter, Control+Z undo, Control+Y and Control+Shift+Z redo, Up and Down for history. It has
    no registers. The same object is returned every time."""
    return EditorKeys(lib.argand_editor_stock_keys())


class Editor:
    """An owned editor. Close it explicitly or use it as a context manager."""

    def __init__(self, initial="", *, single_line=False, read_only=False):
        ensure_abi()
        owner, view = counted(initial)
        options = ffi.new("ArgandEditorOptions *", {"lines": lib.ARGAND_EDITOR_SINGLE_LINE if single_line
                                                else lib.ARGAND_EDITOR_MULTILINE, "read_only": read_only})
        out = ffi.new("ArgandEditor **")
        check(lib.argand_editor_create(ffi.NULL, view, options, out))
        self._native = ffi.gc(out[0], lib.argand_editor_destroy)
        self._lock = RLock()
        self._pins = 0

    def _pin(self):
        with self._lock:
            self._pins += 1

    def _unpin(self):
        with self._lock:
            self._pins -= 1

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand editor is closed")
        return self._native

    def close(self):
        """Release the document; raises `RuntimeError` while a mounted prompt or editor view draws it."""
        with self._lock:
            if self._pins:
                raise RuntimeError("the editor is mounted in a prompt")
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    @property
    def text(self):
        return copy_view(lib.argand_text_bytes(lib.argand_editor_text(self._handle()))).decode("utf-8")

    @property
    def selection(self):
        """((anchor offset, affinity), (active offset, affinity)); affinity 0 is leading, 1 trailing."""
        native = lib.argand_editor_selection(self._handle())
        return ((int(native.anchor.offset), int(native.anchor.affinity)),
                (int(native.active.offset), int(native.active.affinity)))

    @property
    def selected_text(self):
        return copy_view(lib.argand_editor_selected_text(self._handle())).decode("utf-8")

    def set_selection(self, anchor, active):
        selection = {"anchor": {"offset": anchor[0], "affinity": anchor[1]},
                     "active": {"offset": active[0], "affinity": active[1]}}
        check(lib.argand_editor_set_selection(self._handle(), selection))

    def move(self, move, *, extend=False):
        check(lib.argand_editor_move(self._handle(), move, extend))

    def replace_selection(self, text):
        owner, view = counted(text)
        check(lib.argand_editor_replace_selection(self._handle(), view))

    def delete(self, *, backward=True):
        check(lib.argand_editor_delete(self._handle(), backward))

    def set_undo_limit(self, limit):
        check(lib.argand_editor_set_undo_limit(self._handle(), limit))

    @property
    def undo_state(self):
        """(undo count, redo count)."""
        state = lib.argand_editor_undo_state(self._handle())
        return int(state.undo_count), int(state.redo_count)

    @property
    def private(self):
        """Whether the document keeps its text from being copied or cut, as a password's."""
        return bool(lib.argand_editor_private(self._handle()))

    @private.setter
    def private(self, value):
        check(lib.argand_editor_set_private(self._handle(), bool(value)))

    def undo(self):
        changed = ffi.new("bool *")
        check(lib.argand_editor_undo(self._handle(), changed))
        return bool(changed[0])

    def redo(self):
        changed = ffi.new("bool *")
        check(lib.argand_editor_redo(self._handle(), changed))
        return bool(changed[0])

    def set_history_limit(self, limit):
        """Submitted-history capacity; history is off until a limit is set."""
        check(lib.argand_editor_set_history_limit(self._handle(), limit))

    def history_add(self, text):
        owner, view = counted(text)
        check(lib.argand_editor_history_add(self._handle(), view))

    def history_step(self, *, older=True):
        changed = ffi.new("bool *")
        check(lib.argand_editor_history_step(self._handle(), older, changed))
        return bool(changed[0])

    @property
    def history(self):
        editor = self._handle()
        out = []
        for index in range(lib.argand_editor_history_count(editor)):
            view = ffi.new("ArgandByteView *")
            check(lib.argand_editor_history_entry(editor, index, view))
            out.append(copy_view(view[0]).decode("utf-8"))
        return out

    def input(self, value, keys=None, *, at=0):
        """Handle one normalized `Input` after host shortcut reservation; True when it was handled. Text and paste
        insert their payload; a key runs the exact binding of `keys` (None enables no key commands)."""
        owners, event, key_text = value._native(at)
        handled = ffi.new("bool *")
        check(lib.argand_editor_input(self._handle(), event, keys._native if keys is not None else ffi.NULL, handled))
        return bool(handled[0])
