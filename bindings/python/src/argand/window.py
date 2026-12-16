"""Window presentation: title-bar chrome and the modal layer stack.

`WindowChrome` is a row of title-bar controls (close, minimize, maximize, custom) with its own layout and
hit-testing, mounted as one leaf that emits `INTENT_WINDOW_CHROME` (payload: the control's index) when a press
and release land on one control. `Tree.mount_modal_stack` is a stack of dismissible modal layers: each pushed
layer paints an optional backdrop shade over everything beneath it, captures pointer events outside its
content, turns Escape into `INTENT_MODAL_DISMISS` and restores focus when it is removed.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import check, counted
from ._bridge import Hooks
from ._values import cell_point, cell_size, cell_style
from .raw import ffi, lib
from . import shade  # noqa: F401  (registers the cell shade bridge)
from .skin import BorderGlyphs, glyph_native

MAX_CONTROLS = int(lib.ARGAND_WINDOW_CHROME_MAX_CONTROLS)
MAX_LAYERS = int(lib.ARGAND_MODAL_MAX_LAYERS)
INTENT_WINDOW_CHROME = int(lib.ARGAND_INTENT_WINDOW_CHROME)
INTENT_MODAL_DISMISS = int(lib.ARGAND_INTENT_MODAL_DISMISS)


class WindowAction(IntEnum):
    CLOSE = lib.ARGAND_WINDOW_ACTION_CLOSE
    MINIMIZE = lib.ARGAND_WINDOW_ACTION_MINIMIZE
    MAXIMIZE = lib.ARGAND_WINDOW_ACTION_MAXIMIZE
    BACKGROUND = lib.ARGAND_WINDOW_ACTION_BACKGROUND
    CUSTOM = lib.ARGAND_WINDOW_ACTION_CUSTOM


class ChromeSide(IntEnum):
    RIGHT = lib.ARGAND_WINDOW_CHROME_RIGHT
    LEFT = lib.ARGAND_WINDOW_CHROME_LEFT


class ChromePlacement(IntEnum):
    """Where a control's text starts on its middle row: FRAMED centers it when narrower than the control
    less two columns (otherwise two columns in), CENTERED whenever it fits, MIDDLE at width / 2."""

    FRAMED = lib.ARGAND_WINDOW_CHROME_TEXT_FRAMED
    CENTERED = lib.ARGAND_WINDOW_CHROME_TEXT_CENTERED
    MIDDLE = lib.ARGAND_WINDOW_CHROME_TEXT_MIDDLE


@dataclass(frozen=True)
class WindowControl:
    """One title-bar control: its text is the glyph, a space and the label (either may be empty). `ink`
    is the (foreground, background) of the text and frame; the background fills the face."""

    action: int = WindowAction.CLOSE
    glyph: str = ""
    label: str = ""
    ink: tuple = ((0, 0, 0, 0), (0, 0, 0, 0))
    framed: bool = False
    border: BorderGlyphs = field(default_factory=BorderGlyphs)


@dataclass(frozen=True)
class WindowChrome:
    """Controls run from the chosen side in array order. `control` is every control's (columns, rows);
    `inset`, `gap` and `top` are columns from the side edge, columns between controls and the row."""

    controls: tuple = ()
    side: int = ChromeSide.RIGHT
    control: tuple = (0, 0)
    inset: int = 0
    gap: int = 0
    top: int = 0
    placement: int = ChromePlacement.FRAMED

    def _native(self, keep):
        if len(self.controls) > MAX_CONTROLS:
            raise ValueError(f"a window chrome has at most {MAX_CONTROLS} controls")
        records = []
        for control in self.controls:
            label, view = counted(control.label)
            keep.append(label)
            records.append({"action": control.action, "glyph": glyph_native(control.glyph), "label": view,
                            "ink": cell_style(*control.ink), "framed": control.framed,
                            "border": control.border._native()})
        native = ffi.new("ArgandWindowChrome *", {
            "controls": records, "count": len(records), "side": self.side, "control": cell_size(self.control),
            "inset": self.inset, "gap": self.gap, "top": self.top, "placement": self.placement})
        keep.append(native)
        return native


def chrome_layout(chrome, width):
    """The (x, y, columns, rows) of each control within a chrome area of `width` columns."""
    keep = []
    rects = ffi.new("ArgandCellRect[]", MAX_CONTROLS)
    check(lib.argand_window_chrome_layout(chrome._native(keep), width, rects))
    return [(r.origin.x, r.origin.y, r.size.columns, r.size.rows) for r in list(rects)[:len(chrome.controls)]]


def chrome_hit(chrome, width, point):
    """The index of the control under `point`, or `len(chrome.controls)` when none is."""
    keep = []
    index = ffi.new("size_t *")
    check(lib.argand_window_chrome_hit(chrome._native(keep), width, ffi.new("ArgandCellPoint *", cell_point(point))[0],
                                   index))
    return int(index[0])


@dataclass(frozen=True)
class ModalLayer:
    """A modal layer. `bounds` is the stack-local content rectangle (a zero size fills the stack);
    `backdrop` is a shade (see `argand.shade`) drawn over everything beneath, such as a dim."""

    bounds: tuple = (0, 0, 0, 0)
    dismissible: bool = False
    backdrop: object = None

    def _native(self, owner, keep):
        hooks = Hooks(owner, shade=self.backdrop)
        keep.append(hooks)
        native = ffi.new("ArgandModalLayerOptions *", {
            "bounds": {"origin": cell_point(self.bounds[:2]), "size": cell_size(self.bounds[2:])},
            "dismissible": self.dismissible,
            "backdrop": lib.argand_py_cell_shade if self.backdrop else ffi.NULL,
            "backdrop_context": hooks.handle})
        keep.append(native)
        return native


class WindowMixin:
    """Tree methods for window chrome and modal stacks."""

    def mount_window_chrome(self, chrome, *, parent=None, enabled=True, focusable=False, hit_testable=True):
        keep = []
        return self._mount_stock(lib.argand_window_chrome_mount, parent, (enabled, focusable, hit_testable),
                                 chrome._native(keep))

    def set_window_chrome(self, node, chrome):
        keep = []
        self._update_stock(lib.argand_window_chrome_set, node, chrome._native(keep))

    def mount_modal_stack(self, *, parent=None, enabled=True, focusable=False, hit_testable=True):
        """A stack whose direct children are the base content and fill it."""
        return self._mount_stock(lib.argand_modal_stack_mount, parent, (enabled, focusable, hit_testable))

    def push_modal(self, stack, layer=ModalLayer()):
        """Push a layer, remembering the focus held now. The tree keeps its backdrop alive while it is
        mounted. Mount the layer's content as children of the returned node."""
        keep = []
        native = layer._native(self, keep)
        with self._lock:
            out = ffi.new("ArgandNodeId *")
            self._finish(self._call(lib.argand_modal_push, self._id(stack), native, out))
            node = self._node(out[0])
        self.retain(node, "modal", *keep)
        return node

    def set_modal_layer(self, layer_node, layer):
        keep = []
        native = layer._native(self, keep)
        self._update_stock(lib.argand_modal_layer_set, layer_node, native)
        self.retain(layer_node, "modal", *keep)

    def dismiss_modal(self, stack, *, force=False):
        """Remove the top layer if it is dismissible (or regardless when forced); True when one was removed."""
        with self._lock:
            removed = ffi.new("bool *")
            self._finish(self._call(lib.argand_modal_dismiss, self._id(stack), force, removed))
            self._sweep()
            return bool(removed[0])

    def clear_modal(self, stack):
        self._update_stock(lib.argand_modal_clear, stack)
        with self._lock:
            self._sweep()

    def modal_depth(self, stack):
        return int(self._read_stock(lib.argand_modal_depth, stack, ffi.new("size_t *"))[0])

    def modal_top(self, stack):
        """The top layer, or None when the stack is empty."""
        with self._lock:
            out = ffi.new("ArgandNodeId *")
            check(lib.argand_modal_top(self._handle(), self._id(stack), out))
            return self._node(out[0])

    def settle_modal(self, stack):
        """Move focus into the top layer now, when it is outside it (the tree does this on every publish)."""
        self._update_stock(lib.argand_modal_settle, stack)
