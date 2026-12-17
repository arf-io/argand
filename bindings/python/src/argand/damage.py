"""What a publish changed (<argand/damage.h>)."""

from dataclasses import dataclass
from enum import IntEnum

from .raw import ffi, lib


class DamageReason(IntEnum):
    """Why a publish changed every cell, or PARTIAL when only its rectangles changed."""

    PARTIAL = lib.ARGAND_DAMAGE_PARTIAL
    FIRST = lib.ARGAND_DAMAGE_FIRST
    RESIZE = lib.ARGAND_DAMAGE_RESIZE
    LAYOUT = lib.ARGAND_DAMAGE_LAYOUT
    UNNAMED = lib.ARGAND_DAMAGE_UNNAMED
    EXPLICIT = lib.ARGAND_DAMAGE_EXPLICIT
    POST_PROCESS = lib.ARGAND_DAMAGE_POST_PROCESS
    MOTION = lib.ARGAND_DAMAGE_MOTION
    GLYPHS = lib.ARGAND_DAMAGE_GLYPHS
    COLORS = lib.ARGAND_DAMAGE_COLORS
    HOOK = lib.ARGAND_DAMAGE_HOOK
    OVERLAP = lib.ARGAND_DAMAGE_OVERLAP
    BENEATH = lib.ARGAND_DAMAGE_BENEATH
    MANY = lib.ARGAND_DAMAGE_MANY
    REPLAN = lib.ARGAND_DAMAGE_REPLAN
    GAP = lib.ARGAND_DAMAGE_GAP

    @property
    def label(self):
        """The reason's name: "partial", "first", ... "gap"."""
        return ffi.string(lib.argand_damage_reason_name(self)).decode("ascii")


@dataclass(frozen=True)
class Damage:
    """What the tree's last successful publish changed. With PARTIAL every cell outside `rects` (x, y, columns,
    rows) is the generation before's; with any other reason every cell may differ."""

    generation: int
    reason: DamageReason
    rects: tuple


def read_damage(view):
    rects = tuple((view.rects[i].origin.x, view.rects[i].origin.y, view.rects[i].size.columns, view.rects[i].size.rows)
                  for i in range(view.count)) if view.count and view.rects != ffi.NULL else ()
    return Damage(int(view.generation), DamageReason(view.reason), rects)


__all__ = ["Damage", "DamageReason"]
