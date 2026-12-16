"""The prompt: a one-row marquee or a growing text box that draws a borrowed `Editor`.

Everything a prompt draws is mixed over what lies beneath: the fill, the border, labels, the gutter, the prefix,
the text, the selection and the caret. The caret has a shape (tint, glyph, glyph-on-space or hidden), a fixed,
pulsing or cycling ink, a blink, and an optional `style(CaretState)` callback that may change any member before it
is drawn. Accepted input can be reported as effect records ("typing weather") with `Tree.prompt_input_effects`.

Its field, selection and ink can be paints, with stock twinkling stars beneath the text, and no callback.

Every field of `PromptOptions` left as None keeps the SDK's default (`argand_prompt_options_default`: stock text and
caret colors, one marquee row, no chrome). A tint is a (color, alpha) pair. The tree keeps the editor alive for
as long as the node is mounted; closing it before the node is removed raises.
"""

from dataclasses import dataclass, field, fields
from enum import IntEnum

from ._base import counted
from ._bridge import Hooks, run
from ._values import cell_point, rgba, rgba_tuple, text_of, write_rgba
from .raw import ffi, lib
from .skin import BorderGlyphs, GlyphPattern, glyph_native, glyph_text, mark_native
from .status import CLEAR_TINT, _tint

MAX_LABELS = int(lib.ARGAND_PROMPT_MAX_LABELS)


class PromptFlow(IntEnum):
    MARQUEE = lib.ARGAND_PROMPT_MARQUEE
    GROW = lib.ARGAND_PROMPT_GROW
    GROW_WORDS = lib.ARGAND_PROMPT_GROW_WORDS


class PromptUnit(IntEnum):
    CLUSTER = lib.ARGAND_PROMPT_CLUSTER
    SCALAR = lib.ARGAND_PROMPT_SCALAR


class PromptShow(IntEnum):
    ALL = lib.ARGAND_PROMPT_SHOW_ALL
    BEFORE_CARET_TAIL = lib.ARGAND_PROMPT_SHOW_BEFORE_CARET_TAIL
    BEFORE_CARET_HEAD = lib.ARGAND_PROMPT_SHOW_BEFORE_CARET_HEAD


class PromptAnchor(IntEnum):
    TOP_LEFT = lib.ARGAND_PROMPT_TOP_LEFT
    TOP_RIGHT = lib.ARGAND_PROMPT_TOP_RIGHT
    BOTTOM_LEFT = lib.ARGAND_PROMPT_BOTTOM_LEFT
    BOTTOM_RIGHT = lib.ARGAND_PROMPT_BOTTOM_RIGHT


class LabelSource(IntEnum):
    TEXT = lib.ARGAND_PROMPT_LABEL_TEXT
    MODE = lib.ARGAND_PROMPT_LABEL_MODE
    STATUS = lib.ARGAND_PROMPT_LABEL_STATUS


class CaretShape(IntEnum):
    TINT = lib.ARGAND_CARET_TINT
    GLYPH = lib.ARGAND_CARET_GLYPH
    GLYPH_ON_SPACE = lib.ARGAND_CARET_GLYPH_ON_SPACE
    HIDDEN = lib.ARGAND_CARET_HIDDEN


class CaretInk(IntEnum):
    FIXED = lib.ARGAND_CARET_INK_FIXED
    PULSE = lib.ARGAND_CARET_INK_PULSE
    CYCLE = lib.ARGAND_CARET_INK_CYCLE


class PastePolicy(IntEnum):
    EACH = lib.ARGAND_PASTE_EACH
    BURST = lib.ARGAND_PASTE_BURST
    OFF = lib.ARGAND_PASTE_OFF


class InputEffectKind(IntEnum):
    TYPED = lib.ARGAND_INPUT_TYPED
    PASTED = lib.ARGAND_INPUT_PASTED
    DRAFTED = lib.ARGAND_INPUT_DRAFTED
    DELETED = lib.ARGAND_INPUT_DELETED
    SUBMITTED = lib.ARGAND_INPUT_SUBMITTED


