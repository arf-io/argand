"""The color picker: a color in seven color spaces, chosen by key, press or drag, typed, or taken from a palette or
from the colors that go with another.

`Tree.mount_color_picker` mounts it whole, in one of its forms, or one piece alone. A person's change waits in the
intent queue: `Tree.peek_color_event` reads it until `pop_intent`.
"""

from dataclasses import dataclass, field
from enum import IntEnum, IntFlag

from ._base import check
from ._values import c_string, rgba, view_of
from .color import ColorSpace, GamutPolicy, SpaceColor
from .palettes import GlyphStyle, PagePalette
from .raw import ffi, lib

INTENT_COLOR = lib.ARGAND_INTENT_COLOR
ALPHA_CHANNEL = lib.ARGAND_COLOR_PICKER_ALPHA_CHANNEL


class PickerForm(IntEnum):
    """All of it in two columns, the same with a hue wheel, one column, a row for each channel, or one piece alone."""

    SHEET = lib.ARGAND_COLOR_PICKER_SHEET
    WHEEL = lib.ARGAND_COLOR_PICKER_WHEEL
    COLUMN = lib.ARGAND_COLOR_PICKER_COLUMN
    STRIP = lib.ARGAND_COLOR_PICKER_STRIP
    FIELD_ONLY = lib.ARGAND_COLOR_PICKER_FIELD_ONLY
    WHEEL_ONLY = lib.ARGAND_COLOR_PICKER_WHEEL_ONLY
    TRACK_ONLY = lib.ARGAND_COLOR_PICKER_TRACK_ONLY
    SWATCHES_ONLY = lib.ARGAND_COLOR_PICKER_SWATCHES_ONLY


class PickerPart(IntFlag):
    """What a SHEET, WHEEL or COLUMN has; zero is everything."""

    SPACES = lib.ARGAND_COLOR_PICKER_SPACES
    COMPARE = lib.ARGAND_COLOR_PICKER_COMPARE
    FIELD = lib.ARGAND_COLOR_PICKER_FIELD
    TRACKS = lib.ARGAND_COLOR_PICKER_TRACKS
    ALPHA = lib.ARGAND_COLOR_PICKER_ALPHA
    ENTRY = lib.ARGAND_COLOR_PICKER_ENTRY
    MATCHES = lib.ARGAND_COLOR_PICKER_MATCHES
    PALETTES = lib.ARGAND_COLOR_PICKER_PALETTES
    HINTS = lib.ARGAND_COLOR_PICKER_HINTS


class PaletteSets(IntFlag):
    """Which palettes are offered, in this order; zero is all of them."""

    OWN = lib.ARGAND_COLOR_PICKER_OWN
    PAGES = lib.ARGAND_COLOR_PICKER_PAGES
    SHIPPED = lib.ARGAND_COLOR_PICKER_SHIPPED


class PickerChange(IntFlag):
    """What an event came to. GIVEN is a palette for the program, by its index among those offered."""

    CHANGED = lib.ARGAND_COLOR_PICKER_CHANGED
    KEPT = lib.ARGAND_COLOR_PICKER_KEPT
    LEFT = lib.ARGAND_COLOR_PICKER_LEFT
    COPIED = lib.ARGAND_COLOR_PICKER_COPIED
    GIVEN = lib.ARGAND_COLOR_PICKER_GIVEN


PickerWord = IntEnum("PickerWord", {name[len("ARGAND_COLOR_WORD_"):]: getattr(lib, name) for name in dir(lib)
                                    if name.startswith("ARGAND_COLOR_WORD_")})
PickerWord.__doc__ = """Every word the picker writes but the names of the spaces and their channels."""


def picker_word(word):
    """The stock word, with its shorter forms after line breaks."""
    text = lib.argand_color_picker_word(int(word))
    if text == ffi.NULL:
        raise ValueError(f"no word {word}")
    return ffi.string(text).decode("utf-8")


