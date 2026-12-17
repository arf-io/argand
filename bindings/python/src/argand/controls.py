"""Stock controls, indicators and containers with their skins.

Each `*Options` record mirrors the C options and replaces every option when
passed to a setter. Colors are (r, g, b, a) tuples or 0xRRGGBB; a style is a
(foreground, background) pair. An unset style is fully transparent, as in
the C zero record. Mounted through `Tree.mount_*`, changed through
`Tree.set_*`, read back through the getters.
"""

from dataclasses import dataclass, field

from ._base import check, counted
from ._bridge import Hooks
from ._values import cell_style, rgba, style_tuple, mount_options
from .raw import ffi, lib
from . import shade  # noqa: F401  (registers the cell shade bridge)
from .skin import (BorderGlyphs, ControlStyle, GlyphPattern, GlyphRamp, glyph_native, glyph_text)

CLEAR = ((0, 0, 0, 0), (0, 0, 0, 0))


@dataclass(frozen=True)
class ProgressOptions:
    """A bar that fills from the left or the top, or from the far end when reversed.

    The ramp resolves the boundary cell: its first step is drawn in the
    remaining colors, every later step in the filled foreground over the
    remaining background. The stock ramp is eighth blocks; `ascii` draws '-' and '#'."""

    value: int = 0
    maximum: int = 100
    filled: tuple = CLEAR
    remaining: tuple = CLEAR
    vertical: bool = False
    reversed: bool = False
    ascii: bool = False
    ramp: GlyphRamp = field(default_factory=GlyphRamp)

    def _native(self, keep):
        return {"value": self.value, "maximum": self.maximum, "filled": cell_style(*self.filled),
                "remaining": cell_style(*self.remaining), "vertical": self.vertical,
                "reversed": self.reversed, "ascii": self.ascii, "ramp": self.ramp._native(keep)}

    @classmethod
    def _read(cls, native):
        # The bar's own steps, copied out before anything sets it again.
        steps = tuple(glyph_text(native.ramp.steps[i]) for i in range(native.ramp.count))
        return cls(native.value, native.maximum, style_tuple(native.filled), style_tuple(native.remaining),
                   bool(native.vertical), bool(native.reversed), bool(native.ascii), GlyphRamp(steps))


@dataclass(frozen=True)
class ScrollBarOptions:
    """A scroll bar. The stock track is a light line that turns heavy under focus and
    the thumb is a full block; the glyph fields replace any of the four, `ascii` draws
    '.', '#' and a focused '@'."""

    content: int = 0
    viewport: int = 0
    offset: int = 0
    thumb: tuple = CLEAR
    track: tuple = CLEAR
    vertical: bool = False
    ascii: bool = False
    thumb_glyph: str = ""
    track_glyph: str = ""
    focused_thumb_glyph: str = ""
    focused_track_glyph: str = ""

    def _native(self):
        return {"content": self.content, "viewport": self.viewport, "offset": self.offset,
                "thumb": cell_style(*self.thumb), "track": cell_style(*self.track),
                "vertical": self.vertical, "ascii": self.ascii,
                "thumb_glyph": glyph_native(self.thumb_glyph), "track_glyph": glyph_native(self.track_glyph),
                "focused_thumb_glyph": glyph_native(self.focused_thumb_glyph),
                "focused_track_glyph": glyph_native(self.focused_track_glyph)}

    @classmethod
    def _read(cls, native):
        return cls(native.content, native.viewport, native.offset, style_tuple(native.thumb),
                   style_tuple(native.track), bool(native.vertical), bool(native.ascii),
                   glyph_text(native.thumb_glyph), glyph_text(native.track_glyph),
                   glyph_text(native.focused_thumb_glyph), glyph_text(native.focused_track_glyph))


@dataclass(frozen=True)
class CursorOptions:
    """A blinking cursor on caller ticks (a zero phase leaves it steady); the glyph defaults to a full block."""

    style: tuple = CLEAR
    phase_us: int = 0
    visible: bool = True
    glyph: str = ""

    def _native(self):
        return {"style": cell_style(*self.style), "phase_us": self.phase_us, "visible": self.visible,
                "glyph": glyph_native(self.glyph)}


@dataclass(frozen=True)
class WaitOptions:
    """A wait indicator. The frames default to a four-step braille spinner, or the ASCII bar
    when `ascii` is set. `frames` is a pattern (its own offset and step are unused);
    `sequence`, one grapheme cluster per frame, takes precedence when nonempty. A positive
    `ink_alpha` mixes the ink over the cell beneath in place of the style colors."""

    style: tuple = CLEAR
    phase_us: int = 0
    ascii: bool = False
    frames: GlyphPattern = field(default_factory=GlyphPattern)
    sequence: str = ""
    ink: tuple = (0, 0, 0, 0)
    ink_alpha: float = 0.0

    def _native(self, keep):
        owner, view = counted(self.sequence)
        keep.append(owner)
        return {"style": cell_style(*self.style), "phase_us": self.phase_us, "ascii": self.ascii,
                "frames": self.frames._native(keep), "sequence": view, "ink": rgba(self.ink),
                "ink_alpha": self.ink_alpha}


