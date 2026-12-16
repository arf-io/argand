"""Camera rigs: poses, input-driven rigs, turning, dollying and fitting.

A `CameraPose` is a position with yaw, pitch and roll in degrees. A `CameraRig` turns pointer and wheel input
into pose changes for an orbit, head, dolly, crane, chase or spacecraft camera, with axis mappings and limits;
`compose` yields the final pose. A `FlightPlan` (steps, cruise or orbit) is a scripted path whose pose follows
from the elapsed time. Every function takes an optional `Math` (see `argand.numeric`) as its source
of sine, cosine and square root, so poses are the same on every platform. Poses and vectors are plain values.
"""

from dataclasses import dataclass
from enum import IntEnum

from ._base import check
from ._bridge import Call
from ._components import require
from ._values import vec3, vec3_tuple
from .raw import ffi, lib
from .spatial import Camera

require("spatial")


class RigKind(IntEnum):
    ORBIT = lib.ARGAND_CAMERA_RIG_ORBIT
    HEAD = lib.ARGAND_CAMERA_RIG_HEAD
    DOLLY = lib.ARGAND_CAMERA_RIG_DOLLY
    CRANE = lib.ARGAND_CAMERA_RIG_CRANE
    CHASE = lib.ARGAND_CAMERA_RIG_CHASE
    SPACECRAFT = lib.ARGAND_CAMERA_RIG_SPACECRAFT


class RigMode(IntEnum):
    ORBIT = lib.ARGAND_CAMERA_MODE_ORBIT
    PAN = lib.ARGAND_CAMERA_MODE_PAN
    FLY = lib.ARGAND_CAMERA_MODE_FLY


@dataclass(frozen=True)
class CameraPose:
    position: tuple = (0.0, 0.0, 0.0)
    yaw: float = 0.0
    pitch: float = 0.0
    roll: float = 0.0

    def _native(self):
        return ffi.new("ArgandCameraPose *", {"position": vec3(self.position), "yaw": self.yaw, "pitch": self.pitch,
                                          "roll": self.roll})

    @classmethod
    def _read(cls, native):
        return cls(vec3_tuple(native.position), native.yaw, native.pitch, native.roll)

    def basis(self, math=None):
        """(right, up, forward) unit vectors."""
        call, keep = Call(), []
        right, up, forward = (ffi.new("ArgandVec3 *") for _ in range(3))
        call._finish(lib.argand_camera_pose_basis(self._native(), _math(math, call, keep), right, up, forward))
        return vec3_tuple(right), vec3_tuple(up), vec3_tuple(forward)

    def to_spatial(self, math=None):
        """The pose as a `spatial.Camera`."""
        call, keep = Call(), []
        out = ffi.new("ArgandSpatialCamera *")
        call._finish(lib.argand_camera_pose_to_spatial(self._native(), _math(math, call, keep), out))
        return Camera._read(out)


def _math(math, call, keep):
    return math._native(call, keep) if math is not None else ffi.NULL


def wrap_degrees(degrees):
    return lib.argand_camera_wrap_degrees(degrees)


@dataclass(frozen=True)
class RigInput:
    """`delta` is the input axes x, y, z (pointer x, y and wheel); `pan` is an explicit pan gesture; `pivot` the
    grab point or target; `locked` rotates only (the position is owned elsewhere, as in path travel)."""

    delta: tuple = (0.0, 0.0, 0.0)
    pan: bool = False
    pivot: tuple = (0.0, 0.0, 0.0)
    locked: bool = False


class CameraRig:
    """A camera rig. Its state lives in the native record; methods return new poses."""

    def __init__(self, kind, body=CameraPose()):
        out = ffi.new("ArgandCameraRig *")
        check(lib.argand_camera_rig_init(kind, body._native(), out))
        self._rig = out

    @property
    def kind(self):
        return RigKind(self._rig.kind)

    @property
    def mode(self):
        return RigMode(self._rig.mode)

    @mode.setter
    def mode(self, mode):
        self._rig.mode = mode

    def axes(self, mode):
        """The default (action, disabled, invert, sensitivity) of the three input axes for a mode."""
        out = ffi.new("ArgandCameraAxis[3]")
        check(lib.argand_camera_rig_axes(mode, out))
        return [(int(axis.action), bool(axis.disabled), bool(axis.invert), axis.sensitivity) for axis in out]

    def limit_pitch(self, minimum, maximum):
        self._rig.limits.pitch, self._rig.limits.pitch_min, self._rig.limits.pitch_max = True, minimum, maximum

    def limit_distance(self, minimum, maximum):
        limits = self._rig.limits
        limits.distance, limits.distance_min, limits.distance_max = True, minimum, maximum

    def input(self, rig_input, body, math=None):
        """Apply one input to the body pose and return the new body pose."""
        call, keep = Call(), []
        pose = body._native()
        native = ffi.new("ArgandCameraRigInput *", {"delta": vec3(rig_input.delta), "pan": rig_input.pan,
                                                "pivot": vec3(rig_input.pivot), "locked": rig_input.locked})
        call._finish(lib.argand_camera_rig_input(self._rig, native, pose, _math(math, call, keep)))
        return CameraPose._read(pose)

    def set_crane(self, pivot, boom, body):
        pose = body._native()
        check(lib.argand_camera_rig_set_crane(self._rig, vec3(pivot), vec3(boom), pose))
        return CameraPose._read(pose)

    def attach(self, target, body, *, keep_offset=True):
        """Attach to a moving target; returns the body pose."""
        pose = body._native()
        check(lib.argand_camera_rig_attach(self._rig, vec3(target), keep_offset, pose))
        return CameraPose._read(pose)

    def compose(self, body, target=(0.0, 0.0, 0.0), math=None):
        """The final camera pose: the body with the rig's head, boom or chase applied."""
        call, keep = Call(), []
        out = ffi.new("ArgandCameraPose *")
        call._finish(lib.argand_camera_rig_compose(self._rig, body._native(), vec3(target), _math(math, call, keep),
                                               out))
        return CameraPose._read(out)


