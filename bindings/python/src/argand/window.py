"""Window presentation: title-bar chrome and the modal layer stack.

`WindowChrome` is a row of title-bar controls (close, minimize, maximize, custom) with its own layout and
hit-testing, mounted as one leaf that emits `INTENT_WINDOW_CHROME` (payload: the control's index, eight bytes,
least significant first; `chrome_index` reads it) when a press and release land on one control. `Tree.mount_modal_stack` is a stack of dismissible modal layers: each pushed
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
        records = []
        for control in self.controls:
            label, view = counted(control.label)
            keep.append(label)
            records.append({"action": control.action, "glyph": glyph_native(control.glyph), "label": view,
                            "ink": cell_style(*control.ink), "framed": control.framed,
                            "border": control.border._native()})
        controls = ffi.new("ArgandWindowControl[]", records) if records else ffi.NULL
        keep.append(controls)
        native = ffi.new("ArgandWindowChrome *", {
            "controls": controls, "count": len(records), "side": self.side, "control": cell_size(self.control),
            "inset": self.inset, "gap": self.gap, "top": self.top, "placement": self.placement})
        keep.append(native)
        return native


def chrome_layout(chrome, width):
    """The (x, y, columns, rows) of each control within a chrome area of `width` columns."""
    keep = []
    count = len(chrome.controls)
    rects = ffi.new("ArgandCellRect[]", count) if count else ffi.NULL
    check(lib.argand_window_chrome_layout(chrome._native(keep), width, rects, count))
    return [(r.origin.x, r.origin.y, r.size.columns, r.size.rows) for r in (list(rects) if count else [])]


def chrome_index(payload):
    """The control index an `INTENT_WINDOW_CHROME` payload carries."""
    if len(payload) != 8:
        raise ValueError("a window chrome payload is eight bytes")
    return int.from_bytes(payload, "little")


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


@dataclass(frozen=True)
class Popover:
    """Where a popover stands: beside `anchor`, a node inside its stack, or with none beside `at`, a stack-local
    (x, y, columns, rows) rectangle or point. `size` is its content's (columns, rows), a zero taking the content's
    own; `side` is the side wanted (lib.ARGAND_PLACE_BELOW, the stock, ABOVE, RIGHT or LEFT) and `align` lines it up
    with the anchor's start, middle or end. A press outside asks for it to close unless `stay`."""

    anchor: object = None
    at: tuple = (0, 0, 0, 0)
    size: tuple = (0, 0)
    side: int = 0
    align: int = 0
    stay: bool = False

    def _native(self, tree):
        return ffi.new("ArgandPopoverOptions *", {
            "anchor": tree._id(self.anchor),
            "at": {"origin": cell_point(self.at[:2]), "size": cell_size(self.at[2:])},
            "size": cell_size(self.size), "side": self.side, "align": self.align, "stay": self.stay})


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

    def set_modal_max_layers(self, stack, most):
        """The most layers the stack takes; zero restores the stock limit, MAX_LAYERS."""
        self._update_stock(lib.argand_modal_stack_set_max_layers, stack, most)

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

    def push_popover(self, stack, popover=Popover()):
        """Push a popover: a modal layer whose content stands beside its anchor, on the side that has room. Escape
        and a press outside it (unless it stays) emit lib.ARGAND_INTENT_MODAL_DISMISS; answer with dismiss_modal.
        Mount its content as children of the returned node."""
        with self._lock:
            native = popover._native(self)
            out = ffi.new("ArgandNodeId *")
            self._finish(self._call(lib.argand_popover_push, self._id(stack), native, out))
            return self._node(out[0])

    def set_popover(self, node, popover):
        """Replace a popover's anchor, size, side, alignment and stay."""
        with self._lock:
            native = popover._native(self)
            self._finish(self._call(lib.argand_popover_set, self._id(node), native))

    def popover_placed(self, node):
        """((x, y, columns, rows), side, moved, smaller) of where the last publication put the content, or None
        when it put it nowhere."""
        with self._lock:
            out = ffi.new("ArgandPlaced *")
            result = lib.argand_popover_placed(self._handle(), self._id(node), out)
            if result == lib.ARGAND_RESULT_OUT_OF_RANGE:
                return None
            check(result)
            rect = out.rect
            return ((rect.origin.x, rect.origin.y, rect.size.columns, rect.size.rows), int(out.side), bool(out.moved),
                    bool(out.smaller))

    def settle_modal(self, stack):
        """Move focus into the top layer now, when it is outside it (the tree does this on every publish)."""
        self._update_stock(lib.argand_modal_settle, stack)
