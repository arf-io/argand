"""One mix and flatten rule set: how a cell reads as one color and how a channel moves toward another."""

from dataclasses import dataclass
from enum import IntEnum

from ._base import counted
from ._bridge import Call, Hooks
from ._values import rgba, rgba_tuple
from .raw import ffi, lib


class MixRounding(IntEnum):
    STOCK = lib.ARGAND_MIX_ROUND_STOCK
    ROUND_NEAREST = lib.ARGAND_MIX_ROUND_NEAREST
    ROUND_WEIGHTED = lib.ARGAND_MIX_ROUND_WEIGHTED
    TRUNCATE_PERMILLE = lib.ARGAND_MIX_TRUNCATE_PERMILLE
    LINEAR_LIGHT = lib.ARGAND_MIX_LINEAR_LIGHT
    RATIO_NEAREST = lib.ARGAND_MIX_RATIO_NEAREST
    RATIO_FLOOR = lib.ARGAND_MIX_RATIO_FLOOR


class Flatten(IntEnum):
    STOCK = lib.ARGAND_FLATTEN_STOCK
    COVERAGE = lib.ARGAND_FLATTEN_COVERAGE
    HALF_BLOCKS = lib.ARGAND_FLATTEN_HALF_BLOCKS
    BACKGROUND = lib.ARGAND_FLATTEN_BACKGROUND
    SHAPES = lib.ARGAND_FLATTEN_SHAPES


@dataclass(frozen=True)
class GlyphInk:
    """How a glyph takes part in a mix: the share of the cell its ink fills,
    whether it tints the cell, and whether a fill that erases text spares it."""

    coverage: float
    tint: bool
    decorative: bool


@ffi.def_extern()
def argand_py_glyph_ink(user, glyph):
    hooks = ffi.from_handle(user)
    try:
        text = bytes(ffi.buffer(glyph.data, glyph.count)).decode("utf-8") if glyph.count else ""
        ink = hooks.callables["classify"](text)
        return {"coverage": ink.coverage, "tint": ink.tint, "decorative": ink.decorative}
    except BaseException as cause:
        hooks.fail("glyph ink", cause)
        return {"coverage": 0.0, "tint": False, "decorative": False}


@ffi.def_extern()
def argand_py_mix_fn(user, start, end, coverage):
    hooks = ffi.from_handle(user)
    try:
        return rgba(hooks.callables["mix"](rgba_tuple(start), rgba_tuple(end), coverage))
    except BaseException as cause:
        hooks.fail("mix", cause)
        return {"red": start.red, "green": start.green, "blue": start.blue, "alpha": start.alpha}


@dataclass(frozen=True)
class MixRules:
    """A zero record is the stock of whatever carries it.

    `scale` is coverage units per whole (zero is one); the RATIO rules need
    a whole number of units. `classify(text) -> GlyphInk` replaces the
    flatten rule and `mix(from, to, coverage)` the rounding rule, with
    colors as (r, g, b, a) tuples."""

    rounding: MixRounding = MixRounding.STOCK
    flatten: Flatten = Flatten.STOCK
    scale: int = 0
    classify: object = None
    mix: object = None

    def _record(self, owner, keep):
        hooks = Hooks(owner, classify=self.classify, mix=self.mix)
        keep.append(hooks)
        return {"rounding": self.rounding, "flatten": self.flatten, "scale": self.scale,
                "classify": lib.argand_py_glyph_ink if self.classify else ffi.NULL,
                "mix": lib.argand_py_mix_fn if self.mix else ffi.NULL, "user": hooks.handle}

    def _native(self, keep, owner=None):
        """An owned ArgandMixRules pointer whose callbacks report to owner (a throwaway call by default)."""
        native = ffi.new("ArgandMixRules *", self._record(owner or Call(), keep))
        keep.append(native)
        return native

    def valid(self):
        keep = []
        return bool(lib.argand_mix_rules_valid(self._native(keep)))  # the rules are only inspected, never called


def rgba_mix(start, end, coverage, rules=None):
    """`start` moved toward `end` by coverage / scale under the rules (argand_rgba_mix)."""
    call = Call()
    keep = []
    native = (rules or MixRules())._native(keep, call)
    result = lib.argand_rgba_mix(rgba(start), rgba(end), coverage, native)
    call._finish(lib.ARGAND_RESULT_OK)
    return rgba_tuple(result)


def glyph_ink(text):
    """The stock classification of a glyph (argand_glyph_ink)."""
    owner, view = counted(text)
    ink = lib.argand_glyph_ink(view)
    return GlyphInk(ink.coverage, bool(ink.tint), bool(ink.decorative))


def glyph_flatten(text, foreground, background, rules=None):
    """The one opaque color a cell reads as (argand_glyph_flatten)."""
    call = Call()
    keep = []
    owner, view = counted(text)
    native = (rules or MixRules())._native(keep, call)
    result = lib.argand_glyph_flatten(view, {"foreground": rgba(foreground), "background": rgba(background)}, native)
    call._finish(lib.ARGAND_RESULT_OK)
    return rgba_tuple(result)


class MixInk(IntEnum):
    KEEP = lib.ARGAND_MIX_INK_KEEP
    TINTED = lib.ARGAND_MIX_INK_TINTED
    ALL = lib.ARGAND_MIX_INK_ALL


class MixErase(IntEnum):
    NONE = lib.ARGAND_MIX_ERASE_NONE
    TEXT = lib.ARGAND_MIX_ERASE_TEXT
    ALL = lib.ARGAND_MIX_ERASE_ALL


@dataclass(frozen=True)
class MixOptions:
    """How paints mix over what is already in the frame. A zero record keeps glyphs and their ink and
    uses the stock rules. `width` is an (ambiguous, emoji) policy; zero writes every glyph one column."""

    ink: int = MixInk.KEEP
    erase: int = MixErase.NONE
    rules: MixRules = MixRules()
    width: tuple = (0, 0)

    def _record(self, owner, keep):
        return {"ink": self.ink, "erase": self.erase, "rules": self.rules._record(owner, keep),
                "width": {"ambiguous": self.width[0], "emoji": self.width[1]}}
