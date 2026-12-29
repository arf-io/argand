"""Scalar animation on caller-owned local time."""

from dataclasses import dataclass
from enum import IntEnum

from ._base import NativeError, ensure_abi
from .raw import ffi, lib


class Easing(IntEnum):
    LINEAR = lib.ARGAND_LINEAR
    EASE_IN = lib.ARGAND_EASE_IN
    EASE_OUT = lib.ARGAND_EASE_OUT
    EASE_IN_OUT = lib.ARGAND_EASE_IN_OUT
    SMOOTH = lib.ARGAND_SMOOTH
    SMOOTHER = lib.ARGAND_SMOOTHER
    SINE = lib.ARGAND_SINE
    STEP_START = lib.ARGAND_STEP_START
    STEP_END = lib.ARGAND_STEP_END
    CUBIC_IN_OUT = lib.ARGAND_CUBIC_IN_OUT
    BOUNCE_OUT = lib.ARGAND_BOUNCE_OUT
    SPRING = lib.ARGAND_SPRING


class Repeat(IntEnum):
    ONCE = lib.ARGAND_ONCE
    LOOP = lib.ARGAND_LOOP
    PING_PONG = lib.ARGAND_PING_PONG


class AnimationPhase(IntEnum):
    DELAYED = lib.ARGAND_DELAYED
    RUNNING = lib.ARGAND_RUNNING
    FINISHED = lib.ARGAND_FINISHED


@dataclass(frozen=True)
class AnimationSample:
    value: float
    progress: float
    iteration: int
    phase: AnimationPhase
    direction: int


def sample_tween(from_value, to_value, duration_us, elapsed_us, *,
                 delay_us=0, easing=Easing.LINEAR, repeat=Repeat.ONCE):
    """Evaluate a scalar tween without advancing a clock or retaining state."""
    ensure_abi()
    tween = ffi.new("ArgandTween *", {
        "from": from_value, "to": to_value, "duration_us": duration_us,
        "delay_us": delay_us, "easing": easing, "repeat": repeat,
    })
    sample = ffi.new("ArgandAnimationSample *")
    status = lib.argand_tween_sample(tween, elapsed_us, sample)
    if status == lib.ARGAND_INVALID_ARGUMENT:
        raise NativeError(lib.ARGAND_RESULT_INVALID_ARGUMENT)
    if status == lib.ARGAND_OUT_OF_RANGE:
        raise NativeError(lib.ARGAND_RESULT_OUT_OF_RANGE)
    if status != lib.ARGAND_OK:
        raise NativeError(status)
    return AnimationSample(sample.value, sample.progress, sample.iteration,
                           AnimationPhase(sample.phase), sample.direction)