@dataclass(frozen=True)
class RuleOptions:
    """A rule. The glyph defaults to a light line, or ASCII; a pattern repeats along the rule and
    travels when it has a step."""

    vertical: bool = False
    ascii: bool = False
    color: tuple = CLEAR
    pattern: GlyphPattern = field(default_factory=GlyphPattern)

    def _native(self, keep):
        return {"vertical": self.vertical, "ascii": self.ascii, "color": cell_style(*self.color),
                "pattern": self.pattern._native(keep)}


@dataclass(frozen=True)
class PanelOptions:
    """A filled, optionally framed panel with at most one child.

    `background` is a shade (see `argand.shade`) drawn over the fill and beneath the frame, so
    it can be glass over what is behind, a tint, a procedural fill or scanlines. `title` is
    drawn on the frame `title_inset` columns from its left edge (zero is one)."""

    fill: tuple = (0, 0, 0, 0)
    padding: tuple = (0, 0, 0, 0)
    framed: bool = False
    ascii: bool = False
    border: tuple = CLEAR
    title: str = ""
    title_style: tuple = CLEAR
    glyphs: BorderGlyphs = field(default_factory=BorderGlyphs)
    background: object = None
    title_inset: int = 0

    def _native(self, owner, keep):
        title, title_view = counted(self.title)
        keep.append(title)
        record = {
            "fill": rgba(self.fill),
            "padding": dict(zip(("left", "top", "right", "bottom"), self.padding, strict=True)),
            "framed": self.framed, "ascii": self.ascii, "border": cell_style(*self.border),
            "title": {"text": title_view, "style": {
                "width": {"ambiguous": lib.ARGAND_WIDTH_ONE, "emoji": lib.ARGAND_WIDTH_TWO},
                "wrap": lib.ARGAND_WRAP_NONE, "align": lib.ARGAND_ALIGN_START,
                "direction": lib.ARGAND_DIRECTION_AUTO, "tab_stop": 4, "color": cell_style(*self.title_style)}},
            "glyphs": self.glyphs._native(), "title_inset": self.title_inset,
        }
        if self.background is not None:
            hooks = Hooks(owner, shade=self.background)
            keep.append(hooks)
            record["background"] = {"shade": lib.argand_py_cell_shade, "context": hooks.handle}
        native = ffi.new("ArgandPanelOptions *", record)
        keep.append(native)
        return native


