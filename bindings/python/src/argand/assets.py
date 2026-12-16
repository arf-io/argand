"""Asset decoders: named palettes, TheDraw fonts, TrueType and OpenType outline fonts and cell art.

Every decoder takes counted bytes and returns an owned object, closed explicitly or by its context manager.
Malformed input is `NativeError` INVALID_ARGUMENT and an oversized input OUT_OF_RANGE; a failed decode leaves
nothing allocated. `CellArt` mounts as a stock leaf that measures to its art (`Tree.mount_cell_art`) and
`OutlineFont.draw` draws large type onto a `Canvas`, so it renders through the stock samplers.
"""

from dataclasses import dataclass
from enum import IntEnum
from threading import RLock

from ._base import check, counted, ensure_abi
from ._values import cell_point, cell_size, cell_style, rgba, rgba_tuple, text_of
from .canvas import CanvasInk
from .mix import MixRules
from .raw import ffi, lib


class _Owned:
    """A native object released by `close` or a context manager."""

    _noun = "object"

    def _adopt(self, native, destroy):
        self._native = ffi.gc(native, destroy)
        self._lock = RLock()

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError(f"Argand {self._noun} is closed")
        return self._native

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()


def parse_hex_color(text):
    """"#rrggbb" or "#rgb" in either case, as an opaque (r, g, b, a)."""
    owner, view = counted(text)
    out = ffi.new("ArgandRgba *")
    check(lib.argand_color_parse_hex(view, out))
    return rgba_tuple(out)


def xterm_color(index):
    """Entry 0..255 of the xterm palette: the 16 VGA colors, the 6x6x6 cube and the 24 grays."""
    out = ffi.new("ArgandRgba *")
    check(lib.argand_palette_xterm(index, out))
    return rgba_tuple(out)


@dataclass(frozen=True)
class NamedPalette:
    id: str
    name: str
    group: str
    note: str
    background: tuple
    ink: tuple
    colors: tuple


def _palette(native):
    return NamedPalette(text_of(native.id), text_of(native.name), text_of(native.group), text_of(native.note),
                        rgba_tuple(native.background), rgba_tuple(native.ink),
                        tuple(rgba_tuple(native.colors.colors[i]) for i in range(native.colors.count)))


class PaletteSet(_Owned):
    """Named palettes in the palettes.json format: a JSON array of objects with a string "id", an array
    "colors" of "#rrggbb" strings or 0..0xffffff integers, and optional "background", "ink", "name", "group"
    and "note". An absent background or ink has alpha zero."""

    _noun = "palette set"

    def __init__(self, json_text, *, max_palettes=0, max_colors=0):
        ensure_abi()
        owner, view = counted(json_text)
        limits = ffi.new("ArgandPaletteLimits *", {"max_palettes": max_palettes, "max_colors": max_colors})
        out = ffi.new("ArgandPaletteSet **")
        check(lib.argand_palette_set_decode_json(view, limits, ffi.NULL, out))
        self._adopt(out[0], lib.argand_palette_set_destroy)

    def __len__(self):
        return int(lib.argand_palette_set_count(self._handle()))

    def entry(self, index):
        out = ffi.new("ArgandNamedPalette *")
        check(lib.argand_palette_set_entry(self._handle(), index, out))
        return _palette(out)

    def find(self, palette_id):
        out = ffi.new("ArgandNamedPalette *")
        owner, view = counted(palette_id)
        check(lib.argand_palette_set_find(self._handle(), view, out))
        return _palette(out)


class TdfKind(IntEnum):
    OUTLINE = lib.ARGAND_TDF_OUTLINE
    BLOCK = lib.ARGAND_TDF_BLOCK
    COLOR = lib.ARGAND_TDF_COLOR


@dataclass(frozen=True)
class TdfFontInfo:
    name: str
    kind: TdfKind
    spacing: int
    height: int
    glyphs: int


