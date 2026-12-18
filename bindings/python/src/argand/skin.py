"""Glyph skins: the glyphs a stock component draws with.

Every skin field is optional. An empty glyph, ramp or pattern selects the
component's stock look, so a default skin always paints. A glyph is one
single-column grapheme cluster given as `str`; wide, multi-cluster,
zero-width and malformed text is refused here with `ValueError` instead
of waiting for the mount to fail.
"""

from dataclasses import dataclass
from enum import IntEnum

from ._values import cell_style
from .raw import ffi, lib

GLYPH_BYTES = int(lib.ARGAND_GLYPH_BYTES)
MARK_BYTES = int(lib.ARGAND_MARK_BYTES)


class RampKind(IntEnum):
    SOLID = lib.ARGAND_RAMP_SOLID
    EIGHTHS_RIGHT = lib.ARGAND_RAMP_EIGHTHS_RIGHT
    EIGHTHS_UP = lib.ARGAND_RAMP_EIGHTHS_UP
    BRAILLE_RIGHT = lib.ARGAND_RAMP_BRAILLE_RIGHT
    BRAILLE_UP = lib.ARGAND_RAMP_BRAILLE_UP
    SHADE = lib.ARGAND_RAMP_SHADE
    SQUARES = lib.ARGAND_RAMP_SQUARES
    LINE = lib.ARGAND_RAMP_LINE
    ASCII = lib.ARGAND_RAMP_ASCII


class BorderStyle(IntEnum):
    SQUARE = lib.ARGAND_BORDER_SQUARE
    ROUNDED = lib.ARGAND_BORDER_ROUNDED
    DOUBLE = lib.ARGAND_BORDER_DOUBLE
    HEAVY = lib.ARGAND_BORDER_HEAVY
    ASCII = lib.ARGAND_BORDER_ASCII


def glyph_native(text):
    """An ArgandGlyph for text; "" or None is the empty glyph (the stock one)."""
    if not text:
        return ffi.new("ArgandGlyph *")[0]
    encoded = text.encode("utf-8")
    glyph = lib.argand_glyph_utf8({"data": ffi.from_buffer("const char[]", encoded), "count": len(encoded)})
    if not glyph.length:
        raise ValueError(f"not a single-column grapheme cluster: {text!r}")
    return glyph


def glyph_text(native):
    """The text of an ArgandGlyph (struct value or pointer target)."""
    return ffi.string(native.utf8, native.length).decode("utf-8") if native.length else ""


def glyph_scalar(scalar):
    glyph = lib.argand_glyph_scalar(scalar)
    if not glyph.length:
        raise ValueError(f"not a single-column scalar: {scalar:#x}")
    return glyph_text(glyph)


@dataclass(frozen=True)
class GlyphRamp:
    """Coverage steps for one cell, from untouched (first) to full (last).

    An empty ramp selects the component's stock ramp. A bar with a nine-step
    ramp resolves an eighth of a cell; two steps give whole cells, and any
    number more resolve finer. A progress bar copies the steps."""

    steps: tuple = ()

    @classmethod
    def stock(cls, kind):
        native = lib.argand_glyph_ramp(RampKind(kind))
        return cls(tuple(glyph_text(native.steps[i]) for i in range(native.count)))

    def _native(self, keep):
        """The native record; its steps live in keep for the call."""
        steps = [glyph_native(glyph) for glyph in self.steps]
        array = ffi.new("ArgandGlyph[]", steps) if steps else ffi.NULL
        keep.append(array)
        return {"steps": array, "count": len(steps)}


