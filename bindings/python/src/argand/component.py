from dataclasses import dataclass
from threading import get_ident

from ._base import check, copy_view, counted
from ._bridge import CallbackFailure, CallError, failure_result  # noqa: F401  (re-exported)
from ._values import rgba as _rgba
from .keys_down import KeysDown, keys_down
from .raw import ffi, lib


@dataclass(frozen=True)
class Constraints:
    columns: tuple
    rows: tuple

    @classmethod
    def _from_native(cls, limits):
        def extent(value):
            return (value.min, value.max if value.bounded else None)
        return cls(extent(limits.columns), extent(limits.rows))


@dataclass(frozen=True)
class Update:
    now: int
    elapsed: int
    motion: int
    keys: KeysDown = KeysDown()     # The keys that are down, for the component with the focus and those around it.


def size(value):
    return ffi.new("ArgandCellSize *", {"columns": value[0], "rows": value[1]})[0]


def point(value):
    return {"x": value[0], "y": value[1]}


def rectangle(value):
    return ffi.new("ArgandCellRect *", {"origin": point(value[:2]), "size": size(value[2:])})[0]


def rgba(channels):
    return _rgba(channels)


def style(foreground, background):
    return ffi.new("ArgandCellStyle *", {"foreground": rgba(foreground), "background": rgba(background)})[0]


class _Context:
    def __init__(self, native):
        self._native = native
        self._thread = get_ident()

    def _handle(self):
        if self._native == ffi.NULL or self._thread != get_ident():
            raise ReferenceError("Argand callback context expired")
        return self._native

    def _expire(self):
        self._native = ffi.NULL


class Measure(_Context):
    def __len__(self):
        return lib.argand_measure_child_count(self._handle())

    def child(self, index, columns, rows):
        def extent(bounds):
            return {"min": bounds[0], "max": bounds[1] or 0, "bounded": bounds[1] is not None}
        context = self._handle()
        child = ffi.new("ArgandNodeId *")
        check(lib.argand_measure_child_at(context, index, child))
        limits = ffi.new("ArgandConstraints *", {"columns": extent(columns), "rows": extent(rows)})[0]
        result = ffi.new("ArgandCellSize *")
        check(lib.argand_measure_child(context, child[0], limits, result))
        return result.columns, result.rows


class Layout(_Context):
    def __len__(self):
        return lib.argand_layout_child_count(self._handle())

    def _child(self, index):
        child = ffi.new("ArgandNodeId *")
        check(lib.argand_layout_child_at(self._handle(), index, child))
        return child[0]

    def child_size(self, index):
        result = ffi.new("ArgandCellSize *")
        check(lib.argand_layout_child_size(self._handle(), self._child(index), result))
        return result.columns, result.rows

    def place(self, index, bounds, z_index=0):
        check(lib.argand_layout_place(self._handle(), self._child(index), rectangle(bounds), z_index, ffi.NULL))