class ControlsMixin:
    """Tree methods for the stock controls, indicators and containers."""

    def _mount_stock(self, function, parent, flags, *arguments):
        with self._lock:
            out = ffi.new("ArgandNodeId *")
            self._finish(self._call(function, self._id(parent), mount_options(*flags), *arguments, out))
            return self._node(out[0])

    def _update_stock(self, function, node, *arguments):
        with self._lock:
            self._finish(self._call(function, self._id(node), *arguments))

    def _read_stock(self, function, node, out):
        with self._lock:
            check(function(self._handle(), self._id(node), out))
            return out

    # Indicators.

    def mount_progress(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        return self._mount_stock(lib.argand_progress_mount, parent, (enabled, focusable, hit_testable),
                                 ffi.new("ArgandProgressOptions *", options._native(keep))[0])

    def set_progress(self, node, options):
        keep = []
        self._update_stock(lib.argand_progress_set, node, ffi.new("ArgandProgressOptions *", options._native(keep))[0])

    def progress(self, node):
        return ProgressOptions._read(self._read_stock(lib.argand_progress_get, node, ffi.new("ArgandProgressOptions *")))

    def mount_scrollbar(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        return self._mount_stock(lib.argand_scrollbar_mount, parent, (enabled, focusable, hit_testable),
                                 ffi.new("ArgandScrollBarOptions *", options._native())[0])

    def set_scrollbar(self, node, options):
        self._update_stock(lib.argand_scrollbar_set, node, ffi.new("ArgandScrollBarOptions *", options._native())[0])

    def scrollbar(self, node):
        return ScrollBarOptions._read(self._read_stock(lib.argand_scrollbar_get, node,
                                                       ffi.new("ArgandScrollBarOptions *")))

    def mount_cursor(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        return self._mount_stock(lib.argand_cursor_mount, parent, (enabled, focusable, hit_testable),
                                 ffi.new("ArgandCursorOptions *", options._native())[0])

    def set_cursor(self, node, options):
        self._update_stock(lib.argand_cursor_set, node, ffi.new("ArgandCursorOptions *", options._native())[0])

    def mount_wait(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        return self._mount_stock(lib.argand_wait_mount, parent, (enabled, focusable, hit_testable),
                                 ffi.new("ArgandWaitOptions *", options._native(keep))[0])

    def set_wait(self, node, options):
        keep = []
        self._update_stock(lib.argand_wait_set, node, ffi.new("ArgandWaitOptions *", options._native(keep))[0])

    # Containers.

    def mount_rule(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        return self._mount_stock(lib.argand_rule_mount, parent, (enabled, focusable, hit_testable),
                                 ffi.new("ArgandRuleOptions *", options._native(keep))[0])

    def set_rule(self, node, options):
        keep = []
        self._update_stock(lib.argand_rule_set, node, ffi.new("ArgandRuleOptions *", options._native(keep))[0])

    def mount_panel(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_panel_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "panel", *keep)
        return node

    def set_panel(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_panel_set, node, native)
        self.retain(node, "panel", *keep)

    # Press and choice controls.

    def _control(self, function, parent, flags, label, style, *state):
        owner, view = counted(label)
        native = (style or ControlStyle())._native()
        return self._mount_stock(function, parent, flags, view, native, *state)

    def mount_button(self, label, *, style=None, parent=None, enabled=True, focusable=True, hit_testable=True):
        return self._control(lib.argand_button_mount, parent, (enabled, focusable, hit_testable), label, style)

    def mount_item(self, label, *, selected=False, style=None, parent=None, enabled=True, focusable=True,
                   hit_testable=True):
        return self._control(lib.argand_item_mount, parent, (enabled, focusable, hit_testable), label, style, selected)

    def mount_checkbox(self, label, *, checked=False, style=None, parent=None, enabled=True, focusable=True,
                       hit_testable=True):
        return self._control(lib.argand_checkbox_mount, parent, (enabled, focusable, hit_testable), label, style,
                             checked)

    def _configure(self, function, node, label, style):
        owner, view = counted(label)
        self._update_stock(function, node, view, (style or ControlStyle())._native())

    def configure_button(self, node, label, style=None):
        self._configure(lib.argand_button_configure, node, label, style)

    def configure_item(self, node, label, style=None):
        self._configure(lib.argand_item_configure, node, label, style)

    def configure_checkbox(self, node, label, style=None):
        self._configure(lib.argand_checkbox_configure, node, label, style)

    def button_pressed(self, node):
        return bool(self._read_stock(lib.argand_button_pressed, node, ffi.new("bool *"))[0])

    def item_selected(self, node):
        return bool(self._read_stock(lib.argand_item_get, node, ffi.new("bool *"))[0])

    def set_item(self, node, selected):
        self._update_stock(lib.argand_item_set, node, selected)

    def checkbox_checked(self, node):
        return bool(self._read_stock(lib.argand_checkbox_get, node, ffi.new("bool *"))[0])

    def set_checkbox(self, node, checked):
        self._update_stock(lib.argand_checkbox_set, node, checked)

    def _choice(self, kind, entries, selected, visible_rows, style, keep):
        views = []
        for entry in entries:
            label, disabled = (entry, False) if isinstance(entry, str) else entry
            owner, view = counted(label)
            keep.append(owner)
            views.append({"label": view, "disabled": disabled})
        array = ffi.new("ArgandChoiceEntry[]", views)
        native_style = (style or ControlStyle())._native()
        keep.extend((array, native_style))
        return ffi.new("ArgandChoiceOptions *", {
            "kind": kind, "entries": array, "count": len(views),
            "selected": lib.ARGAND_CHOICE_NONE if selected is None else selected,
            "visible_rows": visible_rows, "style": native_style})

    def mount_choice(self, kind, entries, *, selected=0, visible_rows=0, style=None, parent=None, enabled=True,
                     focusable=True, hit_testable=True):
        """Mount a list, radio group or select. `entries` are labels or (label, disabled) pairs;
        `selected` None selects nothing."""
        keep = []
        options = self._choice(kind, entries, selected, visible_rows, style, keep)
        return self._mount_stock(lib.argand_choice_mount, parent, (enabled, focusable, hit_testable), options)

    def configure_choice(self, node, kind, entries, *, selected=0, visible_rows=0, style=None):
        keep = []
        self._update_stock(lib.argand_choice_configure, node,
                           self._choice(kind, entries, selected, visible_rows, style, keep))

    def choice(self, node):
        """(selected, expanded); selected is None when nothing is."""
        state = self._read_stock(lib.argand_choice_get, node, ffi.new("ArgandChoiceState *"))
        return (None if state.selected == lib.ARGAND_CHOICE_NONE else int(state.selected)), bool(state.expanded)

    def set_choice(self, node, selected):
        self._update_stock(lib.argand_choice_set, node, lib.ARGAND_CHOICE_NONE if selected is None else selected)
