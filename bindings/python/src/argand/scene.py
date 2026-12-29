"""The JSON scene layer: a retained scene driven by JSON commands.

A `Scene` owns a native tree, a value store, triggers, scheduled commands, delivered events and a table of
elements, each created by an element op and realized as tree nodes. Every `command` is one transaction: on
failure nothing observable changes and `error` explains why (docs/SCENE.md has the vocabulary, clock and
rollback contracts).

Applications extend the vocabulary from Python. `register_op` adds a command, element or resource op whose
`apply` receives a `SceneContext` and validated `SceneArgs`; `register_callback` adds a named paint hook or
digits ink that documents refer to by name. Callbacks run synchronously inside the native call and their
contexts expire when they return. An exception in a callback fails the transaction and arrives as
`CallError`; `SceneContext.fail` rejects it with a located message instead.
"""

import json
from dataclasses import dataclass
from enum import IntEnum
from threading import RLock
from typing import NamedTuple

from ._base import NativeError, check, copy_view, counted, ensure_abi
from ._bridge import CallbackOwner, Hooks, run
from ._components import available_components
from ._values import c_string, cell_size, rgba_tuple, text_of
from .input import Input
from .paint import PaintHook, build_hook
from .plot import DigitsInk
from .raw import ffi, lib
from .skin import glyph_text
from .strict_json import JsonWriter
from .surface import OffscreenFrame
from .tree import Dispatch, Frame, Tree


class SceneType(IntEnum):
    NUMBER = lib.ARGAND_SCENE_NUMBER
    INTEGER = lib.ARGAND_SCENE_INTEGER
    BOOLEAN = lib.ARGAND_SCENE_BOOLEAN
    STRING = lib.ARGAND_SCENE_STRING
    CHOICE = lib.ARGAND_SCENE_CHOICE
    COLOR = lib.ARGAND_SCENE_COLOR
    GLYPH = lib.ARGAND_SCENE_GLYPH
    ELEMENT = lib.ARGAND_SCENE_ELEMENT
    PATH = lib.ARGAND_SCENE_PATH
    JSON = lib.ARGAND_SCENE_JSON
    OBJECT = lib.ARGAND_SCENE_OBJECT
    EXPRESSION = lib.ARGAND_SCENE_EXPRESSION
    CONDITION = lib.ARGAND_SCENE_CONDITION
    COMMAND = lib.ARGAND_SCENE_COMMAND
    CALLBACK = lib.ARGAND_SCENE_CALLBACK
    MAP = lib.ARGAND_SCENE_MAP
    TUPLE = lib.ARGAND_SCENE_TUPLE
    RESOURCE = lib.ARGAND_SCENE_RESOURCE


class SceneOpKind(IntEnum):
    COMMAND = lib.ARGAND_SCENE_OP_COMMAND
    ELEMENT = lib.ARGAND_SCENE_OP_ELEMENT
    RESOURCE = lib.ARGAND_SCENE_OP_RESOURCE


REQUIRED = int(lib.ARGAND_SCENE_REQUIRED)
LIST = int(lib.ARGAND_SCENE_LIST)
DYNAMIC = int(lib.ARGAND_SCENE_DYNAMIC)
NULLABLE = int(lib.ARGAND_SCENE_NULLABLE)
BOUNDED = int(lib.ARGAND_SCENE_BOUNDED)
OP_TOP_LEVEL = int(lib.ARGAND_SCENE_OP_TOP_LEVEL)


class SceneError(NativeError):
    """A rejected command: the native result and the scene's "where: why" explanation."""

    def __init__(self, code, explanation):
        super().__init__(code)
        self.explanation = explanation
        self.args = (f"{self.name} ({self.code}): {explanation}" if explanation else str(self.args[0]),)


class SceneRejection(NativeError):
    """Raised by `SceneContext.fail`: the op rejected its input with a located message."""


@dataclass(frozen=True)
class SceneField:
    """One field of an op. `fallback` is JSON text used when the field is absent; `fields` describes the
    members of an OBJECT, MAP (one entry) or TUPLE; `choices` is space-separated for CHOICE."""

    name: str
    type: int
    flags: int = 0
    minimum: float = 0.0
    maximum: float = 0.0
    choices: str | None = None
    fallback: str | None = None
    help: str | None = None
    fields: tuple = ()
    min_items: int = 0
    max_items: int = 0
    property: int = 0

    def _record(self, keep):
        children = ffi.new("ArgandSceneField[]", [item._record(keep) for item in self.fields]) if self.fields else ffi.NULL
        keep.append(children)
        return {"name": c_string(self.name, keep), "type": self.type, "flags": self.flags,
                "minimum": self.minimum, "maximum": self.maximum, "choices": c_string(self.choices, keep),
                "fallback": c_string(self.fallback, keep), "help": c_string(self.help, keep),
                "fields": children, "field_count": len(self.fields), "min_items": self.min_items,
                "max_items": self.max_items, "property": self.property}


@dataclass(frozen=True)
class SceneOp:
    """A command, element or resource op. `apply(context, args)` runs inside the transaction; `check`
    validates across fields after the table; element ops may `save(context) -> json value` and
    `load(context, value)` live state into snapshots; `collect(context, args)` turns component output
    into events with `context.emit` after each dispatch and advance."""

    name: str
    kind: int
    apply: object
    fields: tuple = ()
    help: str | None = None
    check: object = None
    flags: int = 0
    realizes: str | None = None
    save: object = None
    load: object = None
    collect: object = None


