from dataclasses import dataclass
from threading import RLock
from weakref import ref

from ._base import NativeError, check, copy_view, counted, ensure_abi
from ._bridge import CallbackOwner, CallError
from ._cells import Cell, Letters, LinkRun, read_background, read_cell, read_links  # noqa: F401  (three are re-exported)
from ._components import available_components
from ._values import mount_options
from .damage import read_damage
from .assets import AssetsMixin
from .color_picker import ColorPickerMixin
from .component import OPS, point, size, style
from .controls import ControlsMixin
from .input import DispatchError, Input
from .diff import DiffMixin
from .focus import FocusMixin
from .lanes import LanesMixin
from .fingers import FingerWheel
from .keys_down import KeyHold, keys_down
from .markdown import MarkdownMixin
from .material import MaterialMixin
from .paint import PaintHookMixin
from .palettes import StoryMixin
from .glass import GlassMixin
from .gradient import GradientMixin
from .picture import PictureMixin, read_picture
from .plot import PlotMixin
from .prompt import PromptMixin
from .raw import ffi, lib
from .reading import ReadingMixin
from .status import StatusMixin
from .surface import PostProcessMixin
from .table import TableMixin
from .terminal import TerminalMixin
from .window import WindowMixin


@dataclass(frozen=True)
class Node:
    _tree: object
    slot: int
    generation: int


@dataclass(frozen=True)
class Geometry:
    parent: Node | None
    bounds: tuple
    clip: tuple
    placed: bool
    enabled: bool


@dataclass(frozen=True)
class Intent:
    source: Node
    kind: int
    payload: bytes


@dataclass(frozen=True)
class Dispatch:
    target: Node | None
    reserved: bool
    consumed: bool
    text_delivered: bool
    #: Text was copied or cut: the tree's or the scene's `copied` has it.
    copied: bool = False


@dataclass
class _Mount:
    tree: object
    component: object


def _unpin(objects):
    for item in objects:
        if hasattr(item, "_unpin"):
            item._unpin()


def _extent(limits):
    low, high = limits
    return {"min": low, "max": high or 0, "bounded": high is not None}


def _box_item(item):
    columns, rows, grow_columns, grow_rows = item
    return {"columns": _extent(columns), "rows": _extent(rows),
            "grow_columns": grow_columns, "grow_rows": grow_rows}


def _box_layout(kind, padding, gap, horizontal, vertical, fallback, items, offset, keep):
    entries = ffi.new("ArgandBoxItem[]", [_box_item(item) for item in items]) if items else ffi.NULL
    keep.append(entries)
    return {"kind": kind, "padding": dict(zip(("left", "top", "right", "bottom"), padding, strict=True)),
            "gap": gap, "horizontal": horizontal, "vertical": vertical,
            "fallback": _box_item(fallback) if fallback else {}, "items": entries,
            "item_count": len(items), "offset": point(offset)}


def _bounds(rect):
    return rect.origin.x, rect.origin.y, rect.size.columns, rect.size.rows


def _label(text, foreground, background, link, letters, keys=False):
    owner, view = counted(text)
    link_owner, address = counted(link)
    label_style = {
        "width": {"ambiguous": lib.ARGAND_WIDTH_ONE, "emoji": lib.ARGAND_WIDTH_TWO},
        "wrap": lib.ARGAND_WRAP_NONE, "align": lib.ARGAND_ALIGN_START,
        "direction": lib.ARGAND_DIRECTION_AUTO, "tab_stop": 4,
        "color": style(foreground, background),
    }
    return (owner, link_owner), ffi.new("ArgandLabelOptions *", {"text": view, "style": label_style, "link": address,
                                                                  "letters": letters, "keys": keys})