@dataclass(frozen=True)
class GlyphPattern:
    """Glyphs repeated along a run of cells.

    Cell i shows glyphs[(i + offset + elapsed / step_us) mod count]; a
    nonzero step makes the pattern travel under full motion, and `backward`
    makes it travel toward the start. Any number of glyphs; none selects the
    component's stock glyph. A rule, a wait mark and a caret copy them."""

    glyphs: tuple = ()
    offset: int = 0
    step_us: int = 0
    backward: bool = False

    @classmethod
    def of(cls, text, step_us=0):
        """One glyph per scalar of text, as argand_glyph_pattern reads it."""
        encoded = text.encode("utf-8")
        # One glyph per scalar: the text's length in bytes is always enough.
        glyphs = ffi.new("ArgandGlyph[]", max(len(encoded), 1))
        native = ffi.new("ArgandGlyphPattern *")
        result = lib.argand_glyph_pattern(encoded, step_us, glyphs, len(encoded), native)
        if result != lib.ARGAND_RESULT_OK or not native.count:
            raise ValueError(f"not a glyph pattern: {text!r}")
        return cls(tuple(glyph_text(native.glyphs[i]) for i in range(native.count)), step_us=step_us)

    def _native(self, keep):
        """The native record; its glyphs live in keep for the call."""
        glyphs = [glyph_native(glyph) for glyph in self.glyphs]
        array = ffi.new("ArgandGlyph[]", glyphs) if glyphs else ffi.NULL
        keep.append(array)
        return {"glyphs": array, "count": len(glyphs), "offset": self.offset,
                "step_us": self.step_us, "backward": self.backward}


@dataclass(frozen=True)
class BorderGlyphs:
    """The six strokes of a rectangular frame; an empty one is the stock stroke."""

    horizontal: str = ""
    vertical: str = ""
    top_left: str = ""
    top_right: str = ""
    bottom_left: str = ""
    bottom_right: str = ""

    @classmethod
    def stock(cls, style):
        native = lib.argand_border_glyphs(BorderStyle(style))
        return cls(**{name: glyph_text(getattr(native, name)) for name in cls.__dataclass_fields__})

    def _native(self):
        return {name: glyph_native(getattr(self, name)) for name in self.__dataclass_fields__}


_MARK_FIELDS = ("button_open", "button_close", "item_off", "item_on", "checkbox_off", "checkbox_on",
                "radio_off", "radio_on", "list_off", "list_on", "choice_disabled", "select_closed",
                "select_open")


def mark_native(text):
    mark = lib.argand_mark_text((text or "").encode("utf-8"))
    if text and not mark.length:
        raise ValueError(f"not a control mark: {text!r}")
    return mark


@dataclass(frozen=True)
class ControlMarks:
    """Decorations drawn beside a control's label: runs of one-column scalars.

    A two-state control reserves the wider of its two marks. An empty mark
    draws nothing and reserves no columns."""

    button_open: str = ""
    button_close: str = ""
    item_off: str = ""
    item_on: str = ""
    checkbox_off: str = ""
    checkbox_on: str = ""
    radio_off: str = ""
    radio_on: str = ""
    list_off: str = ""
    list_on: str = ""
    choice_disabled: str = ""
    select_closed: str = ""
    select_open: str = ""

    @classmethod
    def stock(cls):
        """The stock ASCII marks, as a starting point to change with `dataclasses.replace`."""
        native = lib.argand_control_marks_default()
        return cls(**{name: ffi.string(getattr(native, name).utf8, getattr(native, name).length).decode("utf-8")
                      for name in _MARK_FIELDS})

    def _native(self):
        return {name: mark_native(getattr(self, name)) for name in _MARK_FIELDS}


@dataclass(frozen=True)
class ControlStyle:
    """Colors, width policy, marks and wrapping of a button, item, checkbox or choice.

    Each style is (foreground, background). Anything left as None keeps the
    SDK's default. Marks are drawn exactly as given when `marks` is set;
    otherwise the stock marks are drawn."""

    normal: tuple | None = None
    focused: tuple | None = None
    engaged: tuple | None = None
    ambiguous: int | None = None
    emoji: int | None = None
    marks: ControlMarks | None = None
    wrap: int | None = None

    def _native(self):
        """An owned ArgandControlStyle pointer, the default with the given parts replaced."""
        native = ffi.new("ArgandControlStyle *")
        native[0] = lib.argand_control_style_default()
        for name in ("normal", "focused", "engaged"):
            value = getattr(self, name)
            if value is not None:
                setattr(native, name, ffi.new("ArgandCellStyle *", cell_style(*value))[0])
        if self.ambiguous is not None:
            native.width.ambiguous = self.ambiguous
        if self.emoji is not None:
            native.width.emoji = self.emoji
        if self.wrap is not None:
            native.wrap = self.wrap
        if self.marks is not None:
            native.custom_marks = True
            native.marks = ffi.new("ArgandControlMarks *", self.marks._native())[0]
        return native