class CellArt(_Owned):
    """A rectangle of retained cells, each one Unicode scalar with its own ink and background. Scalar zero
    is a transparent cell that leaves whatever is beneath it."""

    _noun = "cell art"

    def __init__(self, columns, rows):
        ensure_abi()
        out = ffi.new("ArgandCellArt **")
        check(lib.argand_cell_art_create(ffi.NULL, cell_size((columns, rows)), out))
        self._adopt(out[0], lib.argand_cell_art_destroy)

    @classmethod
    def _wrap(cls, native):
        art = cls.__new__(cls)
        art._adopt(native, lib.argand_cell_art_destroy)
        return art

    @classmethod
    def decode_ansi(cls, text, *, max_columns=0, max_rows=0, max_cells=0):
        """Decode ANSI art: UTF-8 with SGR color (16 colors with bold brightening, xterm 256 and 24-bit),
        CR and LF. Other escape sequences are discarded; rows are padded with transparent cells. Unstyled ink
        is 0xdddddd on black."""
        ensure_abi()
        owner, view = counted(text)
        options = ffi.new("ArgandAnsiArtOptions *", {"max_columns": max_columns, "max_rows": max_rows,
                                                   "max_cells": max_cells})
        out = ffi.new("ArgandCellArt **")
        check(lib.argand_cell_art_decode_ansi(view, options, ffi.NULL, out))
        return cls._wrap(out[0])

    @classmethod
    def from_words(cls, words, columns, rows):
        """Cell-art command data: three words per cell, row-major, each
        [scalar, foreground RGB24, background RGB24]."""
        ensure_abi()
        data = ffi.new("uint32_t[]", list(words))
        out = ffi.new("ArgandCellArt **")
        check(lib.argand_cell_art_from_words(data, len(words), cell_size((columns, rows)), ffi.NULL, out))
        return cls._wrap(out[0])

    @property
    def size(self):
        view = lib.argand_cell_art_view(self._handle())
        return view.size.columns, view.size.rows

    def cell(self, at):
        """(scalar, foreground, background) of one cell."""
        view = lib.argand_cell_art_view(self._handle())
        columns, rows = view.size.columns, view.size.rows
        x, y = at
        if not (0 <= x < columns and 0 <= y < rows):
            raise IndexError(at)
        cell = view.cells[y * columns + x]
        return int(cell.scalar), rgba_tuple(cell.foreground), rgba_tuple(cell.background)

    def set(self, at, scalar, foreground=(221, 221, 221, 255), background=(0, 0, 0, 255)):
        cell = {"scalar": scalar, "foreground": rgba(foreground), "background": rgba(background)}
        check(lib.argand_cell_art_set(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], cell))

    def text(self):
        """Each row as text, a space for each transparent cell."""
        columns, rows = self.size
        return ["".join(chr(self.cell((x, y))[0]) if self.cell((x, y))[0] else " " for x in range(columns))
                for y in range(rows)]

    def _options(self, opacity, mix, keep, owner):
        view = lib.argand_cell_art_view(self._handle())
        record = {"art": {"cells": view.cells, "size": view.size}, "opacity": opacity,
                  "mix": mix._record(owner, keep)}
        return ffi.new("ArgandCellArtOptions *", record)


class TdfFontSet(_Owned):
    """TheDraw fonts (.tdf): large lettering made of CP437 character cells. A file holds one or more fonts."""

    _noun = "TheDraw font set"

    def __init__(self, data):
        ensure_abi()
        owner, view = counted(data)
        out = ffi.new("ArgandTdfFontSet **")
        check(lib.argand_tdf_decode(view, ffi.NULL, out))
        self._adopt(out[0], lib.argand_tdf_destroy)

    def __len__(self):
        return int(lib.argand_tdf_font_count(self._handle()))

    def info(self, font):
        out = ffi.new("ArgandTdfFontInfo *")
        check(lib.argand_tdf_font_info(self._handle(), font, out))
        return TdfFontInfo(text_of(out.name), TdfKind(out.kind), int(out.spacing), int(out.height), int(out.glyphs))

    def render(self, text, *, font=0, foreground=(221, 221, 221, 255), background=(0, 0, 0, 255), outline=None,
               extra_spacing=0, space_columns=0, transparent_blanks=False, ice_colors=False):
        """Lay `text` out in the chosen font as `CellArt`. `outline` is the 18 scalars mapping an outline
        font's codes 'A'..'R' to characters; `foreground` and `background` color block and outline glyphs and
        gaps (a color font carries its own)."""
        glyphs = ffi.new("ArgandTdfOutlineStyle *", {"glyphs": list(outline)}) if outline is not None else ffi.NULL
        options = ffi.new("ArgandTdfTextOptions *", {
            "font": font, "colors": cell_style(foreground, background), "outline": glyphs,
            "extra_spacing": extra_spacing, "space_columns": space_columns,
            "transparent_blanks": transparent_blanks, "ice_colors": ice_colors})
        owner, view = counted(text)
        out = ffi.new("ArgandCellArt **")
        check(lib.argand_tdf_render(self._handle(), view, options, ffi.NULL, out))
        return CellArt._wrap(out[0])