@dataclass(frozen=True)
class SceneCallback:
    """A named callback documents refer to as `"name"` or `{"callback": name, "params": {...}}`.

    `hook` is a `PaintHook` (kind paint hook) or `ink` a `DigitsInk` (kind digits ink). With `make(params,
    element)` each realization instantiates the callback: it returns the `PaintHook` or `DigitsInk` for
    that element, and `release(instance)` runs when the node no longer uses it."""

    name: str
    hook: PaintHook | None = None
    ink: DigitsInk | None = None
    help: str | None = None
    make: object = None
    release: object = None


@dataclass(frozen=True)
class PackLimits:
    """What a component pack may be. Zero members are stock: a document of 16 MiB, 2**21 entries and a depth of 40;
    1024 components; 1000 columns and rows for a component; a chain of 64 components made one from another; names of 255 bytes."""

    document_bytes: int = 0
    document_entries: int = 0
    document_depth: int = 0
    components: int = 0
    size: int = 0
    chain: int = 0
    names: int = 0

    def _native(self):
        return {"document": {"bytes": self.document_bytes, "tokens": self.document_entries, "depth": self.document_depth},
                "components": self.components, "size": self.size, "chain": self.chain, "names": self.names}


@dataclass(frozen=True)
class SceneOptions:
    """Zero members select the stock limits (120 value steps per second, 64 values, 32 triggers, ...).
    `advance_chunk_steps` N commits an advance every N value steps."""

    steps_per_second: int = 0
    values: int = 0
    triggers: int = 0
    schedules: int = 0
    intents: int = 0
    elements: int = 0
    style_rules: int = 0
    advance_chunk_steps: int = 0
    resources: int = 0
    packs: PackLimits = PackLimits()
    store_path_bytes: int = 0       # the longest value path, its end included; 1024 when 0
    id_bytes: int = 0               # the longest id of an element or resource, its end included; 256 when 0

    def _native(self):
        fields = {name: getattr(self, name)._native() if name == "packs" else getattr(self, name)
                  for name in self.__dataclass_fields__ if name != "store_path_bytes"}
        fields["store"] = {"path_bytes": self.store_path_bytes}
        return ffi.new("ArgandSceneOptions *", fields)


class _Expiring:
    def __init__(self, scene):
        self._scene = scene
        self._live = True

    def _check(self):
        if not self._live:
            raise ReferenceError("Argand scene callback context expired")


class SceneArg(_Expiring):
    """One validated value of an op's arguments."""

    def __init__(self, scene, native):
        super().__init__(scene)
        self._arg = native

    def present(self):
        self._check()
        return bool(lib.argand_scene_present(self._arg))

    def number(self):
        self._check()
        return lib.argand_scene_number(self._arg)

    def integer(self):
        self._check()
        return int(lib.argand_scene_integer(self._arg))

    def boolean(self):
        self._check()
        return bool(lib.argand_scene_bool(self._arg))

    def text(self):
        self._check()
        return text_of(lib.argand_scene_text(self._arg))

    def choice(self):
        """The index of a CHOICE value in its `choices`."""
        self._check()
        return int(lib.argand_scene_choice(self._arg))

    def color(self):
        self._check()
        return rgba_tuple(lib.argand_scene_color(self._arg))

    def glyph(self):
        self._check()
        return glyph_text(lib.argand_scene_glyph(self._arg))

    def member(self, name):
        self._check()
        return SceneArg(self._scene, lib.argand_scene_member(self._arg, name.encode("utf-8")))

    def items(self):
        """The items of a LIST field, or the positions of a TUPLE."""
        self._check()
        return [SceneArg(self._scene, lib.argand_scene_item(self._arg, i)) for i in range(lib.argand_scene_items(self._arg))]

    def value(self):
        """Any JSON value of the argument as a Python value, or None when absent."""
        self._check()
        token = ffi.new("uint32_t *")
        document = lib.argand_scene_json(self._arg, token)
        if document == ffi.NULL:
            return None
        span = lib.argand_json_span(document, token[0])
        return json.loads(bytes(ffi.buffer(span.data, span.count)).decode("utf-8"))


class SceneArgs(_Expiring):
    def __init__(self, scene, native):
        super().__init__(scene)
        self._args = native

    def get(self, name):
        self._check()
        return SceneArg(self._scene, lib.argand_scene_get(self._args, name.encode("utf-8")))

    __getitem__ = get


