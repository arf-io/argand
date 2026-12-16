"""Palettes as whole pages: the page palettes, the palettes that ship with the SDK, and what changes the colors or the
characters of a tree that is already drawn.

A `PagePalette` has sixteen colors by the role each plays on a page. `ColorMap.story` takes everything drawn in one
page palette to another, and `Tree.set_color_map` shows a whole tree through it. `Tree.set_glyph_style` draws every
picture of a tree with other characters.
"""

from dataclasses import dataclass, fields, replace
from enum import IntEnum

from ._base import check, counted, ensure_abi
from ._values import rgba, rgba_tuple
from .assets import NamedPalette, _Owned, _palette
from .raw import ffi, lib


class GlyphStyle(IntEnum):
    """What pictures are drawn with: 3D views, simulations, plots, big digits, layers, skies and backgrounds. AS_DRAWN
    leaves each its own sampling; any other takes the place of all of them."""

    AS_DRAWN = lib.ARGAND_GLYPHS_AS_DRAWN
    CELL = lib.ARGAND_GLYPHS_CELL
    HALF_BLOCK = lib.ARGAND_GLYPHS_HALF_BLOCK
    QUADRANT = lib.ARGAND_GLYPHS_QUADRANT
    SEXTANT = lib.ARGAND_GLYPHS_SEXTANT
    OCTANT = lib.ARGAND_GLYPHS_OCTANT
    WEDGE = lib.ARGAND_GLYPHS_WEDGE
    BRAILLE = lib.ARGAND_GLYPHS_BRAILLE
    FINEST = lib.ARGAND_GLYPHS_FINEST
    SHAPES = lib.ARGAND_GLYPHS_SHAPES
    GLOW = lib.ARGAND_GLYPHS_GLOW
    SHADES = lib.ARGAND_GLYPHS_SHADES
    SHAPES_SEXTANTS = lib.ARGAND_GLYPHS_SHAPES_SEXTANTS


@dataclass(frozen=True)
class PagePalette:
    """Sixteen colors by role, darkest ground first. `name`, `title` and `subtitle` are empty for one of your own."""

    ink: tuple
    deep: tuple
    raised: tuple
    line: tuple
    faint: tuple
    dim: tuple
    text: tuple
    bright: tuple
    a: tuple
    b: tuple
    c: tuple
    d: tuple
    e: tuple
    good: tuple
    warn: tuple
    bad: tuple
    name: str = ""
    title: str = ""
    subtitle: str = ""

    @classmethod
    def _read(cls, native):
        def words(value):
            return ffi.string(value).decode("utf-8") if value != ffi.NULL else ""

        return cls(*(rgba_tuple(native.roles[i]) for i in range(lib.ARGAND_PAGE_ROLES)), words(native.name),
                   words(native.title), words(native.subtitle))

    def _native(self):
        """An owned ArgandPagePalette with the roles alone."""
        out = ffi.new("ArgandPagePalette *")
        for index, role in enumerate(_ROLES):
            out.roles[index] = rgba(getattr(self, role))
        return out

    def with_roles(self, **roles):
        """The same with other colors for some roles."""
        unknown = set(roles) - set(_ROLES)
        if unknown:
            raise ValueError(f"unknown role: {min(unknown)!r}")
        return replace(self, **roles)

    @classmethod
    def make(cls, colors, ground=(0, 0, 0, 0), ink=(0, 0, 0, 0)):
        """A page made of any list of colors (`argand_page_palette_make`). A ground or an ink with alpha zero is chosen
        from the list; with both given the list may be empty."""
        native = ffi.new("ArgandRgba[]", [rgba(color) for color in colors])
        out = ffi.new("ArgandPagePalette *")
        check(lib.argand_page_palette_make({"colors": native, "count": len(native)}, rgba(ground), rgba(ink), out))
        return cls._read(out)


_ROLES = tuple(field.name for field in fields(PagePalette))[:lib.ARGAND_PAGE_ROLES]


def page_palettes():
    """The SDK's own pages: velvet first."""
    out, pages = ffi.new("ArgandPagePalette *"), []
    for index in range(lib.argand_page_palette_count()):
        check(lib.argand_page_palette_get(index, out))
        pages.append(PagePalette._read(out))
    return tuple(pages)