@dataclass(frozen=True)
class ColorPickerOptions:
    """The defaults are the whole picker in velvet. `page` colors the picker itself. `palettes` are `NamedPalette`s of
    your own, `given` the index of the palette in use, and `words` maps a `PickerWord` to your own."""

    form: int = PickerForm.SHEET
    parts: int = 0
    spaces: tuple = ()
    channel: int = 0
    glyphs: int = GlyphStyle.AS_DRAWN
    page: PagePalette | None = None
    palette_sets: int = 0
    palettes: tuple = ()
    palette: int = 0
    give: bool = False
    given: int | None = None
    give_sets: int = 0
    gamut: int = GamutPolicy.CLIP
    dialog: bool = False
    opaque: bool = False
    few_colors: bool = False
    title: str | None = None
    words: dict = field(default_factory=dict)

    def _native(self, keep):
        page = self.page._native() if self.page is not None else ffi.NULL
        keep.append(page)
        palettes = ffi.NULL
        if self.palettes:
            palettes = ffi.new("ArgandNamedPalette[]", len(self.palettes))
            keep.append(palettes)
            for native, palette in zip(palettes, self.palettes, strict=True):
                colors = ffi.new("ArgandRgba[]", [rgba(color) for color in palette.colors])
                keep.append(colors)
                native.id, native.name = view_of(palette.id, keep), view_of(palette.name, keep)
                native.background, native.ink = rgba(palette.background), rgba(palette.ink)
                native.colors.colors, native.colors.count = colors, len(colors)
        words = ffi.NULL
        if self.words:
            words = ffi.new("char *[]", lib.ARGAND_COLOR_WORDS)
            keep.append(words)
            for word, text in self.words.items():
                words[int(word)] = c_string(text, keep)
            words = ffi.cast("const char *const *", words)
        spaces = 0
        for space in self.spaces:
            spaces |= 1 << int(space)
        native = ffi.new("ArgandColorPickerOptions *", {
            "form": int(self.form), "parts": int(self.parts), "spaces": spaces, "channel": self.channel,
            "glyphs": int(self.glyphs), "page": page, "palette_sets": int(self.palette_sets), "palettes": palettes,
            "palette_count": len(self.palettes), "palette": self.palette, "give": self.give,
            "given": 0 if self.given is None else self.given + 1, "give_sets": int(self.give_sets),
            "gamut": int(self.gamut), "dialog": self.dialog, "opaque": self.opaque, "few_colors": self.few_colors,
            "title": c_string(self.title, keep), "words": words})
        keep.append(native)
        return native


@dataclass(frozen=True)
class ColorEvent:
    """`palette` counts for GIVEN, `text` for COPIED: it is for the host's clipboard."""

    changes: PickerChange
    color: SpaceColor
    palette: int
    text: str


class ColorPickerMixin:
    """Tree methods for the color picker."""

    def mount_color_picker(self, color=SpaceColor(ColorSpace.OKLCH, (0.72, 0.13, 250.0)), options=ColorPickerOptions(), *,
                           parent=None, enabled=True, focusable=True, hit_testable=True):
        keep = []
        return self._mount_stock(lib.argand_color_picker_view_mount, parent, (enabled, focusable, hit_testable),
                                 options._native(keep), color._native())

    def configure_color_picker(self, node, options):
        """Other options, with the color and what the person is doing kept."""
        keep = []
        self._update_stock(lib.argand_color_picker_view_configure, node, options._native(keep))

    def picked_color(self, node):
        """The `SpaceColor` in the space it is chosen in."""
        return SpaceColor._read(self._read_stock(lib.argand_color_picker_view_get, node, ffi.new("ArgandColor *")))

    def set_picked_color(self, node, color):
        """Another color, as the program sets it: no event."""
        self._update_stock(lib.argand_color_picker_view_set, node, color._native())

    def peek_color_event(self):
        """The picker's event at the head of the intent queue, or None; it stays queued until `pop_intent`."""
        with self._lock:
            intent = ffi.new("ArgandIntentView *")
            if not lib.argand_tree_peek_intent(self._handle(), intent) or intent.kind != INTENT_COLOR:
                return None
            out = ffi.new("ArgandColorPickerEvent *")
            check(lib.argand_color_picker_event_decode(intent[0], out))
            return ColorEvent(PickerChange(out.changes), SpaceColor._read(out.color), int(out.palette),
                              ffi.string(out.text).decode("utf-8"))


__all__ = ["ALPHA_CHANNEL", "INTENT_COLOR", "ColorEvent", "ColorPickerOptions", "PaletteSets", "PickerChange",
           "PickerForm", "PickerPart", "PickerWord", "picker_word"]
