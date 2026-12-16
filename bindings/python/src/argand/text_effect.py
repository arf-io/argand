"""Text transitions: animated text effects, scrambles, trails and per-cluster poses.

An effect reveals, hides or transforms the grapheme clusters of one run of text over caller time. `paint`
lays the text out, applies the effect at `elapsed_us` and paints it through a `Surface` or, inside a custom
component or paint hook, a `Paint` context. `transform(sample, pose)` and `schedule(sample, slot)` are Python
callbacks that receive plain mutable records; an exception in one fails the paint and arrives as `CallError`.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import check, counted
from ._bridge import Call, Hooks, run
from ._values import cell_point, rgba, style_tuple, text_of, write_style
from .animation import AnimationPhase, Easing
from .color import Quantize
from .mix import MixRules
from .paint import set_glyph_bytes
from .raw import ffi, lib
from .surface import Surface


class EffectOrder(IntEnum):
    LOGICAL = lib.ARGAND_TEXT_EFFECT_LOGICAL
    REVERSE_LOGICAL = lib.ARGAND_TEXT_EFFECT_REVERSE_LOGICAL
    VISUAL = lib.ARGAND_TEXT_EFFECT_VISUAL
    REVERSE_VISUAL = lib.ARGAND_TEXT_EFFECT_REVERSE_VISUAL


class Visibility(IntEnum):
    REVEAL = lib.ARGAND_TEXT_REVEAL
    HIDE = lib.ARGAND_TEXT_HIDE
    VISIBLE = lib.ARGAND_TEXT_VISIBLE


class GlyphEffectKind(IntEnum):
    ORIGINAL = lib.ARGAND_TEXT_ORIGINAL_GLYPHS
    SCRAMBLE = lib.ARGAND_TEXT_SCRAMBLE
    FLIPBOARD = lib.ARGAND_TEXT_FLIPBOARD


class TrailMode(IntEnum):
    HISTORY = lib.ARGAND_TEXT_TRAIL_HISTORY
    ECHO = lib.ARGAND_TEXT_TRAIL_ECHO


class Hue(IntEnum):
    HSL = lib.ARGAND_TEXT_HUE_HSL
    OKLAB = lib.ARGAND_TEXT_HUE_OKLAB


class Ink(IntEnum):
    OVER = lib.ARGAND_TEXT_INK_OVER
    FLATTEN = lib.ARGAND_TEXT_INK_FLATTEN


class Rounding(IntEnum):
    NEAREST = lib.ARGAND_TEXT_ROUND_NEAREST
    HALF_UP = lib.ARGAND_TEXT_ROUND_HALF_UP
    FLOOR = lib.ARGAND_TEXT_ROUND_FLOOR


@dataclass(frozen=True)
class Schedule:
    """The per-cluster start schedule: `stagger_us` between ranks, seeded `jitter_us` and duration variation."""

    stagger_us: int = 0
    jitter_us: int = 0
    duration_variation_us: int = 0
    batch_size: int = 0
    seed: int = 0


@dataclass(frozen=True)
class GlyphEffect:
    """Replace each running cluster's glyph from an `alphabet` of strings: a scramble picks at random on
    `interval_us`, a flipboard steps through it (with zero `rotations` one step per interval)."""

    kind: int = GlyphEffectKind.ORIGINAL
    alphabet: tuple = ()
    interval_us: int = 0
    rotations: int = 0


@dataclass(frozen=True)
class Trails:
    """History layer n samples the effect n * spacing_us earlier; echo layer n is drawn at the current time
    just before its own cluster. Layer n uses opacity `decay` raised to n."""

    count: int = 0
    spacing_us: int = 0
    decay: float = 0.0
    mode: int = TrailMode.HISTORY


@dataclass
class TextPose:
    """The pose of one cluster that `transform` may change: the glyph, a cell `offset` before rounding, the
    `opacity` and `hue_degrees`; `recolor` paints `foreground` and `background` instead of the sampled style."""

    glyph: str
    offset: tuple
    opacity: float
    hue_degrees: float
    recolor: bool
    foreground: tuple
    background: tuple


@dataclass(frozen=True)
class TextEffectSample:
    """What a callback sees of one cluster: its place in the run, the clocks, the phase and trail layer."""

    glyph: str
    columns: int
    position: tuple
    source: tuple
    bidi_level: int
    visual_index: int
    logical_index: int
    rank: int
    count: int
    elapsed_us: int
    local_us: int
    duration_us: int
    progress: float
    travel: float
    seed: int
    identity: int
    phase: AnimationPhase
    start_us: float
    span_us: float
    age_us: float
    trail: int


def _sample(native):
    cluster = native.cluster
    return TextEffectSample(
        text_of(cluster.glyph), int(cluster.columns), (cluster.position.x, cluster.position.y),
        (int(cluster.source.begin), int(cluster.source.end)), int(cluster.bidi_level), int(native.visual_index),
        int(native.logical_index), int(native.rank), int(native.count), int(native.elapsed_us),
        int(native.local_us), int(native.duration_us), native.progress, native.travel, int(native.seed),
        int(native.identity), AnimationPhase(native.phase), native.start_us, native.span_us, native.age_us,
        int(native.trail))


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_text_transform(user, sample, pose):
    def body(hooks):
        value = TextPose(text_of(pose.glyph), (pose.offset.x, pose.offset.y), pose.opacity, pose.hue_degrees,
                         bool(pose.recolor), *style_tuple(pose.color))
        hooks.callables["transform"](_sample(sample), value)
        set_glyph_bytes(hooks, pose.glyph, value.glyph)
        pose.offset.x, pose.offset.y = value.offset
        pose.opacity, pose.hue_degrees, pose.recolor = value.opacity, value.hue_degrees, value.recolor
        write_style(pose.color, value.foreground, value.background)

    return run(user, "text transform", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_text_schedule(user, sample, slot):
    def body(hooks):
        slot[0].start_us, slot[0].duration_us = hooks.callables["schedule"](_sample(sample),
                                                                            (slot[0].start_us, slot[0].duration_us))

    return run(user, "text schedule", body)


@dataclass(frozen=True)
class TextEffect:
    """One effect. `transform(sample, pose)` combines arbitrary transformations for running clusters (every
    cluster in every phase with `transform_all`); `schedule(sample, (start_us, duration_us))` returns the
    cluster's replacement slot. Reduced motion settles the target."""

    delay_us: int = 0
    duration_us: int = 0
    timing: Schedule = field(default_factory=Schedule)
    order: int = EffectOrder.LOGICAL
    visibility: int = Visibility.REVEAL
    opacity_easing: int = Easing.LINEAR
    glyphs: GlyphEffect = field(default_factory=GlyphEffect)
    seed: int = 0
    trails: Trails = field(default_factory=Trails)
    transform: object = None
    schedule: object = None
    transform_all: bool = False
    hue: int = Hue.HSL
    quantize: int = Quantize.ENCODED
    ink: int = Ink.OVER
    rounding: int = Rounding.NEAREST
    mix: MixRules = field(default_factory=MixRules)

    def _native(self, call, keep):
        hooks = Hooks(call, transform=self.transform, schedule=self.schedule)
        alphabet = []
        for entry in self.glyphs.alphabet:
            owner, view = counted(entry)
            keep.append(owner)
            alphabet.append(view)
        views = ffi.new("ArgandByteView[]", alphabet) if alphabet else ffi.NULL
        keep.extend((hooks, views))
        native = ffi.new("ArgandTextEffect *", {
            "delay_us": self.delay_us, "duration_us": self.duration_us,
            "schedule": {name: getattr(self.timing, name)
                         for name in ("stagger_us", "jitter_us", "duration_variation_us", "batch_size", "seed")},
            "order": self.order, "visibility": self.visibility, "opacity_easing": self.opacity_easing,
            "glyphs": {"kind": self.glyphs.kind, "alphabet": views, "count": len(alphabet),
                       "interval_us": self.glyphs.interval_us, "rotations": self.glyphs.rotations},
            "seed": self.seed,
            "trails": {"count": self.trails.count, "spacing_us": self.trails.spacing_us,
                       "decay": self.trails.decay, "mode": self.trails.mode},
            "transform": lib.argand_py_text_transform if self.transform else ffi.NULL,
            "context": hooks.handle,
            "schedule_hook": lib.argand_py_text_schedule if self.schedule else ffi.NULL,
            "transform_all": self.transform_all, "hue": self.hue, "quantize": self.quantize, "ink": self.ink,
            "rounding": self.rounding, "mix": self.mix._record(call, keep)})
        keep.append(native)
        return native