class SceneContext(_Expiring):
    """What an op can do inside its transaction. It expires when the callback returns."""

    def __init__(self, scene, native):
        super().__init__(scene)
        self._native = native

    @property
    def tree(self):
        """The scene's tree, for mounting nodes from an element op."""
        self._check()
        return self._scene.tree

    @property
    def time(self):
        self._check()
        return int(lib.argand_scene_context_time(self._native))

    @property
    def element(self):
        """The id of the element being realized (element ops)."""
        self._check()
        return ffi.string(lib.argand_scene_context_element(self._native)).decode("utf-8")

    @property
    def parent(self):
        self._check()
        return self._scene.tree._node(lib.argand_scene_context_parent(self._native))

    @property
    def node(self):
        """The node realized before, or None for the first realization."""
        self._check()
        return self._scene.tree._node(lib.argand_scene_context_node(self._native))

    @property
    def mount(self):
        """The element's (enabled, focusable, hit_testable) as resolved from the common fields."""
        self._check()
        options = lib.argand_scene_context_mount(self._native)
        return bool(options.enabled), bool(options.focusable), bool(options.hit_testable)

    @property
    def authored_time(self):
        """The scene time of the last command that changed this element's fields (element ops)."""
        self._check()
        return int(lib.argand_scene_context_authored_time(self._native))

    @property
    def elements(self):
        """The (id, op) of every element of the trial model, in creation order."""
        self._check()
        op = ffi.new("const char **")
        return [(ffi.string(lib.argand_scene_context_element_at(self._native, i, op)).decode("utf-8"),
                 ffi.string(op[0]).decode("utf-8")) for i in range(lib.argand_scene_context_element_count(self._native))]

    def authored(self, element):
        """The authored fields of an element, the members of every command for it merged in order, as (op, dict)."""
        self._check()
        document, op = ffi.new("const ArgandJson **"), ffi.new("const char **")
        check(lib.argand_scene_context_authored(self._native, element.encode("utf-8"), document, op))
        span = lib.argand_json_span(document[0], 0)
        return ffi.string(op[0]).decode("utf-8"), json.loads(bytes(ffi.buffer(span.data, span.count)).decode("utf-8"))

    def bind(self, node):
        """Report the element's node after mounting or replacing it."""
        self._check()
        check(lib.argand_scene_context_bind(self._native, self._scene.tree._id(node)))

    def lookup(self, element):
        """The node of any element of the trial model by id."""
        self._check()
        out = ffi.new("ArgandNodeId *")
        check(lib.argand_scene_context_lookup(self._native, element.encode("utf-8"), out))
        return self._scene.tree._node(out[0])

    def command(self, command):
        """Run another command inside this transaction (a dict, list or JSON text)."""
        self._check()
        owner, view = counted(command if isinstance(command, (str, bytes)) else json.dumps(command))
        check(lib.argand_scene_context_command(self._native, view))

    def emit(self, what, value=0.0, payload=None):
        """Raise the event "/element/<id>/<what>" with a value and an optional JSON payload."""
        self._check()
        owner, view = counted(b"" if payload is None else (payload if isinstance(payload, (str, bytes))
                                                           else json.dumps(payload)))
        check(lib.argand_scene_context_emit(self._native, what.encode("utf-8"), value, view))

    def fail(self, at, message):
        """Record why the op failed (`at` names a field, or None) and reject the realization."""
        self._check()
        result = lib.argand_scene_context_fail(self._native, ffi.NULL if at is None else at.encode("utf-8"),
                                           message.encode("utf-8"))
        raise SceneRejection(result)

    def provide(self, obj):
        """RESOURCE ops: hand over the built object, which any Python op reads back with `resource`."""
        self._check()
        handle = ffi.new_handle(obj)
        _RESOURCES[int(ffi.cast("uintptr_t", handle))] = handle
        result = lib.argand_scene_context_provide(self._native, handle, lib.argand_py_scene_destroy)
        if result != lib.ARGAND_RESULT_OK:
            _RESOURCES.pop(int(ffi.cast("uintptr_t", handle)), None)
        check(result)

    def resource(self, arg):
        """The object of the resource a RESOURCE argument names, and its op name."""
        self._check()
        obj = ffi.new("void **")
        op = ffi.new("const char **")
        check(lib.argand_scene_context_resource(self._native, arg._arg, obj, op))
        return ffi.from_handle(obj[0]), ffi.string(op[0]).decode("utf-8")


def _op(name, phase, context, args, user):
    def body(hooks):
        scene = hooks._owner()
        live_context, live_args = SceneContext(scene, context), SceneArgs(scene, args)
        try:
            hooks.callables[name](live_context, live_args)
        finally:
            live_context._live = live_args._live = False

    return _run_op(user, phase, body)