class Frame:
    """A checked view of a published frame. Each cell returns a copied glyph."""

    def __init__(self, tree, revision):
        self._tree = ref(tree)
        self._revision = revision

    def _owner(self):
        tree = self._tree()
        if tree is None:
            raise ReferenceError("Argand tree is gone")
        return tree

    def _frame(self, tree):
        if tree._revision != self._revision or tree._native == ffi.NULL:
            raise ReferenceError("Argand frame was replaced or closed")
        return lib.argand_tree_frame(tree._native)

    @property
    def size(self):
        tree = self._owner()
        with tree._lock:
            result = lib.argand_frame_size(self._frame(tree))
            return result.columns, result.rows

    def cell(self, at):
        tree = self._owner()
        with tree._lock:
            return read_cell(self._frame(tree), at)

    def background(self, at):
        """The ground of the cell at (x, y), which its glyph does not carry, and whose it is: ((r, g, b, a), owner)."""
        tree = self._owner()
        with tree._lock:
            return read_background(self._frame(tree), at)

    @property
    def links(self):
        """The frame's links as `LinkRun`s, in reading order. A host that opens an address should take only the kinds it
        knows, such as https: a program may link what somebody else wrote."""
        tree = self._owner()
        with tree._lock:
            return read_links(self._frame(tree))

    def picture(self, at):
        """The `argand.picture.PicturePlace` of the cell at (x, y), or None where it shows no picture. A host of your own
        that has pixels puts them there in place of the character."""
        tree = self._owner()
        with tree._lock:
            return read_picture(self._frame(tree), at)

    def copy(self):
        """An `OffscreenFrame` that stays when this one is replaced, with its links and its pictures."""
        from .surface import OffscreenFrame
        tree = self._owner()
        with tree._lock:
            return OffscreenFrame._copy(self._frame(tree))


def _optional_mixins():
    """Tree methods that need an optional native component."""
    mixins = []
    if "spatial" in available_components():
        from .backdrop import BackdropMixin
        from .pins import PinsMixin
        from .spatial import ModelViewMixin
        mixins.extend((ModelViewMixin, BackdropMixin, PinsMixin))
        if "simulation" in available_components():
            from .simulation_view import SimulationViewMixin
            mixins.append(SimulationViewMixin)
    return tuple(mixins)