@dataclass
class CaretState:
    """What the caret is about to draw. Change any member: `shape`, `glyph`, `color`, `alpha`, `tint_alpha` or
    `visible`. `under` is the document cluster at the caret (empty at the end or on a hard break)."""

    now: int
    motion: int
    cell: tuple
    under: str
    visible: bool
    shape: int
    glyph: str
    color: tuple
    alpha: float
    tint_alpha: float


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_caret_style(user, state):
    def body(hooks):
        value = CaretState(int(state.now), int(state.motion), (state.cell.x, state.cell.y), text_of(state.under),
                           bool(state.visible), CaretShape(state.shape), glyph_text(state.glyph),
                           rgba_tuple(state.color), state.alpha, state.tint_alpha)
        hooks.callables["style"](value)
        state.visible, state.shape = value.visible, value.shape
        state.glyph = glyph_native(value.glyph)
        write_rgba(state.color, value.color)
        state.alpha, state.tint_alpha = value.alpha, value.tint_alpha

    return run(user, "caret style", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_prompt_ink(user, cluster, now, color):
    def body(hooks):
        replacement = hooks.callables["ink"](int(cluster), int(now), rgba_tuple(color[0]))
        if replacement is not None:
            write_rgba(color[0], replacement)

    return run(user, "prompt ink", body)


@dataclass(frozen=True)
class PromptLabel:
    """One run of text at a fixed place; `offset` counts inward from the anchored corner."""

    text: str = ""
    anchor: int = PromptAnchor.TOP_LEFT
    offset: tuple = (0, 0)
    max_columns: int = 0
    ink: tuple = CLEAR_TINT
    above: bool = False
    source: int = LabelSource.TEXT


@dataclass(frozen=True)
class CaretOptions:
    """A default record is a steady tinted block in the stock engaged color; each None keeps that default."""

    shape: int | None = None
    glyph: str | None = None
    frames: GlyphPattern | None = None
    color: tuple | None = None
    secondary: tuple | None = None
    alpha: float | None = None
    tint_alpha: float | None = None
    ink: int | None = None
    ink_period_us: int | None = None
    blink_us: int | None = None
    duty: float | None = None
    erase_hidden: bool | None = None
    style: object = None


@dataclass(frozen=True)
class InputEffects:
    enabled: bool = False
    paste: int = PastePolicy.EACH
    intensity: float = 0.0
    limit: int = 0
    capacity: int = 0
    deletions: bool = False
    submissions: bool = False


@dataclass(frozen=True)
class PromptOptions:
    """`editor` (an `Editor`) is required and `keys` an optional `EditorKeys` (None enables no key commands).

    The prompt as a material, with no callback: `fill_paint`, `selection_paint` and `ink_paint` are
    `material.Paint` values sampled at `paint_origin` plus the cell, in place of the fill, selection and text
    colors. With `fill_index_rows` the fill's sample index is each row's distance from the caret's row; the ink's
    cluster n samples at `ink_index + ink_index_step * n` when there is no `ink` callback. `stars` (a
    `twinkle.CellStars`) draws stock twinkling cells over the fill and beneath the text. With any of these and no
    `repaint_us` the prompt repaints 30 times a second. `bare_marks` stores a combining mark alone in its cell."""

    editor: object = None
    keys: object = None
    flow: int | None = None
    unit: int | None = None
    min_rows: int | None = None
    max_rows: int | None = None
    extra_rows: int | None = None
    size_by_text_rows: bool | None = None
    overhang_rows: int | None = None
    insets: tuple | None = None
    fill: tuple | None = None
    framed: bool | None = None
    border: BorderGlyphs | None = None
    border_ink: tuple | None = None
    labels: tuple = ()
    gutter: tuple | None = None
    prefix: str | None = None
    prefix_ink: tuple | None = None
    text: tuple | None = None
    text_scrim: tuple | None = None
    show: int | None = None
    center: bool | None = None
    newline: str | None = None
    ink: object = None
    selection: tuple | None = None
    selection_above: bool | None = None
    caret: CaretOptions = field(default_factory=CaretOptions)
    submit_on_enter: bool | None = None
    effects: InputEffects | None = None
    repaint_us: int | None = None
    bare_marks: bool | None = None
    fill_paint: object = None
    selection_paint: object = None
    ink_paint: object = None
    fill_index_rows: bool | None = None
    ink_index: float | None = None
    ink_index_step: float | None = None
    stars: object = None
    paint_origin: tuple | None = None

    def _native(self, owner, keep):
        if self.editor is None:
            raise ValueError("a prompt draws an editor")
        native = ffi.new("ArgandPromptOptions *")
        native[0] = lib.argand_prompt_options_default()
        native.editor = self.editor._handle()
        native.keys = self.keys._native if self.keys is not None else ffi.NULL
        for name in ("flow", "unit", "min_rows", "max_rows", "extra_rows", "size_by_text_rows", "overhang_rows",
                     "framed", "show", "center", "selection_above", "submit_on_enter", "repaint_us", "bare_marks",
                     "fill_index_rows", "ink_index", "ink_index_step"):
            if getattr(self, name) is not None:
                setattr(native, name, getattr(self, name))
        if self.insets is not None:
            native.insets = dict(zip(("left", "top", "right", "bottom"), self.insets, strict=True))
        for name in ("fill", "border_ink", "prefix_ink", "text", "text_scrim", "selection"):
            if getattr(self, name) is not None:
                setattr(native, name, ffi.new("ArgandTint *", _tint(getattr(self, name)))[0])
        if self.border is not None:
            native.border = ffi.new("ArgandBorderGlyphs *", self.border._native())[0]
        if len(self.labels) > MAX_LABELS:
            raise ValueError(f"a prompt has at most {MAX_LABELS} labels")
        for index, label in enumerate(self.labels):
            text, view = counted(label.text)
            keep.append(text)
            native.labels[index] = {"text": view, "anchor": label.anchor, "offset": cell_point(label.offset),
                                    "max_columns": label.max_columns, "ink": _tint(label.ink),
                                    "above": label.above, "source": label.source}
        native.label_count = len(self.labels)
        if self.gutter is not None:
            enabled, min_columns, ink = self.gutter
            native.gutter = {"enabled": enabled, "min_columns": min_columns, "ink": _tint(ink)}
        if self.prefix is not None:
            native.prefix = mark_native(self.prefix)
        if self.newline is not None:
            native.newline = glyph_native(self.newline)
        hooks = Hooks(owner, ink=self.ink, style=self.caret.style)
        keep.append(hooks)
        if self.ink is not None:
            native.ink, native.ink_user = lib.argand_py_prompt_ink, hooks.handle
        caret = native.caret
        for name in ("shape", "alpha", "tint_alpha", "ink", "ink_period_us", "blink_us", "duty", "erase_hidden"):
            if getattr(self.caret, name) is not None:
                setattr(caret, name, getattr(self.caret, name))
        if self.caret.glyph is not None:
            caret.glyph = glyph_native(self.caret.glyph)
        if self.caret.frames is not None:
            caret.frames = ffi.new("ArgandGlyphPattern *", self.caret.frames._native())[0]
        for name in ("color", "secondary"):
            if getattr(self.caret, name) is not None:
                setattr(caret, name, rgba(getattr(self.caret, name)))
        if self.caret.style is not None:
            caret.style, caret.user = lib.argand_py_caret_style, hooks.handle
        for name in ("fill_paint", "selection_paint", "ink_paint"):
            if getattr(self, name) is not None:
                setattr(native, name, getattr(self, name)._native(owner, keep))
        if self.stars is not None:
            native.stars = self.stars._native(keep)
        if self.paint_origin is not None:
            native.paint_origin = cell_point(self.paint_origin)
        if self.effects is not None:
            native.effects = {name: getattr(self.effects, name) for name in
                              (f.name for f in fields(InputEffects))}
        keep.append(native)
        return native


@dataclass(frozen=True)
class InputEffect:
    """One accepted-input record, in frame coordinates, at the tree time of acceptance."""

    serial: int
    kind: InputEffectKind
    at: int
    cell: tuple
    offset: int
    text: str
    intensity: float


class PromptMixin:
    """Tree methods for the prompt."""

    def mount_prompt(self, options, *, parent=None, enabled=True, focusable=True, hit_testable=True):
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_prompt_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "prompt", options.editor, *keep)
        return node

    def set_prompt(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_prompt_set, node, native)
        self.retain(node, "prompt", options.editor, *keep)

    def prompt_draft(self, node, text, caret):
        """Replace the whole document and place the caret at a byte offset, as an accepted draft."""
        owner, view = counted(text)
        self._update_stock(lib.argand_prompt_draft, node, view, caret)

    def prompt_input_effects(self, node, capacity=64):
        """Move up to `capacity` queued records out, oldest first."""
        with self._lock:
            records = ffi.new("ArgandInputEffect[]", capacity)
            count = ffi.new("size_t *")
            self._finish(self._call(lib.argand_prompt_input_effects, self._id(node), records, capacity, count))
            return [InputEffect(int(r.serial), InputEffectKind(r.kind), int(r.at), (r.cell.x, r.cell.y), int(r.offset),
                                glyph_text(r.text), r.intensity) for r in list(records)[:count[0]]]
