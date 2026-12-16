"""Python callbacks behind native function pointers.

A native record carries a function pointer and one `void *` user value.
Here the user value is a CFFI handle on a `Hooks`, the Python callables of
that record. The `Hooks` is kept by whatever the native side borrows it
for (a tree node, a scene, one call), so the handle is valid for as long
as C can call it. A callback that raises records a `CallbackFailure` on
the owner and returns a failed result; the owner raises `CallError` once
the native call has returned.
"""

from dataclasses import dataclass
from weakref import ref

from ._base import NativeError, check
from .raw import ffi, lib


@dataclass(frozen=True)
class CallbackFailure:
    phase: str
    cause: BaseException


class CallError(Exception):
    """A native result and the Python callback causes from the same call."""

    def __init__(self, native, callbacks):
        self.native = native
        self.callbacks = tuple(callbacks)
        detail = str(native) if native is not None else "native call completed"
        super().__init__(f"{detail}; {len(self.callbacks)} callback failure(s)")


def failure_result(cause):
    """The native result a failing callback returns for its exception."""
    if isinstance(cause, NativeError):
        result = int(ffi.cast("ArgandResult", cause.code))
        if result != lib.ARGAND_RESULT_OK:
            return result
    return lib.ARGAND_RESULT_CALLBACK_FAILED


class CallbackOwner:
    """Collects callback failures and the buffers callbacks lend to C."""

    def _init_callbacks(self):
        self._failures = []
        self._scratch = []

    def _finish(self, result):
        callbacks = tuple(self._failures)
        self._failures.clear()
        self._scratch.clear()
        if callbacks:
            native = NativeError(result) if result != lib.ARGAND_RESULT_OK else None
            raise CallError(native, callbacks)
        check(result)

    def _abandon(self):
        self._failures.clear()
        self._scratch.clear()


class Call(CallbackOwner):
    """One native call outside a tree whose callbacks may run Python."""

    def __init__(self):
        self._init_callbacks()

    def hooks(self, **callables):
        return Hooks(self, **callables)


class Hooks:
    """The Python callables of one native record and its user pointer."""

    def __init__(self, owner, **callables):
        self._owner = ref(owner)
        self.callables = {name: fn for name, fn in callables.items() if fn is not None}
        self.handle = ffi.new_handle(self)

    def lend(self, buffer):
        """Keep a buffer alive until the outermost native call returns."""
        owner = self._owner()
        if owner is not None:
            owner._scratch.append(buffer)
        return buffer

    def fail(self, phase, cause):
        owner = self._owner()
        if owner is not None:
            owner._failures.append(CallbackFailure(phase, cause))
        return failure_result(cause)


def run(user, phase, body):
    """Call body(hooks) for the Hooks behind `user`; returns the ArgandResult.

    A raised exception is recorded on the owner and turned into the failed
    result the native side sees."""
    hooks = ffi.from_handle(user)
    try:
        body(hooks)
        return lib.ARGAND_RESULT_OK
    except BaseException as cause:
        return hooks.fail(phase, cause)
