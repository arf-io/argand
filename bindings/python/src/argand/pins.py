"""Texts and other small components tied to points of a model view or a graph scene."""

from dataclasses import dataclass
from enum import IntEnum

from ._base import check
from ._components import require
from ._values import vec3
from .raw import ffi, lib

require("spatial")


class PinState(IntEnum):
    """What became of a pin in the last publication: nowhere to go yet, shown, its point outside the view, something in
    front of it, or no free place with room for it."""

    NOWHERE = lib.ARGAND_PIN_NOWHERE
    SHOWN = lib.ARGAND_PIN_SHOWN
    OUTSIDE = lib.ARGAND_PIN_OUTSIDE
    BEHIND = lib.ARGAND_PIN_BEHIND
    CROWDED = lib.ARGAND_PIN_CROWDED


@dataclass(frozen=True)
class Pin:
    """`point` is in the space of a model's vertices (with `world` in the world), or in the world of a graph scene; with
    `node` the pin stands beside that node's card. The highest `rank` has the first choice of a place, `through` shows a
    pin also where something is in front of its point, and `over` lays its middle on the point. `side` and `align` are
    `lib.ARGAND_PLACE_*` and `lib.ARGAND_ALIGN_*`."""

    point: tuple = (0, 0, 0)
    node: int = 0
    world: bool = False
    rank: int = 0
    through: bool = False
    over: bool = False
    side: int = lib.ARGAND_PLACE_BELOW
    align: int = lib.ARGAND_ALIGN_START

    def _native(self):
        native = ffi.new("ArgandPin *")
        native.point = vec3(self.point)
        native.node, native.world, native.rank = self.node, self.world, self.rank
        native.through, native.over = self.through, self.over
        native.side, native.align = self.side, self.align
        return native


@dataclass(frozen=True)
class PinReport:
    """`at` is (x, y, columns, rows) in the pins node and `side` where the pin stands, both when shown; `depth` is that of
    its point."""

    state: PinState
    at: tuple
    side: int
    depth: float


class PinsMixin:
    """Tree methods for pins."""

    def mount_pins(self, *, gap=0, crowd=False, parent=None, enabled=True, focusable=False, hit_testable=True):
        """Mount a node that holds a model view or a graph scene and, over it, pins that follow points of it. `gap` cells
        stay free between two pins; with `crowd` they may cover each other."""
        options = ffi.new("ArgandPinsOptions *", {"gap": gap, "crowd": crowd})
        return self._mount_stock(lib.argand_pins_mount, parent, (enabled, focusable, hit_testable), options)

    def set_pins(self, node, *, gap=0, crowd=False):
        self._update_stock(lib.argand_pins_set, node, ffi.new("ArgandPinsOptions *", {"gap": gap, "crowd": crowd}))

    def mount_pin(self, pins, pin=Pin(), *, enabled=True, focusable=False, hit_testable=True):
        """Put a pin in a pins node. What it holds is mounted with the returned node as parent."""
        return self._mount_stock(lib.argand_pin_mount, pins, (enabled, focusable, hit_testable), pin._native())

    def set_pin(self, node, pin):
        self._update_stock(lib.argand_pin_set, node, pin._native())

    def pin_report(self, node):
        """What became of a pin in the last publication."""
        with self._lock:
            out = ffi.new("ArgandPinReport *")
            check(lib.argand_pin_report(self._handle(), self._id(node), out))
            at = out.at
            return PinReport(PinState(out.state), (at.origin.x, at.origin.y, at.size.columns, at.size.rows), int(out.side),
                             out.depth)