def cp437_scalar(byte):
    """The Unicode scalar for one CP437 byte, with the graphic forms for 1..31 and 127."""
    return int(lib.argand_cp437_scalar(byte))


@dataclass(frozen=True)
class OutlineMetrics:
    units_per_em: int
    ascender: int
    descender: int
    line_gap: int
    glyphs: int


class OutlineFont(_Owned):
    """A TrueType (sfnt 0x00010000 or 'true') or OpenType CFF ('OTTO') font, copied and validated table by
    table. Text maps one scalar to one glyph; kern format 0 pairs apply, GPOS kerning and shaping do not."""

    _noun = "outline font"

    def __init__(self, data):
        ensure_abi()
        owner, view = counted(data)
        out = ffi.new("ArgandOutlineFont **")
        check(lib.argand_outline_font_decode(view, ffi.NULL, out))
        self._adopt(out[0], lib.argand_outline_font_destroy)

    @property
    def metrics(self):
        out = ffi.new("ArgandOutlineFontMetrics *")
        check(lib.argand_outline_font_metrics(self._handle(), out))
        return OutlineMetrics(int(out.units_per_em), int(out.ascender), int(out.descender), int(out.line_gap),
                              int(out.glyphs))

    def glyph(self, scalar):
        """The glyph index for a scalar; glyph zero (.notdef) when the font does not map it."""
        out = ffi.new("uint32_t *")
        check(lib.argand_outline_font_glyph(self._handle(), scalar, out))
        return int(out[0])

    def advance(self, glyph):
        out = ffi.new("int32_t *")
        check(lib.argand_outline_font_advance(self._handle(), glyph, out))
        return int(out[0])

    def kerning(self, left, right):
        out = ffi.new("int32_t *")
        check(lib.argand_outline_font_kerning(self._handle(), left, right, out))
        return int(out[0])

    def _options(self, size, x, y, aspect, ink, threshold, coverage_alpha, oversample, kerning, tracking, keep):
        return ffi.new("ArgandOutlineTextOptions *", {
            "size": size, "x": x, "y": y, "aspect": aspect, "ink": ink._native(keep), "threshold": threshold,
            "coverage_alpha": coverage_alpha, "oversample": oversample, "kerning": kerning, "tracking": tracking})

    def draw(self, canvas, text, size, *, x=0.0, y=0.0, aspect=0.0, ink=CanvasInk((255, 255, 255, 255)),
             threshold=0.0, coverage_alpha=False, oversample=0, kerning=False, tracking=0.0):
        """Draw UTF-8 text onto a canvas, in samples: `size` samples per em, (x, y) the left of the first glyph on
        the baseline, `aspect` the vertical scale (zero is 1). Returns the pen travel in samples."""
        keep = []
        owner, view = counted(text)
        advance = ffi.new("double *")
        options = self._options(size, x, y, aspect, ink, threshold, coverage_alpha, oversample, kerning, tracking, keep)
        check(lib.argand_outline_text_draw(self._handle(), canvas._handle(), view, options, advance))
        return advance[0]

    def measure(self, text, size, *, aspect=0.0, kerning=False, tracking=0.0, oversample=0):
        """The width in samples the same `draw` call would advance."""
        keep = []
        owner, view = counted(text)
        advance = ffi.new("double *")
        options = self._options(size, 0.0, 0.0, aspect, CanvasInk((255, 255, 255, 255)), 0.0, False, oversample,
                                kerning, tracking, keep)
        check(lib.argand_outline_text_measure(self._handle(), view, options, advance))
        return advance[0]


class AssetsMixin:
    """Tree methods for cell art."""

    def mount_cell_art(self, art, *, opacity=1.0, mix=MixRules(), parent=None, enabled=True, focusable=False,
                       hit_testable=False):
        """A stock leaf that measures to its art and draws it at its origin. The cells are copied. An opacity
        below 1 mixes ink and background over the cell beneath by `mix`."""
        keep = []
        node = self._mount_stock(lib.argand_cell_art_mount, parent, (enabled, focusable, hit_testable),
                                 art._options(opacity, mix, keep, self))
        self.retain(node, "cell_art", *keep)
        return node

    def update_cell_art(self, node, art, *, opacity=1.0, mix=MixRules()):
        keep = []
        self._update_stock(lib.argand_cell_art_update, node, art._options(opacity, mix, keep, self))
        self.retain(node, "cell_art", *keep)
