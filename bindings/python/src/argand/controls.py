"""Stock controls, indicators and containers with their skins.

Each `*Options` record mirrors the C options and replaces every option when
passed to a setter. Colors are (r, g, b, a) tuples or 0xRRGGBB; a style is a
(foreground, background) pair. An unset style is fully transparent, as in
the C zero record. Mounted through `Tree.mount_*`, changed through
`Tree.set_*`, read back through the getters.
"""

from dataclasses import dataclass, field

from ._base import check, copy_view, counted
from ._bridge import Hooks
from ._values import cell_style, rgba, style_tuple, mount_options
from .raw import ffi, lib
from . import shade  # noqa: F401  (registers the cell shade bridge)
from .skin import (BorderGlyphs, ControlStyle, GlyphPattern, GlyphRamp, glyph_native, glyph_text)

CLEAR = ((0, 0, 0, 0), (0, 0, 0, 0))


@dataclass(frozen=True)
class NotificationEvent:
    """A person's act on a notification card: an action performed (its id), or the card dismissed (action zero)."""

    dismissed: bool
    notification: int
    action: int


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


@dataclass(frozen=True)
class MenuItem:
    """One item of a menu. The items are an outline: `depth` 0 is on the bar, and an item's list is the items after
    it one deeper. `id` is the program's own number, given back when it is chosen."""

    label: str = ""
    shortcut: str = ""
    depth: int = 0
    id: int = 0
    separator: bool = False
    disabled: bool = False
    checked: bool = False