def turn(pose, yaw, pitch, *, orbit=False, target=(0.0, 0.0, 0.0), min_distance=0.0, pitch_min=-90.0,
         pitch_max=90.0, math=None):
    """Turn a pose by yaw and pitch degrees, about `target` when `orbit` is set."""
    call, keep = Call(), []
    native = pose._native()
    options = ffi.new("ArgandCameraTurn *", {"orbit": orbit, "target": vec3(target), "min_distance": min_distance,
                                         "pitch_min": pitch_min, "pitch_max": pitch_max})
    call._finish(lib.argand_camera_turn(native, options, yaw, pitch, _math(math, call, keep)))
    return CameraPose._read(native)


def move(pose, local, target=None, math=None):
    """Move by a local (right, up, forward) vector; a `target` moves with the pose. Returns (pose, target)."""
    call, keep = Call(), []
    native = pose._native()
    moved = ffi.new("ArgandVec3 *", vec3(target)) if target is not None else ffi.NULL
    call._finish(lib.argand_camera_move(native, vec3(local), moved, _math(math, call, keep)))
    return CameraPose._read(native), (vec3_tuple(moved) if target is not None else None)


def dolly(pose, target, units, *, min_distance=0.0, max_distance=0.0, math=None):
    call, keep = Call(), []
    native = pose._native()
    call._finish(lib.argand_camera_dolly(native, vec3(target), units, min_distance, max_distance,
                                     _math(math, call, keep)))
    return CameraPose._read(native)


class FlightStepKind(IntEnum):
    CRUISE = lib.ARGAND_FLIGHT_CRUISE
    TURN = lib.ARGAND_FLIGHT_TURN
    CLIMB = lib.ARGAND_FLIGHT_CLIMB
    DIVE = lib.ARGAND_FLIGHT_DIVE
    ROLL = lib.ARGAND_FLIGHT_ROLL
    ORBIT = lib.ARGAND_FLIGHT_ORBIT


class FlightPlanKind(IntEnum):
    STEPS = lib.ARGAND_FLIGHT_PLAN_STEPS
    CRUISE = lib.ARGAND_FLIGHT_PLAN_CRUISE
    ORBIT = lib.ARGAND_FLIGHT_PLAN_ORBIT


class FlightProfile(IntEnum):
    CONSTANT_RATE = lib.ARGAND_FLIGHT_CONSTANT_RATE
    EASED = lib.ARGAND_FLIGHT_EASED


class FlightOrbitLaw(IntEnum):
    STABLE = lib.ARGAND_FLIGHT_ORBIT_STABLE
    ESCAPE = lib.ARGAND_FLIGHT_ORBIT_ESCAPE
    FALLING = lib.ARGAND_FLIGHT_ORBIT_FALLING


@dataclass(frozen=True)
class FlightStep:
    """One manoeuvre. `degrees` is the yaw change of a turn, the pitch change of a climb or dive, the roll of a
    roll and the sweep of an orbit (zero: a full circle); a `coordinated` turn banks by `bank`. Orbit steps
    circle `target` at `radius`, approaching at `approach_rate`, aiming at `aim_rate`, growing by `growth` and
    bobbing by `bob` degrees. `yaw`, `pitch` and `roll` are further changes in degrees made at the same time as the
    kind's own (`pitch` positive climbs); on an orbit step they turn the view away from the target."""

    kind: int = FlightStepKind.CRUISE
    duration_us: int = 0
    speed: float = 0.0
    degrees: float = 0.0
    bank: float = 0.0
    coordinated: bool = False
    target: tuple = (0.0, 0.0, 0.0)
    radius: float = 0.0
    approach_rate: float = 0.0
    aim_rate: float = 0.0
    growth: float = 0.0
    bob: float = 0.0
    yaw: float = 0.0
    pitch: float = 0.0
    roll: float = 0.0

    def _record(self):
        return {"kind": self.kind, "duration_us": self.duration_us, "speed": self.speed, "degrees": self.degrees,
                "bank": self.bank, "coordinated": self.coordinated, "target": vec3(self.target),
                "radius": self.radius, "approach_rate": self.approach_rate, "aim_rate": self.aim_rate,
                "growth": self.growth, "bob": self.bob, "yaw": self.yaw, "pitch": self.pitch, "roll": self.roll}