class Tree(CallbackOwner, ControlsMixin, PlotMixin, PaintHookMixin, PostProcessMixin, WindowMixin, FocusMixin,
           StatusMixin, AssetsMixin, MaterialMixin, PromptMixin, StoryMixin, ColorPickerMixin, TableMixin,
           PictureMixin, GradientMixin, GlassMixin, MarkdownMixin, LanesMixin, DiffMixin, TerminalMixin, ReadingMixin,
           *_optional_mixins()):
    """Owns a native component tree and forwards caller-driven operations."""

    def _setup_state(self):
        self._lock = RLock()
        self._revision = 0
        self._busy = False
        self._mounts = {}
        self._retained = {}
        self._tree_retained = {}
        self._init_callbacks()

    def __init__(self):
        ensure_abi()
        self._native = ffi.NULL
        self._setup_state()
        out = ffi.new("ArgandTree **")
        check(lib.argand_tree_create(ffi.NULL, out))
        self._native = out[0]

    def __copy__(self):
        raise TypeError("an Argand tree has one owner")

    def __deepcopy__(self, _memo):
        return self.__copy__()

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand tree is closed")
        return self._native

    def _id(self, node):
        if node is None:
            return ffi.new("ArgandNodeId *")[0]
        owner = node._tree()
        if owner is None or owner._native == ffi.NULL:
            raise NativeError(lib.ARGAND_RESULT_STALE_REFERENCE)
        if owner is not self:
            raise NativeError(lib.ARGAND_RESULT_INVALID_ARGUMENT)
        return ffi.new("ArgandNodeId *", {"tree": self._handle(), "slot": node.slot,
                                     "generation": node.generation})[0]

    def _node(self, native):
        return Node(ref(self), native.slot, native.generation) if native.tree != ffi.NULL else None

    def _call(self, operation, *args):
        if self._busy:
            raise NativeError(lib.ARGAND_RESULT_WRONG_PHASE)
        self._busy = True
        try:
            return operation(self._handle(), *args)
        except BaseException:
            self._abandon()
            raise
        finally:
            self._busy = False

    def retain(self, node, name, *objects):
        """Keep objects the native node borrows alive until it is removed or `name` is retained again.

        An object with `_pin` and `_unpin` methods (an owned mesh) is pinned for that time, so it
        refuses to close while a node still borrows it."""
        with self._lock:
            key = (node.slot, node.generation)
            slots = self._retained.setdefault(key, {})
            for item in objects:
                if hasattr(item, "_pin"):
                    item._pin()
            if name in slots:
                _unpin(slots[name])
            if objects:
                slots[name] = objects
            else:
                slots.pop(name, None)

    def _forget_all(self):
        """Drop everything the tree keeps for its nodes, unpinning owned objects."""
        for slots in self._retained.values():
            for objects in slots.values():
                _unpin(objects)
        _unpin(self._tree_retained.values())
        self._retained.clear()
        self._tree_retained.clear()

    def _sweep(self):
        """Drop what removed nodes borrowed, including descendants of a removed parent."""
        out = ffi.new("ArgandNodeGeometry *")
        for slot, generation in list(self._retained):
            node = ffi.new("ArgandNodeId *", {"tree": self._handle(), "slot": slot, "generation": generation})[0]
            if lib.argand_tree_geometry(self._handle(), node, out) == lib.ARGAND_RESULT_STALE_REFERENCE:
                for objects in self._retained.pop((slot, generation)).values():
                    _unpin(objects)

    def mount(self, component, *, parent=None, enabled=True, focusable=False, hit_testable=True):
        with self._lock:
            parent_id = self._id(parent)
            state = _Mount(ref(self), component)
            keep = ffi.new_handle(state)
            out = ffi.new("ArgandNodeId *")
            options = mount_options(enabled, focusable, hit_testable)
            key = id(state)
            self._mounts[key] = keep
            try:
                result = self._call(lib.argand_tree_mount, parent_id, OPS, keep, options, out)
            finally:
                if out.tree == ffi.NULL:
                    self._mounts.pop(key, None)
            self._finish(result)
            return self._node(out[0])

    def mount_box(self, *, parent=None, kind=lib.ARGAND_BOX_LAYOUT_STACK, padding=(0, 0, 0, 0), gap=0,
                  horizontal=lib.ARGAND_ALIGN_START, vertical=lib.ARGAND_ALIGN_START, fallback=None, items=(),
                  offset=(0, 0), mount=None):
        """Mount a box layout. `fallback` and each of `items` are (columns, rows, grow_columns,
        grow_rows) with columns and rows as (min, max) or (min, None) for unbounded;
        `mount` is (enabled, focusable, hit_testable)."""
        with self._lock:
            keep = []
            layout = ffi.new("ArgandBoxLayout *", _box_layout(kind, padding, gap, horizontal, vertical, fallback,
                                                           items, offset, keep))
            out = ffi.new("ArgandNodeId *")
            result = self._call(lib.argand_box_layout_mount, self._id(parent),
                                mount_options(*(mount or (True, False, False))), layout, out)
            self._finish(result)
            return self._node(out[0])

    def set_box(self, node, *, kind=lib.ARGAND_BOX_LAYOUT_STACK, padding=(0, 0, 0, 0), gap=0,
                horizontal=lib.ARGAND_ALIGN_START, vertical=lib.ARGAND_ALIGN_START, fallback=None, items=(),
                offset=(0, 0)):
        """Replace the configuration of a mounted box layout."""
        with self._lock:
            keep = []
            layout = ffi.new("ArgandBoxLayout *", _box_layout(kind, padding, gap, horizontal, vertical, fallback,
                                                           items, offset, keep))
            self._finish(self._call(lib.argand_box_layout_set, self._id(node), layout))

    def mount_native(self, operation, *, parent=None):
        """Mount through a native operation using (tree, parent, out).

        The operation must obey its C argument and ownership contract and
        complete synchronously while the supplied pointers are borrowed.
        """
        with self._lock:
            out = ffi.new("ArgandNodeId *")
            self._finish(self._call(operation, self._id(parent), out))
            return self._node(out[0])

    def call_native(self, node, operation):
        """Run a native node operation within the protected tree call.

        The operation receives (tree, node), returns an ArgandResult, and is
        responsible for its native borrows. It must leave the tree alive.
        """
        with self._lock:
            self._finish(self._call(operation, self._id(node)))

    def mount_label(self, text, *, parent=None, foreground=(235, 240, 250, 255), background=(0, 0, 0, 0), link="",
                    letters=Letters(0), keys=False):
        """A line of text. `link` is the address it leads to, printable ASCII without spaces, and `letters` how it looks:
        `Letters.BOLD | Letters.UNDERLINE`. With `keys` it is a line of hints, "n next   esc back", and each can be
        pressed, by pointer, finger or Tab and Enter, and does what its key does."""
        owner, options = _label(text, foreground, background, link, letters, keys)
        mount = mount_options(True, keys, keys)
        return self.mount_native(lambda tree, host, out: lib.argand_label_mount(tree, host, mount, options, out),
                                 parent=parent)

    def set_label(self, node, text, *, foreground=(235, 240, 250, 255), background=(0, 0, 0, 0), link="",
                  letters=Letters(0), keys=False):
        owner, options = _label(text, foreground, background, link, letters, keys)
        self.call_native(node, lambda tree, mounted: lib.argand_label_set(tree, mounted, options))

    def remove(self, node):
        with self._lock:
            self._finish(self._call(lib.argand_tree_remove, self._id(node)))
            self._sweep()

    def tick(self, now, motion=lib.ARGAND_MOTION_FULL):
        with self._lock:
            self._finish(self._call(lib.argand_tree_tick, now, motion))

    @property
    def time(self):
        """The time of the last tick. A tick to an earlier one is refused."""
        with self._lock:
            return int(lib.argand_tree_time(self._handle()))

    @property
    def next_update(self):
        with self._lock:
            deadline = lib.argand_tree_next_update(self._handle())
            return deadline.at if deadline.scheduled else None

    @property
    def pending(self):
        """The invalidation flags awaiting the next publish."""
        with self._lock:
            return int(lib.argand_tree_pending(self._handle()))

    def invalidate(self, node, flags=lib.ARGAND_INVALIDATE_PAINT):
        with self._lock:
            self._finish(self._call(lib.argand_tree_invalidate, self._id(node), flags))

    def publish(self, width, height):
        with self._lock:
            result = self._call(lib.argand_tree_publish, size((width, height)))
            if result == lib.ARGAND_RESULT_OK:
                self._revision += 1
            self._finish(result)

    @property
    def frame(self):
        with self._lock:
            return Frame(self, self._revision) if lib.argand_tree_frame(self._handle()) != ffi.NULL else None

    def damage(self):
        """What the last successful publish changed: a `Damage`. Generation 0, with FIRST, before the first publish."""
        with self._lock:
            out = ffi.new("ArgandDamageView *")
            check(lib.argand_tree_damage(self._handle(), out))
            return read_damage(out)

    def geometry(self, node):
        with self._lock:
            out = ffi.new("ArgandNodeGeometry *")
            check(lib.argand_tree_geometry(self._handle(), self._id(node), out))
            return Geometry(self._node(out.parent), _bounds(out.bounds), _bounds(out.clip),
                            bool(out.placed), bool(out.enabled))

    def set_focus(self, node=None):
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_focus, self._id(node)))

    @property
    def focus(self):
        with self._lock:
            return self._node(lib.argand_tree_focus(self._handle()))

    def dispatch(self, at, value, *, reserved=(), traverse_focus=False, clipboard=False):
        """Route one input. With `clipboard` the copy, cut and select-all keys work where no component uses them."""
        owners, event, key_text = value._native(at)
        chords = ffi.new("ArgandKeyChord[]", [{"key": key, "modifiers": modifiers}
                                              for key, modifiers in reserved])
        policy = ffi.new("ArgandDispatchPolicy *", {"reserved": chords, "reserved_count": len(chords),
                                                   "traverse_focus": traverse_focus, "clipboard": clipboard})
        with self._lock:
            out = ffi.new("ArgandDispatchResult *")
            sentinel = 2**32 - 1
            out.target.slot = sentinel
            result = self._call(lib.argand_tree_dispatch, event, key_text, policy, out)
            delivery = None
            if out.target.slot != sentinel:
                delivery = Dispatch(self._node(out.target), bool(out.reserved), bool(out.consumed),
                                    bool(out.text_delivered), bool(out.copied))
            try:
                self._finish(result)
            except (NativeError, CallError) as cause:
                raise DispatchError(cause, delivery) from cause
            return delivery

    def paste(self, at, text):
        return self.dispatch(at, Input.paste(text))

    @property
    def copied(self):
        """The text last copied or cut in this tree, empty before the first."""
        with self._lock:
            return copy_view(lib.argand_tree_copied(self._handle())).decode("utf-8")

    def copy(self, text):
        """Copy text for the program itself, as a Copy button does. The next dispatch reports it as copied."""
        owner, view = counted(text)
        with self._lock:
            self._finish(self._call(lib.argand_tree_copy, view))

    @property
    def takes_text(self):
        """Whether a paste would go into something now."""
        with self._lock:
            takes = bool(self._call(lib.argand_tree_takes_text))
            self._abandon()
            return takes

    @property
    def keys_down(self):
        """The keys that are down (`KeysDown`). The tree knows them once `key_releases` or `key_hold` is set, or a host
        that has releases told it; until then there are none."""
        with self._lock:
            return keys_down(lib.argand_tree_keys_down(self._handle()))

    @property
    def key_releases(self):
        """Whether every key that is pressed is let go in a later event. A component that loses the focus then gets the
        releases of the keys that are down."""
        with self._lock:
            return bool(lib.argand_tree_key_releases(self._handle()))

    @key_releases.setter
    def key_releases(self, come):
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_key_releases, come))

    @property
    def key_hold(self):
        """How a key is let go when the host has no releases (`KeyHold`)."""
        with self._lock:
            hold = lib.argand_tree_key_hold(self._handle())
            return KeyHold(bool(hold.repeats), hold.first_us, hold.next_us)

    @key_hold.setter
    def key_hold(self, hold):
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_key_hold, hold._native()))

    @property
    def finger_wheel(self):
        """Whether fingers scroll and zoom as the wheel does (`FingerWheel`). Fingers that are down at a change go on as
        they began, but scroll no more."""
        with self._lock:
            wheel = lib.argand_tree_finger_wheel(self._handle())
            return FingerWheel(wheel.scroll, bool(wheel.pinch))

    @finger_wheel.setter
    def finger_wheel(self, wheel):
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_finger_wheel, wheel._native()))

    def let_go_keys(self, at):
        """Let go of every key now, as when the keyboard goes to another window. The focus stays."""
        with self._lock:
            self._finish(self._call(lib.argand_tree_let_go_keys, at))

    def capture(self, pointer):
        with self._lock:
            return self._node(lib.argand_tree_capture(self._handle(), pointer))

    def peek_intent(self):
        with self._lock:
            out = ffi.new("ArgandIntentView *")
            if not lib.argand_tree_peek_intent(self._handle(), out):
                return None
            return Intent(self._node(out.source), out.kind, copy_view(out.payload))

    def pop_intent(self):
        with self._lock:
            lib.argand_tree_pop_intent(self._handle())

    def close(self):
        with self._lock:
            if self._native == ffi.NULL:
                return
            self._call(lib.argand_tree_destroy)
            self._native = ffi.NULL
            self._revision += 1
            self._mounts.clear()
            self._forget_all()
            self._finish(lib.ARGAND_RESULT_OK)

    def __enter__(self):
        with self._lock:
            self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def __del__(self):
        try:
            self.close()
        except BaseException:
            pass