def menu_chosen(intent):
    """(id, index) of a menu's chosen item, or None when the intent is not a menu's."""
    if intent.kind != lib.ARGAND_INTENT_MENU:
        return None
    out = ffi.new("ArgandMenuChosen *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_menu_chosen_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return int(out.id), int(out.index)


def slider_changed(intent):
    """(value, high, thumb, done) of a slider a person moved, or None when the intent is not a slider's. done is True
    when the change is finished: a release, a cancel, a key or a typed number."""
    if intent.kind != lib.ARGAND_INTENT_SLIDER:
        return None
    out = ffi.new("ArgandSliderChange *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_slider_change_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return (float(out.value), float(out.high), int(out.thumb), bool(out.done))


def split_moved(intent):
    """(edge, at, done) of an edge a person moved, or None when the intent is not a split's. at is the cell the edge
    stands on, counted from the split's start; done is True when the move is finished: a release, a cancel, a key or
    a double press."""
    if intent.kind != lib.ARGAND_INTENT_SPLIT:
        return None
    out = ffi.new("ArgandSplitMove *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_split_move_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return (int(out.edge), int(out.at), bool(out.done))


def tab_selected(intent):
    """The index of the page a person selected in tabs, or None when the intent is not a tabs'."""
    if intent.kind != lib.ARGAND_INTENT_TABS:
        return None
    out = ffi.new("size_t *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_tabs_selected_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return int(out[0])


def accordion_toggled(intent):
    """(section, now open) for a section a person opened or closed, or None when the intent is not an accordion's."""
    if intent.kind != lib.ARGAND_INTENT_ACCORDION:
        return None
    out = ffi.new("ArgandAccordionToggled *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_accordion_toggled_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return (int(out.index), bool(out.open))


def crumb_chosen(intent):
    """The index of the part a person chose in a breadcrumb, or None when the intent is not a breadcrumb's."""
    if intent.kind != lib.ARGAND_INTENT_BREADCRUMB:
        return None
    out = ffi.new("size_t *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_breadcrumb_chosen_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return int(out[0])


def page_chosen(intent):
    """The page a person turned to on page numbers, or None when the intent is not theirs."""
    if intent.kind != lib.ARGAND_INTENT_PAGES:
        return None
    out = ffi.new("size_t *")
    payload = ffi.from_buffer(intent.payload)
    check(lib.argand_pages_chosen_decode({"kind": intent.kind, "payload": {"data": payload, "count": len(intent.payload)}}, out))
    return int(out[0])


def place(anchor, size, area, wanted=lib.ARGAND_PLACE_BELOW, align=lib.ARGAND_ALIGN_START):
    """The one placement rule of tooltips, popovers and menus. `anchor` and `area` are (x, y, columns, rows), `size` is
    (columns, rows). Returns ((x, y, columns, rows), side, moved, smaller)."""
    def rect(r):
        return {"origin": {"x": r[0], "y": r[1]}, "size": {"columns": r[2], "rows": r[3]}}
    out = ffi.new("ArgandPlaced *")
    check(lib.argand_place(rect(anchor), {"columns": size[0], "rows": size[1]}, rect(area), wanted, align, out))
    r = out.rect
    return (r.origin.x, r.origin.y, r.size.columns, r.size.rows), int(out.side), bool(out.moved), bool(out.smaller)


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

    def _peek_stock(self, kind, decode, event):
        """The decoded event at the head of the intent queue if it is of this kind, or None."""
        with self._lock:
            intent = ffi.new("ArgandEventIntentView *")
            if not lib.argand_tree_peek_event_intent(self._handle(), intent) or intent.intent.kind != kind:
                return None
            out = ffi.new(event)
            check(decode(intent[0], out))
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

    @staticmethod
    def _menu_items(items, keep):
        natives = []
        for item in items:
            label_owner, label = counted(item.label)
            shortcut_owner, shortcut = counted(item.shortcut)
            keep.extend((label_owner, shortcut_owner))
            flags = ((lib.ARGAND_MENU_SEPARATOR if item.separator else 0) | (lib.ARGAND_MENU_DISABLED if item.disabled else 0) |
                     (lib.ARGAND_MENU_CHECKED if item.checked else 0))
            natives.append({"label": label, "shortcut": shortcut, "id": item.id, "flags": flags, "depth": item.depth})
        array = ffi.new("ArgandMenuItem[]", natives) if natives else ffi.NULL
        keep.append(array)
        return array, len(natives)

    def _menu(self, items, hide_bar, ascii, style, keep):
        array, count = self._menu_items(items, keep)
        native_style = style._native() if style else ffi.NULL
        keep.append(native_style)
        return ffi.new("ArgandMenuOptions *", {"items": array, "count": count, "hide_bar": hide_bar,
                                               "ascii": ascii, "style": native_style})

    def mount_menu(self, items, *, hide_bar=False, ascii=False, style=None, parent=None, enabled=True, focusable=True,
                   hit_testable=True):
        """Mount a menu: a bar of `items` (MenuItem) over the children mounted on it, with dropdowns, menus in menus
        and a menu at the pointer. No style draws the stock palette."""
        keep = []
        return self._mount_stock(lib.argand_menu_mount, parent, (enabled, focusable, hit_testable),
                                 self._menu(items, hide_bar, ascii, style, keep))

    def configure_menu(self, node, items, *, hide_bar=False, ascii=False, style=None):
        """Replace the items and look; every list closes."""
        keep = []
        self._update_stock(lib.argand_menu_configure, node, self._menu(items, hide_bar, ascii, style, keep))

    def open_menu_at(self, node, point):
        self._update_stock(lib.argand_menu_open_at, node, {"x": point[0], "y": point[1]})

    def close_menu(self, node):
        self._update_stock(lib.argand_menu_close, node)

    def menu(self, node):
        """(lists open, highlighted item or None, taking keys)."""
        state = self._read_stock(lib.argand_menu_get, node, ffi.new("ArgandMenuState *"))
        return (int(state.open), None if state.highlighted == lib.ARGAND_MENU_NONE else int(state.highlighted),
                bool(state.active))

    def _palette_command(self, items, placeholder, ascii, style, keep):
        array, count = self._menu_items(items, keep)
        owner, view = counted(placeholder)
        native_style = style._native() if style else ffi.NULL
        keep.extend((owner, native_style))
        return ffi.new("ArgandPaletteCommandOptions *", {"items": array, "count": count, "placeholder": view,
                                                          "ascii": ascii, "style": native_style})

    def mount_palette_command(self, items, *, placeholder="", ascii=False, style=None, parent=None, enabled=True,
                              focusable=True, hit_testable=True):
        """Mount a command palette over a menu's `items` (MenuItem): each item without a list is a command, named by
        its path. Choosing one raises the menu's intent, which `menu_chosen` reads."""
        keep = []
        return self._mount_stock(lib.argand_palette_command_mount, parent, (enabled, focusable, hit_testable),
                                 self._palette_command(items, placeholder, ascii, style, keep))

    def configure_palette_command(self, node, items, *, placeholder="", ascii=False, style=None):
        """Replace the commands and look, keeping the query."""
        keep = []
        self._update_stock(lib.argand_palette_command_configure, node,
                           self._palette_command(items, placeholder, ascii, style, keep))

    def set_palette_query(self, node, query):
        """Replace the query (one line) and match it again."""
        owner, view = counted(query)  # the owner keeps the bytes alive through the call
        self._update_stock(lib.argand_palette_command_set_query, node, view)

    def palette_query(self, node):
        view = self._read_stock(lib.argand_palette_command_query, node, ffi.new("ArgandByteView *"))
        return copy_view(view[0]).decode("utf-8")

    def palette_command(self, node):
        """(commands, matches, highlighted item index or None)."""
        state = self._read_stock(lib.argand_palette_command_get, node, ffi.new("ArgandPaletteCommandState *"))
        return (int(state.commands), int(state.matches),
                None if state.highlighted == lib.ARGAND_MENU_NONE else int(state.highlighted))

    def palette_matches(self, node):
        """The item indexes of the matches, best first."""
        _, matches, _ = self.palette_command(node)
        out = ffi.new("size_t *")
        return [int(self._read_stock(lambda tree, id, o, rank=rank: lib.argand_palette_command_match(tree, id, rank, o),
                                     node, out)[0]) for rank in range(matches)]

    def _tabs(self, names, selected, ascii, style, keep):
        views = []
        for name in names:
            owner, view = counted(name)
            keep.append(owner)
            views.append(view)
        array = ffi.new("ArgandByteView[]", views) if views else ffi.NULL
        native_style = style._native() if style else ffi.NULL
        keep.extend((array, native_style))
        return ffi.new("ArgandTabsOptions *", {"names": array, "count": len(views), "selected": selected,
                                               "ascii": ascii, "style": native_style})

    def mount_tabs(self, names, *, selected=0, ascii=False, style=None, parent=None, enabled=True, focusable=True,
                   hit_testable=True):
        """Mount tabs: a row of `names` over the page of the selected one. The pages are the children mounted on it,
        in the order of the names. No style draws the stock palette."""
        keep = []
        return self._mount_stock(lib.argand_tabs_mount, parent, (enabled, focusable, hit_testable),
                                 self._tabs(names, selected, ascii, style, keep))

    def configure_tabs(self, node, names, *, selected=0, ascii=False, style=None):
        """Replace the names, the selection and the look; the list closes."""
        keep = []
        self._update_stock(lib.argand_tabs_configure, node, self._tabs(names, selected, ascii, style, keep))

    def select_tab(self, node, index):
        """Select a page from the program: no intent is emitted."""
        self._update_stock(lib.argand_tabs_select, node, index)

    def tabs(self, node):
        """(selected page, first name that does not fit, lit name in the open list or None, list open)."""
        state = self._read_stock(lib.argand_tabs_get, node, ffi.new("ArgandTabsState *"))
        return (int(state.selected), int(state.hidden),
                None if state.highlighted == lib.ARGAND_TABS_NONE else int(state.highlighted), bool(state.open))

    def _accordion(self, titles, open, single, fill, ascii, style, keep):
        views = []
        for title in titles:
            owner, view = counted(title)
            keep.append(owner)
            views.append(view)
        opened = set(open)
        if any(not 0 <= index < len(views) for index in opened):
            raise ValueError("an open section is one of the titles, counted from zero")
        array = ffi.new("ArgandByteView[]", views) if views else ffi.NULL
        flags = ffi.new("bool[]", [index in opened for index in range(len(views))]) if views else ffi.NULL
        native_style = style._native() if style else ffi.NULL
        keep.extend((array, flags, native_style))
        return ffi.new("ArgandAccordionOptions *", {"titles": array, "count": len(views), "open": flags, "single": single,
                                                    "fill": fill, "ascii": ascii, "style": native_style})

    def mount_accordion(self, titles, *, open=(), single=False, fill=False, ascii=False, style=None, parent=None,
                        enabled=True, focusable=True, hit_testable=True):
        """Mount an accordion: `titles` on rows of their own, each open section's body below its title. The bodies are
        the children mounted on it, in the order of the titles; `open` names the open sections, counted from zero.
        With `single` at most one is open; with `fill` the open bodies share the rows the titles leave."""
        keep = []
        return self._mount_stock(lib.argand_accordion_mount, parent, (enabled, focusable, hit_testable),
                                 self._accordion(titles, open, single, fill, ascii, style, keep))

    def configure_accordion(self, node, titles, *, open=(), single=False, fill=False, ascii=False, style=None):
        """Replace the titles, the open sections and the look."""
        keep = []
        self._update_stock(lib.argand_accordion_configure, node, self._accordion(titles, open, single, fill, ascii, style, keep))

    def set_section(self, node, index, open):
        """Open or close a section from the program: no intent is emitted."""
        self._update_stock(lib.argand_accordion_set, node, index, open)

    def section_open(self, node, index):
        """Whether a section is open."""
        return bool(self._read_stock_with(lib.argand_accordion_is_open, node, index, ffi.new("bool *"))[0])

    def accordion(self, node):
        """(current title, number of open sections)."""
        state = self._read_stock(lib.argand_accordion_get, node, ffi.new("ArgandAccordionState *"))
        return (int(state.current), int(state.opened))

    @staticmethod
    def _toasts(corner, shown, gap, margin):
        return ffi.new("ArgandToastsOptions *", {"corner": corner, "shown": shown, "gap": gap, "margin": margin})

    def mount_toasts(self, *, corner=0, shown=0, gap=0, margin=0, parent=None, enabled=True, focusable=False,
                     hit_testable=True):
        """Mount toasts: notification cards stacked in a corner (lib.ARGAND_TOASTS_*) over the content that is the
        other children, the newest nearest the corner. At most `shown` cards show, three when it is zero."""
        return self._mount_stock(lib.argand_toasts_mount, parent, (enabled, focusable, hit_testable),
                                 self._toasts(corner, shown, gap, margin))

    def configure_toasts(self, node, *, corner=0, shown=0, gap=0, margin=0):
        """Replace the corner, the number shown, the gap and the margin."""
        self._update_stock(lib.argand_toasts_configure, node, self._toasts(corner, shown, gap, margin))

    def post_toast(self, node, id, *, title="", message="", actions=(), columns=32, lasts=0, dismissible=True):
        """Post a card with a nonzero `id`: `actions` are (id, label) pairs, and a nonzero `lasts` (microseconds)
        sets it to expire that long after the tree's latest time. The cards that have gone are removed."""
        keep = []
        card = ffi.new("ArgandNotificationOptions *", lib.argand_notification_options_default())
        card.id = id
        for name, text in (("title", title), ("message", message)):
            owner, view = counted(text)
            keep.append(owner)
            setattr(card, name, view)
        if actions:
            native = ffi.new("ArgandNotificationAction[]", len(actions))
            for index, (action, label) in enumerate(actions):
                owner, view = counted(label)
                keep.append(owner)
                native[index].id = action
                native[index].label = view
            keep.append(native)
            card.actions = native
            card.action_count = len(actions)
        card.columns = columns
        card.dismissible = dismissible
        with self._lock:
            out = ffi.new("ArgandNodeId *")
            self._finish(self._call(lib.argand_toasts_post, self._id(node), card, lasts, out))
            return self._node(out[0])

    def peek_notification_event(self):
        """The notification card event at the head of the intent queue, or None: an action performed or the card
        dismissed by a person. It stays queued until `pop_intent`."""
        with self._lock:
            intent = ffi.new("ArgandEventIntentView *")
            if (not lib.argand_tree_peek_event_intent(self._handle(), intent)
                    or intent.intent.kind != lib.ARGAND_INTENT_NOTIFICATION):
                return None
            out = ffi.new("ArgandNotificationEvent *")
            check(lib.argand_notification_event_decode(intent[0], out))
            return NotificationEvent(int(out.kind) == lib.ARGAND_NOTIFICATION_DISMISSED_EVENT, int(out.notification),
                                     int(out.action))

    def toasts(self, node):
        """(cards in the stack, cards waiting)."""
        state = self._read_stock(lib.argand_toasts_get, node, ffi.new("ArgandToastsState *"))
        return int(state.shown), int(state.waiting)

    @staticmethod
    def _pages(count, current, ascii, style, keep):
        native_style = style._native() if style else ffi.NULL
        keep.append(native_style)
        return ffi.new("ArgandPagesOptions *", {"count": count, "current": current, "ascii": ascii, "style": native_style})

    def mount_pages(self, count, *, current=0, ascii=False, style=None, parent=None, enabled=True, focusable=True,
                    hit_testable=True):
        """Mount page numbers along one row, `count` pages with `current` (from zero) shown. Numbers that do not fit
        fold into an ellipsis, the first and the last kept."""
        keep = []
        return self._mount_stock(lib.argand_pages_mount, parent, (enabled, focusable, hit_testable),
                                 self._pages(count, current, ascii, style, keep))

    def configure_pages(self, node, count, *, current=0, ascii=False, style=None):
        """Replace the count, the page shown and the look; a page past the last is the last."""
        keep = []
        self._update_stock(lib.argand_pages_configure, node, self._pages(count, current, ascii, style, keep))

    def set_page(self, node, page):
        """Show a page from the program: no intent is emitted."""
        self._update_stock(lib.argand_pages_set, node, page)

    def pages(self, node):
        """(page shown, count)."""
        state = self._read_stock(lib.argand_pages_get, node, ffi.new("ArgandPagesState *"))
        return int(state.current), int(state.count)

    def _breadcrumb(self, parts, ascii, style, keep):
        views = []
        for part in parts:
            owner, view = counted(part)
            keep.append(owner)
            views.append(view)
        array = ffi.new("ArgandByteView[]", views) if views else ffi.NULL
        native_style = style._native() if style else ffi.NULL
        keep.extend((array, native_style))
        return ffi.new("ArgandBreadcrumbOptions *", {"parts": array, "count": len(views), "ascii": ascii, "style": native_style})

    def mount_breadcrumb(self, parts, *, ascii=False, style=None, parent=None, enabled=True, focusable=True,
                         hit_testable=True):
        """Mount a breadcrumb: the path `parts` along the top row over the content, the children mounted on it. Parts
        that do not fit fold into an ellipsis that lists them."""
        keep = []
        return self._mount_stock(lib.argand_breadcrumb_mount, parent, (enabled, focusable, hit_testable),
                                 self._breadcrumb(parts, ascii, style, keep))

    def configure_breadcrumb(self, node, parts, *, ascii=False, style=None):
        """Replace the parts and the look; the keys go to the last part and the list closes."""
        keep = []
        self._update_stock(lib.argand_breadcrumb_configure, node, self._breadcrumb(parts, ascii, style, keep))

    def breadcrumb(self, node):
        """(part the keys are on, (first folded part, end of the folded parts), lit part in the open list or None,
        list open)."""
        state = self._read_stock(lib.argand_breadcrumb_get, node, ffi.new("ArgandBreadcrumbState *"))
        return (int(state.current), (int(state.hidden_from), int(state.hidden_to)),
                None if state.highlighted == lib.ARGAND_BREADCRUMB_NONE else int(state.highlighted), bool(state.open))

    def _slider(self, minimum, maximum, step, page, value, high, range, vertical, show_value, ascii, style, keep):
        native_style = style._native() if style else ffi.NULL
        keep.append(native_style)
        return ffi.new("ArgandSliderOptions *", {"minimum": minimum, "maximum": maximum, "step": step, "page": page,
                                                 "value": value, "high": high, "range": range, "vertical": vertical,
                                                 "show_value": show_value, "ascii": ascii, "style": native_style})

    def mount_slider(self, *, minimum=0.0, maximum=0.0, step=0.0, page=0.0, value=0.0, high=0.0, range=False,
                     vertical=False, show_value=False, ascii=False, style=None, parent=None, enabled=True,
                     focusable=True, hit_testable=True):
        """Mount a slider: one value, or with range a low and a high end, between minimum and maximum (both zero:
        0 to 1), on whole steps from the minimum when step is not zero. No style draws the stock palette."""
        keep = []
        return self._mount_stock(lib.argand_slider_mount, parent, (enabled, focusable, hit_testable),
                                 self._slider(minimum, maximum, step, page, value, high, range, vertical, show_value,
                                              ascii, style, keep))

    def configure_slider(self, node, *, minimum=0.0, maximum=0.0, step=0.0, page=0.0, value=0.0, high=0.0, range=False,
                         vertical=False, show_value=False, ascii=False, style=None):
        """Replace everything, the value included; any drag and typing end without an intent."""
        keep = []
        self._update_stock(lib.argand_slider_configure, node,
                           self._slider(minimum, maximum, step, page, value, high, range, vertical, show_value, ascii,
                                        style, keep))

    def set_slider(self, node, value, high=None):
        """Set the value, and a range's high end, from the program: no intent is emitted."""
        self._update_stock(lib.argand_slider_set, node, float(value), float(value if high is None else high))

    def slider(self, node):
        """(value, high, thumb the keys move, thumbs held as bits, a number being typed)."""
        state = self._read_stock(lib.argand_slider_get, node, ffi.new("ArgandSliderState *"))
        return (float(state.value), float(state.high), int(state.thumb), int(state.dragged), bool(state.typing))

    def _split(self, shares, least, double_press_us, stacked, ascii, style, keep):
        shares, least = [float(x) for x in shares], [int(x) for x in least]
        count = max(len(shares), len(least))
        native_shares = ffi.new("double[]", shares + [1.0] * (count - len(shares))) if count else ffi.NULL
        native_least = ffi.new("uint32_t[]", least + [1] * (count - len(least))) if count else ffi.NULL
        native_style = style._native() if style else ffi.NULL
        keep += [native_shares, native_least, native_style]
        return ffi.new("ArgandSplitOptions *", {"shares": native_shares, "least": native_least, "count": count,
                                                "double_press_us": double_press_us, "stacked": stacked, "ascii": ascii,
                                                "style": native_style})

    def mount_split(self, *, shares=(), least=(), double_press_us=0, stacked=False, ascii=False, style=None,
                    parent=None, enabled=True, focusable=True, hit_testable=True):
        """Mount a split: its children are its parts, side by side, or one above another when stacked, each given
        its share of the room and never less than its least size in cells. A part past the lists has share 1 and
        least size 1; a second press on an edge within double_press_us (0: 400 ms) puts it back."""
        keep = []
        return self._mount_stock(lib.argand_split_mount, parent, (enabled, focusable, hit_testable),
                                 self._split(shares, least, double_press_us, stacked, ascii, style, keep))

    def configure_split(self, node, *, shares=(), least=(), double_press_us=0, stacked=False, ascii=False, style=None):
        """Replace everything, the shares included; a drag ends without an intent."""
        keep = []
        self._update_stock(lib.argand_split_configure, node,
                           self._split(shares, least, double_press_us, stacked, ascii, style, keep))

    def set_split(self, node, shares):
        """Set the shares from the program, as a saved arrangement: no intent is emitted, and a double press still
        puts an edge back where the configured shares place it."""
        shares = [float(x) for x in shares]
        self._update_stock(lib.argand_split_set, node, ffi.new("double[]", shares) if shares else ffi.NULL, len(shares))

    def split(self, node):
        """(parts, the edge the keys move, the edge a pointer holds or None)."""
        state = self._read_stock(lib.argand_split_get, node, ffi.new("ArgandSplitState *"))
        return (int(state.parts), int(state.edge), None if state.dragged == lib.ARGAND_SPLIT_NONE else int(state.dragged))

    def _tooltips(self, delay_us, width, below, style, keep):
        native_style = style._native() if style else ffi.NULL
        keep.append(native_style)
        return ffi.new("ArgandTooltipOptions *", {"delay_us": delay_us, "width": width, "below": below,
                                                  "style": native_style})

    def mount_tooltips(self, *, delay_us=0, width=0, below=False, style=None, parent=None, enabled=True,
                       hit_testable=True):
        """Mount a tooltip host: its children fill it, and any node inside it can be given a tip with set_tooltip.
        A tip shows beside its node when the pointer rests on it, or on anything inside it, for delay_us (0: 500 ms),
        or when a key leaves the focus there: above it, or below when below is set, as there is room, wrapped to
        width columns (0: 40). The host never takes the focus and emits nothing."""
        keep = []
        return self._mount_stock(lib.argand_tooltips_mount, parent, (enabled, False, hit_testable),
                                 self._tooltips(delay_us, width, below, style, keep))

    def configure_tooltips(self, node, *, delay_us=0, width=0, below=False, style=None):
        """Replace the delay, the width, the side and the look; the tips are kept."""
        keep = []
        self._update_stock(lib.argand_tooltips_configure, node, self._tooltips(delay_us, width, below, style, keep))

    def set_tooltip(self, host, node, text):
        """Give a node inside the host a tip, change it, or take it away with empty text. The text is copied; a node
        that is removed loses its tip."""
        owner, view = counted(text)
        self._update_stock(lib.argand_tooltip_set, host, self._id(node), view)

    def tooltips(self, node):
        """(the node whose tip shows or None, the node waiting for the delay or None, the number of tips)."""
        state = self._read_stock(lib.argand_tooltips_get, node, ffi.new("ArgandTooltipState *"))
        return (self._node(state.showing), self._node(state.waiting), int(state.tips))

    def split_sizes(self, node):
        """Each part's size in cells along the split at the last publication."""
        with self._lock:
            count = ffi.new("size_t *")
            check(lib.argand_split_sizes(self._handle(), self._id(node), ffi.NULL, 0, count))
            sizes = ffi.new("uint32_t[]", max(int(count[0]), 1))
            check(lib.argand_split_sizes(self._handle(), self._id(node), sizes, int(count[0]), count))
            return [int(sizes[i]) for i in range(int(count[0]))]

    def choice(self, node):
        """(selected, expanded); selected is None when nothing is."""
        state = self._read_stock(lib.argand_choice_get, node, ffi.new("ArgandChoiceState *"))
        return (None if state.selected == lib.ARGAND_CHOICE_NONE else int(state.selected)), bool(state.expanded)

    def set_choice(self, node, selected):
        self._update_stock(lib.argand_choice_set, node, lib.ARGAND_CHOICE_NONE if selected is None else selected)
