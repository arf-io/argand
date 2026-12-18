"""Status areas: translucent regions that show posted messages with their own motion and lifetime.

A message is still, scrolls as a marquee, fades in and out, or pops, and everything is mixed over what lies
beneath, so areas nest and stack over any scene. Messages flow top to bottom (`ORDERED`), one at a time in
priority order with a gap between them (`QUEUE`), or at their own cell (`DIRECT`). A tint is a
(color, alpha) pair. An action button pressed by the user emits an `INTENT_STATUS` intent once per action.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import check, counted
from ._bridge import Hooks, run
from ._values import rgba, rgba_tuple
from .mix import MixOptions
from .raw import ffi, lib
from .skin import BorderGlyphs

INTENT_STATUS = int(lib.ARGAND_INTENT_STATUS)
# The stock limits, which a zero in the area's options selects.
MAX_ACTIONS = int(lib.ARGAND_STATUS_MAX_ACTIONS)
MAX_MESSAGES = int(lib.ARGAND_STATUS_MAX_MESSAGES)
MAX_KEY_BYTES = int(lib.ARGAND_STATUS_MAX_KEY_BYTES)


class StatusMode(IntEnum):
    STATIC = lib.ARGAND_STATUS_STATIC
    HORIZONTAL = lib.ARGAND_STATUS_HORIZONTAL
    VERTICAL = lib.ARGAND_STATUS_VERTICAL
    FADE = lib.ARGAND_STATUS_FADE
    POP = lib.ARGAND_STATUS_POP
    HORIZONTAL_FADE = lib.ARGAND_STATUS_HORIZONTAL_FADE
    VERTICAL_FADE = lib.ARGAND_STATUS_VERTICAL_FADE


class StatusLayout(IntEnum):
    ORDERED = lib.ARGAND_STATUS_ORDERED
    QUEUE = lib.ARGAND_STATUS_QUEUE
    DIRECT = lib.ARGAND_STATUS_DIRECT


class StatusCoalesce(IntEnum):
    NONE = lib.ARGAND_STATUS_COALESCE_NONE
    COUNT = lib.ARGAND_STATUS_COALESCE_COUNT
    REPLACE_QUEUED = lib.ARGAND_STATUS_COALESCE_REPLACE_QUEUED


class StatusState(IntEnum):
    QUEUED = lib.ARGAND_STATUS_QUEUED
    SHOWN = lib.ARGAND_STATUS_SHOWN
    EXPIRED = lib.ARGAND_STATUS_EXPIRED
    DISMISSED = lib.ARGAND_STATUS_DISMISSED


CLEAR_TINT = ((0, 0, 0, 0), 0.0)


def _tint(value):
    color, alpha = value
    return {"color": rgba(color), "alpha": alpha}


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_status_ink(user, message, cluster, cell, now, ink):
    def body(hooks):
        replacement = hooks.callables["ink"](int(message), int(cluster), (cell.x, cell.y), int(now),
                                             (rgba_tuple(ink.color), ink.alpha))
        if replacement is not None:
            color, alpha = replacement
            ink.color = rgba(color)
            ink.alpha = alpha

    return run(user, "status ink", body)


@dataclass(frozen=True)
class StatusActionStyle:
    fill: tuple = CLEAR_TINT
    border: tuple = CLEAR_TINT
    label: tuple = CLEAR_TINT

    def _record(self):
        return {"fill": _tint(self.fill), "border": _tint(self.border), "label": _tint(self.label)}


@dataclass(frozen=True)
class StatusAreaOptions:
    """A default record draws text in the stock foreground with no fill or frame. Speeds are cells per
    second. `ink(message, cluster, cell, now, tint) -> tint | None` overrides each glyph's ink, for patterned
    or indexed color."""

    fill: tuple = CLEAR_TINT
    fill_mix: MixOptions = field(default_factory=MixOptions)
    framed: bool = False
    border: BorderGlyphs = field(default_factory=BorderGlyphs)
    border_ink: tuple = CLEAR_TINT
    padding: int = 0
    margin: int = 0
    layout: int = StatusLayout.ORDERED
    speed_x: float = 0.0
    speed_y: float = 0.0
    fade_us: int = 0
    gap_us: int = 0
    hide_empty: bool = False
    text: tuple = CLEAR_TINT
    ink: object = None
    action_border: BorderGlyphs = field(default_factory=BorderGlyphs)
    action: StatusActionStyle = field(default_factory=StatusActionStyle)
    action_used: StatusActionStyle = field(default_factory=StatusActionStyle)
    # Limits, zero for the stock values: the messages kept (finished ones too; a full area forgets the oldest
    # finished one), the actions a message takes and the bytes of its key.
    max_messages: int = 0
    max_actions: int = 0
    max_key_bytes: int = 0

    def _native(self, owner, keep):
        hooks = Hooks(owner, ink=self.ink)
        keep.append(hooks)
        native = ffi.new("ArgandStatusAreaOptions *", {
            "fill": _tint(self.fill), "fill_mix": self.fill_mix._record(owner, keep), "framed": self.framed,
            "border": self.border._native(), "border_ink": _tint(self.border_ink), "padding": self.padding,
            "margin": self.margin, "layout": self.layout, "speed_x": self.speed_x, "speed_y": self.speed_y,
            "fade_us": self.fade_us, "gap_us": self.gap_us, "hide_empty": self.hide_empty,
            "text": _tint(self.text), "ink": lib.argand_py_status_ink if self.ink else ffi.NULL,
            "ink_user": hooks.handle, "action_border": self.action_border._native(),
            "action": self.action._record(), "action_used": self.action_used._record(),
            "max_messages": self.max_messages, "max_actions": self.max_actions, "max_key_bytes": self.max_key_bytes})
        keep.append(native)
        return native


@dataclass(frozen=True)
class StatusAction:
    """One action button; `value` is reported with the activation, and `dismiss` closes the message."""

    id: int
    label: str
    value: float = 0.0
    dismiss: bool = False


@dataclass(frozen=True)
class StatusMessage:
    """A message. A zero `id` takes the next free identity. A zero `duration_us` never expires; a nonzero
    `dwell_per_cluster_us` derives the dwell from the cluster count, clamped to its bounds. `ready_us` is an
    absolute tree time (zero: when posted). `priority` (0 to 100) picks the next queued message."""

    text: str
    id: int = 0
    key: str = ""
    mode: int = StatusMode.STATIC
    priority: int = 0
    ready_us: int = 0
    duration_us: int = 0
    dwell_per_cluster_us: int = 0
    min_duration_us: int = 0
    max_duration_us: int = 0
    position: tuple = (0, 0)
    coalesce: int = StatusCoalesce.NONE
    important: bool = False
    actions: tuple = ()

    def _native(self, keep):
        text, text_view = counted(self.text)
        key, key_view = counted(self.key)
        records = []
        for action in self.actions:
            label, label_view = counted(action.label)
            keep.append(label)
            records.append({"id": action.id, "label": label_view, "value": action.value, "dismiss": action.dismiss})
        actions = ffi.new("ArgandStatusAction[]", records) if records else ffi.NULL
        keep.extend((text, key, actions))
        native = ffi.new("ArgandStatusMessage *", {
            "id": self.id, "text": text_view, "key": key_view, "mode": self.mode, "priority": self.priority,
            "ready_us": self.ready_us, "duration_us": self.duration_us,
            "dwell_per_cluster_us": self.dwell_per_cluster_us, "min_duration_us": self.min_duration_us,
            "max_duration_us": self.max_duration_us, "position": {"x": self.position[0], "y": self.position[1]},
            "coalesce": self.coalesce, "important": self.important, "actions": actions,
            "action_count": len(records)})
        keep.append(native)
        return native


@dataclass(frozen=True)
class StatusRecord:
    id: int
    state: StatusState
    shown_at: int
    duration_us: int
    occurrences: int
    replacements: int
    important: bool
    acknowledged: bool


@dataclass(frozen=True)
class StatusEvent:
    """A pressed action: the message, the action and the value reported with it."""

    message: int
    action: int
    value: float


class StatusMixin:
    """Tree methods for status areas."""

    def mount_status_area(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_status_area_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "status", *keep)
        return node

    def set_status_area(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_status_area_set, node, native)
        self.retain(node, "status", *keep)

    def post_status(self, node, message):
        """Post at the latest tree time; returns the message identity. An unacknowledged important message
        cannot be replaced."""
        keep = []
        native = message._native(keep)
        with self._lock:
            out = ffi.new("uint64_t *")
            self._finish(self._call(lib.argand_status_post, self._id(node), native, out))
            return int(out[0])

    def status_record(self, node, message_id):
        out = self._read_stock_with(lib.argand_status_record, node, message_id, ffi.new("ArgandStatusRecord *"))
        return StatusRecord(int(out.id), StatusState(out.state), int(out.shown_at), int(out.duration_us),
                            int(out.occurrences), int(out.replacements), bool(out.important),
                            bool(out.acknowledged))

    def _read_stock_with(self, function, node, argument, out):
        with self._lock:
            check(function(self._handle(), self._id(node), argument, out))
            return out

    def acknowledge_status(self, node, message_id):
        self._update_stock(lib.argand_status_acknowledge, node, message_id)

    def dismiss_status(self, node, message_id):
        self._update_stock(lib.argand_status_dismiss, node, message_id)

    def peek_status_event(self):
        """The status event at the head of the intent queue, or None; it stays queued until `pop_intent`."""
        with self._lock:
            intent = ffi.new("ArgandEventIntentView *")
            if not lib.argand_tree_peek_event_intent(self._handle(), intent) or intent.intent.kind != INTENT_STATUS:
                return None
            out = ffi.new("ArgandStatusEvent *")
            check(lib.argand_status_event_decode(intent[0], out))
            return StatusEvent(int(out.message), int(out.action), out.value)