def _run_op(user, phase, body):
    hooks = ffi.from_handle(user)
    try:
        body(hooks)
        return lib.ARGAND_RESULT_OK
    except SceneRejection as rejection:
        return rejection.code
    except BaseException as cause:
        return hooks.fail(phase, cause)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_check(context, args, user):
    return _op("check", "scene check", context, args, user)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_apply(context, args, user):
    return _op("apply", "scene apply", context, args, user)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_collect(context, args, user):
    return _op("collect", "scene collect", context, args, user)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_save(context, writer, user):
    def body(hooks):
        scene = hooks._owner()
        live = SceneContext(scene, context)
        try:
            value = hooks.callables["save"](live)
        finally:
            live._live = False
        text = json.dumps(value).encode("utf-8")
        owner, view = counted(text)
        check(lib.argand_json_write_raw(writer, view))

    return _run_op(user, "scene save", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_load(context, document, token, user):
    def body(hooks):
        scene = hooks._owner()
        live = SceneContext(scene, context)
        span = lib.argand_json_span(document, token)
        try:
            hooks.callables["load"](live, json.loads(bytes(ffi.buffer(span.data, span.count)).decode("utf-8")))
        finally:
            live._live = False

    return _run_op(user, "scene load", body)


# A resource's handle stays here until the native side releases the object it names.
_RESOURCES = {}


@ffi.def_extern()
def argand_py_scene_destroy(obj):
    _RESOURCES.pop(int(ffi.cast("uintptr_t", obj)), None)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_scene_make(user, element, params, token, instance):
    def body(hooks):
        scene = hooks._owner()
        parameters = None
        if params != ffi.NULL:
            span = lib.argand_json_span(params, token)
            parameters = json.loads(bytes(ffi.buffer(span.data, span.count)).decode("utf-8"))
        live = SceneArgs(scene, element)
        try:
            made = hooks.callables["make"](parameters, live)
        finally:
            live._live = False
        pending = hooks.callables["kind"]
        produced = Hooks(scene, **pending(made))
        address = int(ffi.cast("uintptr_t", produced.handle))
        scene._instances[address] = (produced, made)
        instance[0] = produced.handle

    return run(user, "scene make", body)


@ffi.def_extern()
def argand_py_scene_release(user, instance):
    hooks = ffi.from_handle(user)
    scene = hooks._owner()
    if scene is None:
        return
    entry = scene._instances.pop(int(ffi.cast("uintptr_t", instance)), None)
    release = hooks.callables.get("release")
    if entry is not None and release is not None:
        try:
            release(entry[1])
        except BaseException as cause:
            hooks.fail("scene release", cause)


class _SceneTree(Tree):
    """The scene's own tree as a `Tree`: mount, update and read its nodes from a callback or between commands."""

    def __init__(self, scene):
        self._scene = scene
        self._setup_state()
        self._failures = scene._failures
        self._scratch = scene._scratch

    @property
    def _native(self):
        scene = self._scene._handle()
        return lib.argand_scene_tree(scene)

    @_native.setter
    def _native(self, value):
        pass

    def retain(self, node, name, *objects):
        # A callback may run after the scene replaced its tree: what the old tree borrowed goes first.
        self._scene._notice_tree()
        super().retain(node, name, *objects)

    def close(self):
        raise TypeError("the scene owns its tree")

    def __del__(self):
        pass


# What draws the shaders and models of each scene that is open, by the scene's address. A scene lets go of its programs
# when it ends, so what drew them ends after it, in whatever order the two are collected.
_painters = {}


def _address(native):
    return int(ffi.cast("uintptr_t", native))


def _destroy_scene(native):
    lib.argand_scene_destroy(native)
    _painters.pop(_address(native), None)


class Scene(CallbackOwner):
    """An owned scene. Close it explicitly or use it as a context manager."""

    def __init__(self, options=None, *, stock=True, spatial=None, graph=None, simulation=None):
        """`stock` registers the value layer and the stock components. `spatial`, `graph` and
        `simulation` register the optional vocabularies; None registers each the wheel links."""
        ensure_abi()
        self._init_callbacks()
        self._lock = RLock()
        self._ops = {}
        self._callbacks = {}
        self._resources = {}
        self._instances = {}
        out = ffi.new("ArgandScene **")
        check(lib.argand_scene_create(ffi.NULL, options._native() if options else ffi.NULL, out))
        self._native = ffi.gc(out[0], _destroy_scene)
        self._revision = 0
        self._tree = _SceneTree(self)
        self._tree_pointer = lib.argand_scene_tree(self._native)
        available = available_components()
        if stock:
            check(lib.argand_scene_register_stock(self._native))
        for name, flag in (("spatial", spatial), ("graph", graph), ("simulation", simulation)):
            register = getattr(lib, f"argand_scene_register_{name}", None)
            if flag or (flag is None and name in available and register is not None):
                if register is None:
                    raise NativeError(lib.ARGAND_RESULT_UNSUPPORTED_CAPABILITY)
                check(register(self._native))

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand scene is closed")
        return self._native

    @property
    def tree(self):
        """The scene's tree. It is replaced by `restore` and `reset`, so do not keep nodes across them."""
        return self._tree

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                self._revision += 1
                self._tree._forget_all()
                ffi.release(handle)
            self._ops.clear()
            self._callbacks.clear()
            self._resources.clear()
            self._instances.clear()

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def set_shader_painter(self, gpu):
        """Draw the scene's shaders and 3D models with an `argand.gpu.Gpu`, or with None: then a shader shows what its
        element names beside it, and a model is drawn by the processor. `restore` and `reset` keep it."""
        with self._lock:
            scene = self._handle()
            painter = ffi.NULL if gpu is None else gpu._painter()
            self._raise(lib.argand_scene_set_shader_painter(scene, painter))
            # The programs of the one before are gone now.
            if gpu is None:
                _painters.pop(_address(scene), None)
            else:
                _painters[_address(scene)] = gpu._native

    def _notice_tree(self):
        """Forget what a replaced tree (a `reset` command or a restore) borrowed; True when it was replaced."""
        pointer = lib.argand_scene_tree(self._handle())
        if pointer == self._tree_pointer:
            return False
        self._tree_pointer = pointer
        self._tree._forget_all()
        self._tree._revision += 1
        return True

    def _after(self):
        self._notice_tree()
        self._tree._sweep()

    def _raise(self, result):
        try:
            self._finish(result)
        except NativeError as native:
            raise SceneError(native.code, self.error) from None

    def command(self, commands):
        """Run one command object, or an array of them, as one transaction (JSON text, a dict or a list)."""
        with self._lock:
            owner, view = counted(commands if isinstance(commands, (str, bytes)) else json.dumps(commands))
            result = lib.argand_scene_command(self._handle(), view)
            self._after()
            self._raise(result)

    @property
    def error(self):
        """"where: why" for the last failure, or "" after a success."""
        with self._lock:
            return ffi.string(lib.argand_scene_error(self._handle())).decode("utf-8")

    def advance(self, now, motion=lib.ARGAND_MOTION_FULL):
        """Run value steps up to `now`, then tick the tree. Time is monotonic."""
        with self._lock:
            result = lib.argand_scene_advance(self._handle(), now, motion)
            self._after()
            self._raise(result)

    @property
    def time(self):
        with self._lock:
            return int(lib.argand_scene_time(self._handle()))

    @property
    def next_update(self):
        """When the scene has to be advanced and rendered next, or None: a host may sleep until then."""
        with self._lock:
            deadline = lib.argand_scene_next_update(self._handle())
            return deadline.at if deadline.scheduled else None

    def render(self, width, height):
        """Publish the tree at a size; the returned `Frame` is valid until the next render."""
        with self._lock:
            out = ffi.new("const ArgandFrame **")
            result = lib.argand_scene_render(self._handle(), cell_size((width, height)), out)
            if result == lib.ARGAND_RESULT_OK:
                self._tree._revision += 1
            self._raise(result)
            return Frame(self._tree, self._tree._revision)

    def dispatch(self, at, value, *, reserved=(), traverse_focus=False, clipboard=False):
        """Route one input through the tree, then turn the intents it raised into scene events. With `clipboard` the
        copy, cut and select-all keys work where no component uses them; `tree.copied` has the text."""
        owners, event, key_text = value._native(at)
        chords = ffi.new("ArgandKeyChord[]", [{"key": key, "modifiers": modifiers} for key, modifiers in reserved])
        policy = ffi.new("ArgandDispatchPolicy *", {"reserved": chords, "reserved_count": len(chords),
                                                   "traverse_focus": traverse_focus, "clipboard": clipboard})
        with self._lock:
            out = ffi.new("ArgandDispatchResult *")
            out.target.slot = 2**32 - 1
            result = lib.argand_scene_dispatch(self._handle(), event, key_text, policy, out)
            delivery = None
            if out.target.slot != 2**32 - 1:
                delivery = Dispatch(self._tree._node(out.target), bool(out.reserved), bool(out.consumed),
                                    bool(out.text_delivered), bool(out.copied))
            self._after()
            self._raise(result)
            return delivery

    def _write(self, function):
        with self._lock, JsonWriter() as writer:
            self._raise(function(self._handle(), writer._handle()))
            return writer.bytes()

    def info(self):
        """Elements, values, value descriptors, triggers, intents and pending schedules, as a dict."""
        return json.loads(self._write(lib.argand_scene_info))

    def help(self):
        """Every registered op with its fields, and every registered callback, as a dict."""
        return json.loads(self._write(lib.argand_scene_help))

    def blank(self):
        """The parts that the scene has and its last picture does not show, as a list of dicts with `id`, `op`, `why`
        ("no-room" or "nothing-drawn") and `bounds` ([column, row, columns, rows]). Render first."""
        return json.loads(self._write(lib.argand_scene_blank))

    def snapshot(self):
        """The whole model and runtime state as JSON bytes; `restore` puts it back."""
        return self._write(lib.argand_scene_snapshot)

    def restore(self, snapshot):
        """Replace the scene with a snapshot in a new tree, or fail and leave it unchanged."""
        with self._lock:
            owner, view = counted(snapshot)
            result = lib.argand_scene_restore(self._handle(), view)
            self._after()
            self._raise(result)

    def register_pack(self, pack):
        """Read a component pack (docs/PACKS.md: JSON text, bytes or a dict) and keep it; the place op makes its components."""
        with self._lock:
            owner, view = counted(pack if isinstance(pack, (str, bytes)) else json.dumps(pack))
            self._raise(lib.argand_scene_register_pack(self._handle(), view))

    def unregister_pack(self, name):
        """Forget a pack; what was placed from it stays."""
        with self._lock:
            self._raise(lib.argand_scene_unregister_pack(self._handle(), name.encode("utf-8")))

    def pack_put(self, pack, component):
        """Put one component (JSON text, bytes or a dict, as a pack of format 2 holds it) into the pack of that name, in
        place of one of the same name; the pack is made when there is none. A refusal changes no pack."""
        with self._lock:
            owner, view = counted(component if isinstance(component, (str, bytes)) else json.dumps(component))
            self._raise(lib.argand_scene_pack_put(self._handle(), pack.encode("utf-8"), view))

    def pack_remove(self, pack, component):
        """Take one component out of a pack; a pack left with none is unregistered."""
        with self._lock:
            self._raise(lib.argand_scene_pack_remove(self._handle(), pack.encode("utf-8"), component.encode("utf-8")))

    def pack_write(self, pack):
        """A pack's document, as a dict, to keep in a file and register another day."""
        with self._lock, JsonWriter() as writer:
            self._raise(lib.argand_scene_pack_write(self._handle(), pack.encode("utf-8"), writer._handle()))
            return json.loads(writer.bytes())

    def make_component(self, request):
        """A component made from an element of the scene and what is inside it (docs/PACKS.md), as a dict ready for
        pack_put. request: element, name, and optionally title, description, palette, size, params, rules, hidden, base."""
        owner, view = counted(request if isinstance(request, (str, bytes)) else json.dumps(request))
        with self._lock, JsonWriter() as writer:
            self._raise(lib.argand_scene_make_component(self._handle(), view, writer._handle()))
            return json.loads(writer.bytes())

    def expand(self, request):
        """What a place request would run, without running it, as a dict: commands, hidden parts, rules and target fields."""
        owner, view = counted(request if isinstance(request, (str, bytes)) else json.dumps(request))
        with self._lock, JsonWriter() as writer:
            self._raise(lib.argand_scene_expand(self._handle(), view, writer._handle()))
            return json.loads(writer.bytes())

    def import_source(self, name, source):
        """The scene commands in the source of a program in C, Rust, Go, Python or TypeScript (chosen by the
        extension of name), read without running it, as a dict: the commands with their lines, live data, packs,
        an Argand Stage project carried in comments, and each part not read or given a value, by line. source is text
        or bytes. A refusal raises SceneError saying why."""
        owner, view = counted(source)
        with self._lock, JsonWriter() as writer:
            self._raise(lib.argand_scene_import(self._handle(), name.encode("utf-8"), view, writer._handle()))
            return json.loads(writer.bytes())

    def name_node(self, node, name):
        """Name a node the host mounted itself so its intents become events "/host/<name>/<what>"."""
        with self._lock:
            check(lib.argand_scene_name_node(self._handle(), self._tree._id(node),
                                         ffi.NULL if name is None else name.encode("utf-8")))

    def register_op(self, op):
        """Register (or replace) an op. Field tables stay alive while it is registered."""
        with self._lock:
            keep = []
            fields = ffi.new("ArgandSceneField[]", [item._record(keep) for item in op.fields]) if op.fields else ffi.NULL
            hooks = Hooks(self, apply=op.apply, check=op.check, save=op.save, load=op.load, collect=op.collect)
            record = ffi.new("ArgandSceneOp *", {
                "name": c_string(op.name, keep), "help": c_string(op.help, keep), "kind": op.kind,
                "fields": fields, "field_count": len(op.fields), "user": hooks.handle, "flags": op.flags,
                "realizes": c_string(op.realizes, keep),
                "check": lib.argand_py_scene_check if op.check else ffi.NULL,
                "apply": lib.argand_py_scene_apply if op.apply else ffi.NULL,
                "save": lib.argand_py_scene_save if op.save else ffi.NULL,
                "load": lib.argand_py_scene_load if op.load else ffi.NULL,
                "collect": lib.argand_py_scene_collect if op.collect else ffi.NULL})
            check(lib.argand_scene_register(self._handle(), record))
            self._ops[op.name] = (op, hooks, keep, fields)

    def unregister_op(self, name):
        with self._lock:
            check(lib.argand_scene_unregister(self._handle(), name.encode("utf-8")))
            self._ops.pop(name, None)

    def has_op(self, name):
        with self._lock:
            return lib.argand_scene_find_op(self._handle(), name.encode("utf-8")) != ffi.NULL

    def register_callback(self, callback):
        """Register (or replace) a named paint hook or digits ink."""
        with self._lock:
            keep = []
            if (callback.hook is None) == (callback.ink is None):
                raise ValueError("a callback is either a paint hook or a digits ink")
            record = ffi.new("ArgandSceneCallback *")
            record.name = c_string(callback.name, keep)
            record.help = c_string(callback.help, keep)
            hooks = None
            if callback.make is None:
                if callback.hook is not None:
                    native, hooks = build_hook(self, callback.hook)
                    record.kind = lib.ARGAND_SCENE_CALLBACK_PAINT_HOOK
                    record.paint = native[0]
                else:
                    hooks = Hooks(self, ink=callback.ink.color)
                    record.kind = lib.ARGAND_SCENE_CALLBACK_DIGITS_INK
                    record.ink = {"color": lib.argand_py_digits_ink, "user": hooks.handle,
                                  "repaint_us": callback.ink.repaint_us}
            else:
                is_hook = callback.hook is not None
                template = callback.hook if is_hook else callback.ink
                if is_hook:
                    native, _ = build_hook(self, template)
                    record.kind = lib.ARGAND_SCENE_CALLBACK_PAINT_HOOK
                    record.paint = native[0]
                else:
                    record.kind = lib.ARGAND_SCENE_CALLBACK_DIGITS_INK
                    record.ink = {"color": lib.argand_py_digits_ink, "repaint_us": template.repaint_us}

                def kind(made, is_hook=is_hook):
                    if is_hook:
                        return {name: getattr(made, name) for name in ("glyph", "fill", "before", "after", "blend")}
                    return {"ink": made.color}

                hooks = Hooks(self, make=callback.make, release=callback.release, kind=kind)
                record.make = lib.argand_py_scene_make
                record.release = lib.argand_py_scene_release
                record.user = hooks.handle
            check(lib.argand_scene_register_callback(self._handle(), record))
            self._callbacks[callback.name] = (callback, hooks, keep, record)

    def unregister_callback(self, name):
        with self._lock:
            check(lib.argand_scene_unregister_callback(self._handle(), name.encode("utf-8")))
            self._callbacks.pop(name, None)

    def has_callback(self, name):
        with self._lock:
            return lib.argand_scene_find_callback(self._handle(), name.encode("utf-8")) != ffi.NULL


class SceneFeeds:
    """Live data for a scene, described as data (`<argand/scene_feed.h>`): a JSON array (text or a list) whose
    entries name an element, the option it writes and where the value comes from. `run` sends what is due before each
    advance. The clock source shows `wall_seconds` (Unix time) shifted by `utc_offset_seconds` at scene time zero;
    by default midnight, 1 January 1970, plus the scene's time, the same on every machine."""

    def __init__(self, feeds, *, wall_seconds=0, utc_offset_seconds=0):
        ensure_abi()
        options = ffi.new("ArgandSceneFeedOptions *")
        options.wall_seconds = int(wall_seconds)
        options.utc_offset_seconds = int(utc_offset_seconds)
        owner, view = counted(feeds if isinstance(feeds, (str, bytes)) else json.dumps(feeds))
        out = ffi.new("ArgandSceneFeeds **")
        check(lib.argand_scene_feeds_create(ffi.NULL, view, options, out))
        del owner
        self._native = ffi.gc(out[0], lib.argand_scene_feeds_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("the live data is closed")
        return self._native

    def __len__(self):
        return int(lib.argand_scene_feeds_count(self._handle()))

    def run(self, scene, now):
        """Send what is due at `now` (the scene's time in microseconds). Every due source runs; the first refused
        write raises SceneError naming the element and field."""
        with scene._lock:
            result = lib.argand_scene_feeds_run(self._handle(), scene._handle(), now)
            scene._after()
            if result != lib.ARGAND_RESULT_OK:
                raise SceneError(result, self.error)

    @property
    def error(self):
        """"<id>.<field>: <the scene's reason>" for the last refused run, or ""."""
        return ffi.string(lib.argand_scene_feeds_error(self._handle())).decode("utf-8")

    def close(self):
        handle, self._native = self._native, ffi.NULL
        if handle != ffi.NULL:
            ffi.release(handle)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_project_prepare(_context, scene, _screen):
    """Every screen has the vocabularies the wheel links, as a `Scene` has."""
    available = available_components()
    for name in ("spatial", "graph", "simulation"):
        register = getattr(lib, f"argand_scene_register_{name}", None)
        if name in available and register is not None:
            result = register(scene)
            if result != lib.ARGAND_RESULT_OK:
                return result
    return lib.ARGAND_RESULT_OK


class SceneProjectEvent(NamedTuple):
    """Something that happened in a `SceneProject`, for the program."""

    name: str
    """The path, such as /out/called."""
    screen: str
    """The screen it came from; empty for the rules of any screen."""
    payload: object
    """What came with it, or None."""
    value: float
    at: int
    """The project's time in microseconds."""
    dropped: int
    """How many before it were dropped because nobody fetched them."""


class SceneProject:
    """A program of several screens played from one document (`<argand/scene_project.h>`, docs/PROJECTS.md): JSON text or
    a dict. Each screen is a scene of its own with every vocabulary the wheel links. It reads no clock and calls no
    server: what `set`, `raise_event`, `go`, `deliver` and `fault` hand over takes effect in the next `advance`.
    A refused document raises SceneError naming the place and why."""

    def __init__(self, document):
        ensure_abi()
        self._native = ffi.NULL
        self._lock = RLock()
        options = ffi.new("ArgandSceneProjectOptions *", {"prepare": lib.argand_py_project_prepare})
        owner, view = counted(document if isinstance(document, (str, bytes)) else json.dumps(document, ensure_ascii=False))
        out = ffi.new("ArgandSceneProject **")
        why = ffi.new("char[]", 512)
        result = lib.argand_scene_project_create(ffi.NULL, view, options, out, why, len(why))
        del owner
        if result != lib.ARGAND_RESULT_OK:
            raise SceneError(result, ffi.string(why).decode("utf-8", "replace"))
        self._native = ffi.gc(out[0], lib.argand_scene_project_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand project is closed")
        return self._native

    def _call(self, function, *arguments):
        with self._lock:
            result = function(self._handle(), *arguments)
            if result != lib.ARGAND_RESULT_OK:
                raise SceneError(result, self.error)

    def set(self, field, value):
        """Give a shared field of the program ("by": "program") a value of its kind. None: it has none for now, and the
        last one stays."""
        owner, view = counted(json.dumps(value, ensure_ascii=False))
        self._call(lib.argand_scene_project_set, field.encode("utf-8"), view)
        del owner

    def raise_event(self, event, value=0.0, payload=None):
        """An event for the rules of the screen in view, and then for those of any screen."""
        owner, view = counted("" if payload is None else json.dumps(payload, ensure_ascii=False))
        self._call(lib.argand_scene_project_raise, event.encode("utf-8"), value, view)
        del owner

    def go(self, move_or_screen):
        """Ask for a move by its id, for a screen by its id, or for "back"."""
        self._call(lib.argand_scene_project_go, move_or_screen.encode("utf-8"))

    def deliver(self, connection, answer):
        """Hand over what a source sent (text or bytes), to be read as its connection says. An answer that cannot be
        read is no error: it makes the source failed."""
        owner, view = counted(answer)
        self._call(lib.argand_scene_project_deliver, connection.encode("utf-8"), view)
        del owner

    def fault(self, connection, why):
        """Say that a source did not answer, and why in plain words."""
        self._call(lib.argand_scene_project_fault, connection.encode("utf-8"), why.encode("utf-8"))

    def value(self, path):
        """What is there now: "/shared/wind", "/known/wind", "/source/weather/state", "/source/weather/age" or
        "/source/weather/why"; None for a path that names nothing. What was set is there from the next advance on."""
        with self._lock:
            text = text_of(lib.argand_scene_project_value(self._handle(), path.encode("utf-8")))
        return json.loads(text) if text else None

    def mock(self, name="", seed=0):
        """From the next advance on, give the fields that a connection sets made-up values, the same for a seed in every
        language. name is a case: everyday, empty, one, long, wide, missing, late, huge, below-zero, error or burst; "" is
        the document's own, None ends it. seed 0 is the document's. While it is on, deliver and fault are refused."""
        self._call(lib.argand_scene_project_mock, ffi.NULL if name is None else name.encode("utf-8"), seed)

    def dispatch(self, at, value, *, reserved=(), traverse_focus=False, clipboard=False):
        """Route one input to the screen in view and, for a key it does not take, to the rules of any screen. Says
        whether something took it."""
        owners, event, key_text = value._native(at)
        chords = ffi.new("ArgandKeyChord[]", [{"key": key, "modifiers": modifiers} for key, modifiers in reserved])
        policy = ffi.new("ArgandDispatchPolicy *", {"reserved": chords, "reserved_count": len(chords),
                                                   "traverse_focus": traverse_focus, "clipboard": clipboard})
        out = ffi.new("ArgandDispatchResult *")
        self._call(lib.argand_scene_project_dispatch, event, key_text, policy, out)
        del owners
        return bool(out.consumed)

    @property
    def copied(self):
        """What was last copied on the screen in view, or ""."""
        with self._lock:
            return text_of(lib.argand_scene_project_copied(self._handle()))

    def set_clock(self, wall_seconds, utc_offset_seconds=0):
        """What a clock in the live data shows at the project's time zero: Unix time, and local time minus UTC. Until it is
        said that is midnight of 1 January 1970."""
        self._call(lib.argand_scene_project_set_clock, wall_seconds, utc_offset_seconds)

    def set_cell_pixels(self, columns, rows):
        """How many pixels a cell has where the project is shown, for the pictures on every screen."""
        self._call(lib.argand_scene_project_set_cell_pixels, {"columns": columns, "rows": rows})

    def take_pressed_key(self):
        """The key that a press of a hint, as "n next", has made on any of the screens, as an `Input` to dispatch, or None
        (`Tree.take_pressed_key`)."""
        with self._lock:
            key, text = ffi.new("ArgandKeyInput *"), ffi.new("ArgandByteView *")
            if not lib.argand_scene_project_take_pressed_key(self._handle(), key, text):
                return None
            return Input.key(key.key, modifiers=key.modifiers, state=key.state, text=copy_view(text[0]))

    def set_finger_size(self, columns, rows):
        """`Tree.finger_size` for every screen."""
        self._call(lib.argand_scene_project_set_finger_size, {"columns": columns, "rows": rows})

    def script(self, text):
        """What happens at which time, a line each, such as "at 1200 key b" (docs/PROJECTS.md, "The same cells, twice").
        A line is done in the first advance that reaches its time, before that frame; the very first advance does none.
        An error names the line, and changes nothing."""
        owner, view = counted(text)
        self._call(lib.argand_scene_project_script, view)
        del owner

    def script_dump(self):
        """The file the script wants the frame written to, or None. Ask after every render until it is None: the lines
        after a dump wait for it."""
        path = ffi.new("ArgandByteView *")
        present = ffi.new("bool *")
        with self._lock:
            self._call(lib.argand_scene_project_script_dump, path, present)
            return text_of(path[0]) if present[0] else None

    @property
    def script_left(self):
        """How many lines of the script are still to come."""
        return int(lib.argand_scene_project_script_left(self._handle()))

    def advance(self, now, motion=lib.ARGAND_MOTION_FULL):
        """Run up to `now`, in microseconds. A rule that is refused stops nothing else: the frame is finished, and then
        SceneError raised."""
        self._call(lib.argand_scene_project_advance, now, motion)

    def render(self):
        """The frame at the document's size, a copy of your own, and its generation: the same number as before when
        nothing changed."""
        frame = ffi.new("const ArgandFrame **")
        generation = ffi.new("uint64_t *")
        with self._lock:
            self._call(lib.argand_scene_project_render, frame, generation)
            return OffscreenFrame._copy(frame[0]), int(generation[0])

    def generation(self):
        """Draw, and say only which frame it is."""
        frame = ffi.new("const ArgandFrame **")
        generation = ffi.new("uint64_t *")
        self._call(lib.argand_scene_project_render, frame, generation)
        return int(generation[0])

    def next_event(self):
        """The next `SceneProjectEvent`, or None."""
        event = ffi.new("ArgandSceneProjectEvent *")
        present = ffi.new("bool *")
        with self._lock:
            self._call(lib.argand_scene_project_next_event, event, present)
            if not present[0]:
                return None
            payload = text_of(event.payload)
            return SceneProjectEvent(text_of(event.name), text_of(event.screen), json.loads(payload) if payload else None,
                                     float(event.value), int(event.at), int(event.dropped))

    def events(self):
        """Every event that waits, as a list."""
        found = []
        while (event := self.next_event()) is not None:
            found.append(event)
        return found

    @property
    def size(self):
        """(columns, rows) of every screen."""
        size = lib.argand_scene_project_size(self._handle())
        return int(size.columns), int(size.rows)

    @property
    def time(self):
        """The project's time in microseconds."""
        return int(lib.argand_scene_project_time(self._handle()))

    @property
    def screen(self):
        """The id of the screen in view; during a transition the one that arrives."""
        return ffi.string(lib.argand_scene_project_screen(self._handle())).decode("utf-8")

    @property
    def mocking(self):
        """The case of mock data that is on, or None."""
        case = lib.argand_scene_project_mocking(self._handle())
        return None if case == ffi.NULL else ffi.string(case).decode("utf-8")

    @property
    def screens(self):
        """The ids of all screens, as the document has them."""
        native = self._handle()
        return [ffi.string(lib.argand_scene_project_screen_id(native, index)).decode("utf-8")
                for index in range(lib.argand_scene_project_screen_count(native))]

    @property
    def moving(self):
        """Whether a transition is on its way."""
        return bool(lib.argand_scene_project_moving(self._handle()))

    @property
    def error(self):
        """"where: why" of the last call, or "". After an `advance` that succeeded it can name a move or a source that
        was refused."""
        return ffi.string(lib.argand_scene_project_error(self._handle())).decode("utf-8", "replace")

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