def page_palette(name):
    """One of them by name: "tidal"."""
    index, out = ffi.new("size_t *"), ffi.new("ArgandPagePalette *")
    check(lib.argand_page_palette_find(name.encode("utf-8"), index))
    check(lib.argand_page_palette_get(index[0], out))
    return PagePalette._read(out)


def shipped_palettes():
    """The named palettes that ship with the SDK, as `NamedPalette`. `PagePalette.make(p.colors, p.background, p.ink)`
    makes a page of one."""
    out, palettes = ffi.new("ArgandNamedPalette *"), []
    for index in range(lib.argand_shipped_palette_count()):
        check(lib.argand_shipped_palette_get(index, out))
        palettes.append(_palette(out))
    return tuple(palettes)


def shipped_palette(palette_id):
    """One of them by its id."""
    owner, view = counted(palette_id)
    index, out = ffi.new("size_t *"), ffi.new("ArgandNamedPalette *")
    check(lib.argand_shipped_palette_find(view, index))
    check(lib.argand_shipped_palette_get(index[0], out))
    return _palette(out)


class ColorMap(_Owned):
    """A map from colors to colors. A pair's own color goes exactly to its partner and every other follows the pairs
    around it, so gradients and shaded pictures keep their shape. A tree that shows through one keeps it open."""

    _noun = "color map"

    def __init__(self, pairs):
        """`pairs` are (from, to) colors, 1 to 256 of them."""
        ensure_abi()
        native = ffi.new("ArgandColorPair[]", [{"from": rgba(before), "to": rgba(after)} for before, after in pairs])
        out = ffi.new("ArgandColorMap **")
        check(lib.argand_color_map_create(ffi.NULL, native, len(native), out))
        self._own(out[0])

    @classmethod
    def story(cls, before, after):
        """Every role of one `PagePalette` to the same role of another."""
        ensure_abi()
        out = ffi.new("ArgandColorMap **")
        check(lib.argand_color_map_story(ffi.NULL, before._native(), after._native(), out))
        made = cls.__new__(cls)
        made._own(out[0])
        return made

    def _own(self, native):
        self._adopt(native, lib.argand_color_map_destroy)
        self._pins = 0

    def _pin(self):
        with self._lock:
            self._handle()
            self._pins += 1

    def _unpin(self):
        with self._lock:
            self._pins -= 1

    def close(self):
        with self._lock:
            if self._pins:
                raise ValueError("a tree shows through this color map")
            super().close()

    def apply(self, color):
        """The color a color becomes."""
        with self._lock:
            return rgba_tuple(lib.argand_color_map_apply(self._handle(), rgba(color)))


class StoryMixin:
    """Tree methods that change how what is drawn looks: its characters and its colors."""

    @property
    def glyph_style(self):
        with self._lock:
            return GlyphStyle(lib.argand_tree_glyph_style(self._handle()))

    def set_glyph_style(self, style):
        """Draw every picture of the tree in one `GlyphStyle`. The next publish paints every node once."""
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_glyph_style, int(style)))

    def set_color_map(self, color_map):
        """Show the whole tree through a `ColorMap`, or as it is drawn with None. `frame` has the colors it gives."""
        with self._lock:
            native = color_map._handle() if color_map is not None else ffi.NULL
            self._finish(self._call(lib.argand_tree_set_color_map, native))
            if color_map is not None:
                color_map._pin()
            before = self._tree_retained.pop("color_map", None)
            if before is not None:
                before._unpin()
            if color_map is not None:
                self._tree_retained["color_map"] = color_map

    def set_own_colors(self, node, own=True):
        """Have a node keep its colors under a map, with all that is mounted in it: a swatch, whose color is what it
        is there to show."""
        self._update_stock(lib.argand_tree_set_own_colors, node, bool(own))


__all__ = ["ColorMap", "GlyphStyle", "NamedPalette", "PagePalette", "page_palette", "page_palettes", "shipped_palette",
           "shipped_palettes"]
