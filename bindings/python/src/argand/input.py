from dataclasses import dataclass

from ._base import counted
from .component import point, size
from .raw import ffi, lib


@dataclass(frozen=True)
class Input:
    """A normalized input supplied by the application or terminal host."""

    kind: int
    _data: object
    _key_text: str | bytes = b""

    @classmethod
    def key(cls, key, *, modifiers=0, state=lib.ARGAND_KEY_PRESS, text=b"", place=0):
        """`place` is where the key is, whatever it types: the key that is there on a US keyboard, in lower case."""
        code = ord(key) if isinstance(key, str) else key
        return cls(lib.ARGAND_EVENT_KEY, {"key": code, "modifiers": modifiers, "state": state,
                                          "place": ord(place) if isinstance(place, str) else place}, text)

    @classmethod
    def text(cls, text):
        return cls(lib.ARGAND_EVENT_TEXT, text)

    @classmethod
    def paste(cls, text):
        return cls(lib.ARGAND_EVENT_PASTE, text)

    @classmethod
    def pointer(cls, kind, pointer, position=None, *, button=0, pressed=0, modifiers=0,
                device=lib.ARGAND_POINTER_UNKNOWN, pressure=0.0, way=(0.0, 0.0)):
        """`device` is what points (`lib.ARGAND_POINTER_FINGER` and its like), `pressure` how hard it is pressed, from 0 to
        1, and `way` how far it went since its last event, in cells and parts of one. Zeros: the host does not know."""
        if kind not in (lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP):
            raise ValueError("pointer requires down, move, or up")
        return cls(kind, {"id": pointer, "position": point(position or (0, 0)),
                          "has_position": position is not None, "button": button,
                          "pressed": pressed, "modifiers": modifiers, "kind": device,
                          "pressure": pressure, "dx": way[0], "dy": way[1]})

    @classmethod
    def wheel(cls, position, dx, dy, *, modifiers=0, cells=False):
        """`cells`: `dx` and `dy` are cells to scroll by, as a finger went, and not notches of a wheel."""
        return cls(lib.ARGAND_EVENT_WHEEL, {"position": point(position), "dx": dx, "dy": dy,
                                       "modifiers": modifiers, "cells": cells})

    @classmethod
    def cancel(cls, reason=lib.ARGAND_CANCEL_HOST, *, pointer=None):
        if pointer is None:
            return cls(lib.ARGAND_EVENT_HOST_CANCEL, reason)
        return cls(lib.ARGAND_EVENT_POINTER_CANCEL, {"id": pointer, "reason": reason})

    @classmethod
    def resize(cls, width, height):
        return cls(lib.ARGAND_EVENT_RESIZE, (width, height))

    @classmethod
    def copy(cls):
        """Copy what is selected in the focus, as a menu asks for it. Consumed when something was."""
        return cls(lib.ARGAND_EVENT_COPY, None)

    @classmethod
    def cut(cls):
        return cls(lib.ARGAND_EVENT_CUT, None)

    @classmethod
    def select_all(cls):
        return cls(lib.ARGAND_EVENT_SELECT_ALL, None)

    def _native(self, at):
        key_owner, key_text = counted(self._key_text)
        event_owner = None
        payload = self._data
        if self.kind in (lib.ARGAND_EVENT_TEXT, lib.ARGAND_EVENT_PASTE):
            event_owner, payload = counted(payload)
            field = "text"
        elif self.kind == lib.ARGAND_EVENT_RESIZE:
            field, payload = "resize", size(payload)
        elif self.kind in (lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP):
            field = "pointer"
        elif self.kind in (lib.ARGAND_EVENT_COPY, lib.ARGAND_EVENT_CUT, lib.ARGAND_EVENT_SELECT_ALL):
            field, payload = "reason", 0
        else:
            field = {lib.ARGAND_EVENT_KEY: "key", lib.ARGAND_EVENT_WHEEL: "wheel",
                     lib.ARGAND_EVENT_POINTER_CANCEL: "pointer_cancel", lib.ARGAND_EVENT_HOST_CANCEL: "reason"}[self.kind]
        event = ffi.new("ArgandEvent *", {"kind": self.kind, "at": at, "data": {field: payload}})
        return (event_owner, key_owner), event, key_text


class DispatchError(Exception):
    def __init__(self, cause, delivery):
        self.cause = cause
        self.delivery = delivery
        super().__init__(str(cause))