class Paint(_Context):
    def glyph(self, at, glyph, columns, foreground, background=(0, 0, 0, 0)):
        owner, view = counted(glyph)
        lead = ffi.new("ArgandCellPoint *", point(at))[0]
        check(lib.argand_paint_glyph(self._handle(), lead, view, columns, style(foreground, background)))

    def link(self, address):
        """What is written from here on leads to an address, until the next call; "" ends it. Printable ASCII without
        spaces. It ends with this paint."""
        owner, view = counted(address)
        check(lib.argand_paint_link(self._handle(), view))

    def letters(self, letters):
        """What is written from here on has these `Letters`, however it is written, until the next call; `Letters(0)` is
        plain again. It ends with this paint."""
        check(lib.argand_paint_letters(self._handle(), letters))

    def stop(self, stop):
        """Say that there is something to click, with an `argand.focus.FocusStop`, for Tab to come to. It holds until the
        node is painted again."""
        native = ffi.new("ArgandFocusStop *", {"bounds": rectangle(stop.bounds), "id": stop.id, "data": stop.data,
                                             "section": stop.section, "kind": stop.kind})
        check(lib.argand_paint_stop(self._handle(), native))

    def picture(self, bounds, picture, options=None):
        """Paint an `argand.picture.Picture` over (x, y, columns, rows), as a `PicturePaint` says. Where it is clear, what
        is beneath stays."""
        native = options._native() if options is not None else ffi.NULL
        check(lib.argand_paint_picture(self._handle(), rectangle(bounds), picture._handle(), native))

    def fill(self, bounds, color):
        color = ffi.new("ArgandRgba *", rgba(color))[0]
        check(lib.argand_paint_fill(self._handle(), rectangle(bounds), color))

    def erase_glyph(self, at):
        check(lib.argand_paint_erase_glyph(self._handle(), ffi.new("ArgandCellPoint *", point(at))[0]))

    def shade(self, local, shade):
        """Rewrite every cell of a component-local (x, y, columns, rows) region from what is drawn there
        (`argand_paint_shade`); see `argand.shade` for the callback."""
        from .shade import paint_shade
        paint_shade(self, local, shade)

    @property
    def time(self):
        """The tree time of the latest tick, in microseconds."""
        return int(lib.argand_paint_time(self._handle()))

    @property
    def motion(self):
        return int(lib.argand_paint_motion(self._handle()))

    @property
    def clip(self):
        """The component-local clip as (x, y, columns, rows)."""
        rect = lib.argand_paint_clip(self._handle())
        return rect.origin.x, rect.origin.y, rect.size.columns, rect.size.rows


@dataclass(frozen=True)
class Pointer:
    """What a pointer event says; `argand.input.Input.pointer` names the fields."""

    id: int
    position: tuple | None
    button: int
    pressed: int
    modifiers: int
    device: int
    pressure: float
    way: tuple


@dataclass(frozen=True)
class Wheel:
    """What a wheel event says; `argand.input.Input.wheel` names the fields."""

    position: tuple
    dx: int
    dy: int
    modifiers: int
    cells: bool


class Event(_Context):
    def __init__(self, native, event, reply):
        super().__init__(native)
        self._event = event
        self._reply = reply

    @property
    def kind(self):
        self._handle()
        return int(self._event.kind)

    @property
    def phase(self):
        return int(lib.argand_event_phase(self._handle()))

    @property
    def at(self):
        self._handle()
        return int(self._event.at)

    @property
    def text(self):
        if self.kind not in (lib.ARGAND_EVENT_TEXT, lib.ARGAND_EVENT_PASTE):
            return None
        return copy_view(self._event.data.text).decode("utf-8")

    @property
    def key(self):
        if self.kind != lib.ARGAND_EVENT_KEY:
            return None
        key = self._event.data.key
        return key.key, key.modifiers, key.state

    @property
    def key_place(self):
        """Where the key is, whatever it types: the key that is there on a US keyboard, in lower case; 0 when the host
        does not know."""
        return self._event.data.key.place if self.kind == lib.ARGAND_EVENT_KEY else None

    @property
    def keys_down(self):
        """The keys that are down now (`KeysDown`)."""
        return keys_down(lib.argand_event_keys_down(self._handle()))

    @property
    def pointer(self):
        """The `Pointer` of a pointer that goes down, moves or goes up, else None."""
        if self.kind not in (lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP):
            return None
        data = self._event.data.pointer
        return Pointer(data.id, (data.position.x, data.position.y) if data.has_position else None, data.button, data.pressed,
                       data.modifiers, int(data.kind), data.pressure, (data.dx, data.dy))

    @property
    def wheel(self):
        """The `Wheel` of a wheel event, else None."""
        if self.kind != lib.ARGAND_EVENT_WHEEL:
            return None
        data = self._event.data.wheel
        return Wheel((data.position.x, data.position.y), data.dx, data.dy, data.modifiers, bool(data.cells))

    @property
    def local_position(self):
        out = ffi.new("ArgandCellPoint *")
        if not lib.argand_event_local_position(self._handle(), out):
            return None
        return out.x, out.y

    def emit(self, kind, payload):
        owner, view = counted(payload)
        check(lib.argand_event_emit(self._handle(), kind, view))

    def copy(self, text):
        """Answer a copy or cut event with the text; consume the event too."""
        owner, view = counted(text)
        check(lib.argand_event_copy(self._handle(), view))

    def press_key(self, key, *, modifiers=0):
        """Press a key in the tree this component is in, as when a hint was pressed in a tree of its own
        (`Tree.take_pressed_key`, whose answer it takes too)."""
        from .input import Input
        pressed = key if isinstance(key, Input) else Input.key(key, modifiers=modifiers)
        check(lib.argand_event_press_key(self._handle(), ffi.new("ArgandKeyInput *", pressed._data)))

    def consume(self):
        self._handle()
        self._reply.consume = True

    def invalidate(self, flags=lib.ARGAND_INVALIDATE_PAINT):
        self._handle()
        self._reply.invalidate = flags

    def take_capture(self, yields=lib.ARGAND_PRESS_KEEPS):
        """Hear this pointer until it is let go. `yields` says whether a finger's press gives way when fingers scroll
        (`Tree.finger_wheel`): `lib.ARGAND_PRESS_YIELDS`, or `lib.ARGAND_PRESS_YIELDS_TWO` to two fingers only."""
        self._handle()
        self._reply.capture = lib.ARGAND_CAPTURE_TAKE
        self._reply.__setattr__("yield", yields)

    def wake_at(self, time):
        """Have `update` called at this time if nothing calls it sooner; None leaves it as it is."""
        self._handle()
        self._reply.next.scheduled = time is not None
        self._reply.next.at = 0 if time is None else time


