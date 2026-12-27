"""Copy, cut, paste and select all, for a program that reads a terminal itself.

`Tree.dispatch(..., clipboard=True)` turns the keys for them, where no component used the key, into events for the
focus. A `Dispatch` whose `copied` is true has its text in `Tree.copied`; `copy_to_terminal` writes that to the
terminal's clipboard. A key that pastes (`clipboard_key`) and that nothing used is the program's to answer, with
`Input.paste`.
"""

from enum import IntEnum

from ._base import copy_view, counted, ensure_abi
from ._bridge import Call, run
from .raw import ffi, lib


class CopyStatus(IntEnum):
    """What became of copied text."""

    NONE = lib.ARGAND_COPY_NONE
    #: Written to the terminal, which has not yet said whether it takes it.
    SENT = lib.ARGAND_COPY_SENT
    #: Written, and the terminal says that programs may write its clipboard.
    TAKEN = lib.ARGAND_COPY_TAKEN
    #: Written, and the terminal does not say so: it may have dropped it.
    UNSURE = lib.ARGAND_COPY_UNSURE
    #: Longer than the limit: not written.
    TOO_LONG = lib.ARGAND_COPY_TOO_LONG


def _output(user, view):
    return run(user, "write", lambda hooks: hooks.callables["write"](copy_view(view)))


ffi.def_extern("argand_py_output", error=lib.ARGAND_RESULT_CALLBACK_FAILED)(_output)


def clipboard_key(key, *, modifiers=0, state=lib.ARGAND_KEY_PRESS):
    """The event a key asks for (`lib.ARGAND_EVENT_COPY`, `CUT`, `PASTE` or `SELECT_ALL`), or None for any other key
    and for a release."""
    ensure_abi()
    native = ffi.new("ArgandKeyInput *", {"key": ord(key) if isinstance(key, str) else key, "modifiers": modifiers,
                                      "state": state})
    out = ffi.new("ArgandEventKind *")
    return int(out[0]) if lib.argand_clipboard_key(native, out) else None


def copy_to_terminal(write, text, limit=0):
    """Write text to a terminal's clipboard with OSC 52, through `write(bytes)`; a `CopyStatus`. A limit of zero is the
    stock one, `lib.ARGAND_CLIPBOARD_TERMINAL_BYTES`."""
    ensure_abi()
    owner, view = counted(text)
    call = Call()
    hooks = call.hooks(write=write)
    out = ffi.new("ArgandCopyStatus *")
    call._finish(lib.argand_clipboard_to_terminal(view, limit, lib.argand_py_output, hooks.handle, out))
    return CopyStatus(out[0])