def paint(target, position, text, effect, *, foreground=(255, 255, 255, 255), background=(0, 0, 0, 0), owner=0,
          elapsed_us=0, motion=lib.ARGAND_MOTION_FULL, width=(lib.ARGAND_WIDTH_ONE, lib.ARGAND_WIDTH_TWO), tab_stop=4,
          direction=lib.ARGAND_DIRECTION_AUTO):
    """Lay `text` out and paint it with `effect` at `elapsed_us`.

    `target` is a `Surface` (positions are view-local, and the write is one atomic publication) or a `Paint`
    context (positions are component-local, written by the mounted node)."""
    call = target if isinstance(target, Surface) else Call()     # failures are reported by whoever owns the write
    keep = []
    text_owner, view = counted(text)
    options = ffi.new("ArgandTextLayoutOptions *", {"width": {"ambiguous": width[0], "emoji": width[1]},
                                                "align": lib.ARGAND_TEXT_ALIGN_START, "base_direction": direction,
                                                "tab_stop": tab_stop})
    layout = ffi.new("ArgandTextLayout **")
    check(lib.argand_text_layout_create_borrowed(ffi.NULL, view, options, layout))
    layout = ffi.gc(layout[0], lib.argand_text_layout_destroy)
    try:
        paint_options = ffi.new("ArgandTextPaintOptions *", {
            "base": {"color": {"foreground": rgba(foreground), "background": rgba(background)}, "owner": owner},
            "elapsed_us": elapsed_us, "motion": motion})
        native = effect._native(call, keep)
        at = ffi.new("ArgandCellPoint *", cell_point(position))[0]
        if isinstance(target, Surface):
            call._finish(lib.argand_text_effect_paint(target._native, at, layout, paint_options, native))
        else:
            call._finish(lib.argand_paint_text_effect(target._handle(), at, layout, paint_options, native))
    finally:
        ffi.release(layout)