@dataclass(frozen=True)
class FlightOrbit:
    """An orbit plan circles `target` from the origin's position, looking at it, once per `period_seconds`."""

    law: int = FlightOrbitLaw.STABLE
    target: tuple = (0.0, 0.0, 0.0)
    period_seconds: float = 0.0
    radial_rate: float = 0.0
    min_radius: float = 0.0
    bank: float = 0.0
    bank_seconds: float = 0.0


@dataclass(frozen=True)
class FlightPlan:
    """A camera path as a value: the pose follows from `origin` and the elapsed time. STEPS runs `steps` in order
    and holds the last pose, or with `repeat` plays them again from the pose reached; CRUISE travels at
    `cruise_speed` along the heading (the origin's unless `heading`); ORBIT follows `orbit`. `look` is a head offset
    (yaw, pitch, roll) added after the plan."""

    kind: int = FlightPlanKind.STEPS
    origin: CameraPose = CameraPose()
    steps: tuple = ()
    profile: int = FlightProfile.CONSTANT_RATE
    easing: int = 0
    quadrature: int = 0
    pitch_min: float = 0.0
    pitch_max: float = 0.0
    cruise_speed: float = 0.0
    heading: bool = False
    heading_yaw: float = 0.0
    heading_pitch: float = 0.0
    orbit: FlightOrbit = FlightOrbit()
    target_offset: tuple = (0.0, 0.0, 0.0)
    look: tuple = (0.0, 0.0, 0.0)
    look_pitch_min: float = 0.0
    look_pitch_max: float = 0.0
    repeat: bool = False

    def _native(self, keep):
        """The ArgandFlightPlan; it and its steps array are appended to keep, which must outlive every native read."""
        steps = ffi.new("ArgandFlightStep[]", [s._record() for s in self.steps]) if self.steps else ffi.NULL
        o = self.orbit
        native = ffi.new("ArgandFlightPlan *", {
            "kind": self.kind, "origin": self.origin._native()[0], "steps": steps, "step_count": len(self.steps),
            "profile": self.profile, "easing": self.easing, "quadrature": self.quadrature,
            "pitch_min": self.pitch_min, "pitch_max": self.pitch_max, "cruise_speed": self.cruise_speed,
            "heading": self.heading, "heading_yaw": self.heading_yaw, "heading_pitch": self.heading_pitch,
            "orbit": {"law": o.law, "target": vec3(o.target), "period_seconds": o.period_seconds,
                      "radial_rate": o.radial_rate, "min_radius": o.min_radius, "bank": o.bank,
                      "bank_seconds": o.bank_seconds},
            "target_offset": vec3(self.target_offset), "look": vec3(self.look),
            "look_pitch_min": self.look_pitch_min, "look_pitch_max": self.look_pitch_max, "repeat": self.repeat})
        keep.extend((steps, native))
        return native

    def pose(self, elapsed_us, math=None):
        """The camera pose `elapsed_us` into the plan (`argand_flight_pose`)."""
        call, keep = Call(), []
        out = ffi.new("ArgandCameraPose *")
        call._finish(lib.argand_flight_pose(self._native(keep), elapsed_us, _math(math, call, keep), out))
        return CameraPose._read(out)

    def duration(self):
        """The scripted duration in microseconds; zero for cruise and orbit plans."""
        keep, out = [], ffi.new("ArgandTimeUs *")
        check(lib.argand_flight_duration(self._native(keep), out))
        return int(out[0])


def flight_pose(plan, elapsed_us, math=None):
    return plan.pose(elapsed_us, math)


def fit(pose, points, *, fov_degrees, width, height, padding=0.0, min_distance=0.0, math=None):
    """Back the pose off along its forward axis until every point is in view; returns (pose, target)."""
    call, keep = Call(), []
    native = pose._native()
    vectors = ffi.new("ArgandVec3[]", [vec3(p) for p in points])
    options = ffi.new("ArgandCameraFit *", {"points": vectors, "count": len(points), "fov_degrees": fov_degrees,
                                        "width": width, "height": height, "padding": padding,
                                        "min_distance": min_distance})
    target = ffi.new("ArgandVec3 *")
    call._finish(lib.argand_camera_fit(native, options, target, _math(math, call, keep)))
    return CameraPose._read(native), vec3_tuple(target)