class Component:
    """Override the native phases a custom component uses."""

    def measure(self, context, constraints):
        return constraints.columns[0], constraints.rows[0]

    def layout(self, context, assigned):
        pass

    def update(self, info):
        return lib.ARGAND_INVALIDATE_NONE, None

    def paint(self, context, assigned):
        pass

    def event(self, event):
        pass

    def dispose(self):
        pass


def _callback(handle, phase, operation, context=None):
    state = ffi.from_handle(handle)
    try:
        operation(state.component)
        return lib.ARGAND_RESULT_OK
    except BaseException as cause:
        owner = state.tree()
        if owner is not None:
            owner._failures.append(CallbackFailure(phase, cause))
        return failure_result(cause)
    finally:
        if context is not None:
            context._expire()


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_measure(state, native, limits, out):
    context = Measure(native)

    def measure(component):
        out[0] = size(component.measure(context, Constraints._from_native(limits)))

    return _callback(state, "measure", measure, context)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_layout(state, native, assigned):
    context = Layout(native)
    return _callback(state, "layout", lambda c: c.layout(context, (assigned.columns, assigned.rows)), context)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_update(state, info, out):
    def update(component):
        flags, deadline = component.update(Update(info.now, info.elapsed, info.motion, keys_down(info.keys)))
        out.invalidate = flags
        out.next.scheduled = deadline is not None
        out.next.at = 0 if deadline is None else deadline

    return _callback(state, "update", update)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_paint(state, native, assigned):
    context = Paint(native)
    return _callback(state, "paint", lambda c: c.paint(context, (assigned.columns, assigned.rows)), context)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_event(state, native, event, reply):
    context = Event(native, event, reply)
    return _callback(state, "event", lambda c: c.event(context), context)


@ffi.def_extern()
def argand_py_dispose(handle):
    state = ffi.from_handle(handle)
    try:
        _callback(handle, "dispose", lambda c: c.dispose())
    finally:
        owner = state.tree()
        if owner is not None:
            owner._mounts.pop(id(state), None)


OPS = ffi.new("ArgandComponentOps *", {name: getattr(lib, f"argand_py_{name}")
                                 for name in ("measure", "layout", "update", "paint", "event", "dispose")})
