"""Particle emitters and programs.

An analytic `ParticleEmitter` schedules seeded births from options alone and samples any particle at any time.
Adding a `ParticleProgram` with `birth`, `spawn` and `integrate` callbacks and a stepping `rate` makes it a
fixed-step simulation: `advance(now)` runs every step due by `now` (step k is at floor(k * 1e6 / rate)
microseconds), spawning into the lowest free slots, then freeing and integrating in slot order. A particle whose
`integrate` sets `settled` and clears `alive` goes to the emitter's `Deposits`. Callbacks receive plain values and
a mutable `ParticleState`; an exception stops the call and arrives as `CallError`. Painting layers and the
primitive sink are in the raw layer.
"""

from dataclasses import dataclass, field
from threading import RLock

from ._base import check, ensure_abi
from ._bridge import Call, Hooks, run
from ._values import rgba, rgba_tuple
from .animation import Easing
from .raw import ffi, lib

# The stock limits, which a zero in the options' max_ fields selects.
MAX_CAPACITY = int(lib.ARGAND_PARTICLE_MAX_CAPACITY)
MAX_BATCH = int(lib.ARGAND_PARTICLE_MAX_BATCH)


@dataclass
class ParticleState:
    """One simulated particle. `ordinal`, `serial`, `slot` and `born_step` are set by the emitter; `life_steps`,
    `phase` and `user` belong to the program, and `settled` makes the particle a deposit when `integrate` also
    clears `alive`."""

    ordinal: int = 0
    serial: int = 0
    slot: int = 0
    born_step: int = 0
    life_steps: int = 0
    phase: int = 0
    position: list = field(default_factory=lambda: [0.0, 0.0, 0.0])
    velocity: list = field(default_factory=lambda: [0.0, 0.0, 0.0])
    size: float = 0.0
    angle: float = 0.0
    heat: float = 0.0
    user: int = 0
    settled: bool = False

    @classmethod
    def _read(cls, native):
        return cls(int(native.ordinal), int(native.serial), int(native.slot), int(native.born_step),
                   int(native.life_steps), int(native.phase), list(native.position), list(native.velocity),
                   native.size, native.angle, native.heat, int(native.user), bool(native.settled))

    def _write(self, native):
        native.life_steps, native.phase, native.size, native.angle = self.life_steps, self.phase, self.size, self.angle
        native.heat, native.user, native.settled = self.heat, self.user, self.settled
        for i in range(3):
            native.position[i], native.velocity[i] = self.position[i], self.velocity[i]


@ffi.def_extern()
def argand_py_particle_birth(user, ordinal, time_us):
    hooks = ffi.from_handle(user)
    try:
        born = hooks.callables["birth"](int(ordinal))
    except BaseException as cause:
        hooks.fail("particle birth", cause)
        return False
    if born is None:
        return False
    time_us[0] = born
    return True


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_particle_spawn(user, at, state):
    def body(hooks):
        value = ParticleState._read(state)
        hooks.callables["spawn"](value, int(at.step), int(at.now))
        value._write(state)

    return run(user, "particle spawn", body)


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_particle_integrate(user, at, state, alive):
    def body(hooks):
        value = ParticleState._read(state)
        keep = hooks.callables["integrate"](value, int(at.step), int(at.now))
        value._write(state)
        alive[0] = True if keep is None else bool(keep)

    return run(user, "particle integrate", body)


@dataclass(frozen=True)
class ParticleProgram:
    """The stepped callbacks. `birth(ordinal) -> time_us | None` gives an ordinal's birth time (None past the
    schedule; times never decrease). `spawn(state, step, now)` fills a new particle. `integrate(state, step, now)
    -> alive | None` advances one live particle by one step; returning False frees its slot."""

    birth: object
    spawn: object
    integrate: object = None


@dataclass(frozen=True)
class ParticleSample:
    id: int
    born_us: int
    age_us: int
    lifetime_us: int
    progress: float
    position: tuple
    velocity: tuple
    color: tuple


def _sample(native):
    return ParticleSample(int(native.id), int(native.born_us), int(native.age_us), int(native.lifetime_us),
                          native.progress, (native.position.x, native.position.y),
                          (native.velocity.x, native.velocity.y), rgba_tuple(native.color))


@dataclass(frozen=True)
class EmitterOptions:
    """Seeded births: `births_per_tick` every `period_us` from `start_us` (a zero period gives one batch), each
    living a seeded time between the lifetimes, from a random point of the `origin` range at a random `velocity`.
    Ranges are ((min x, min y), (max x, max y)). Color eases from `birth_color` to `end_color`."""

    seed: int = 0
    stream: int = 0
    start_us: int = 0
    period_us: int = 0
    emission_limit: int = 0
    births_per_tick: int = 1
    capacity: int = 16
    lifetime_min_us: int = 1_000_000
    lifetime_max_us: int = 1_000_000
    origin: tuple = ((0.0, 0.0), (0.0, 0.0))
    velocity: tuple = ((0.0, 0.0), (0.0, 0.0))
    acceleration: tuple = (0.0, 0.0)
    birth_color: tuple = (255, 255, 255, 255)
    end_color: tuple = (255, 255, 255, 0)
    color_easing: int = Easing.LINEAR
    rate: int = 0
    quantum: float = 0.0
    limit: float = 0.0
    # The most births_per_tick and capacity may be; zero is MAX_BATCH and MAX_CAPACITY (4096 each).
    max_births_per_tick: int = 0
    max_capacity: int = 0


class ParticleEmitter:
    """An owned emitter. Close it explicitly or use it as a context manager."""

    def __init__(self, options=EmitterOptions(), program=None, deposits=None):
        ensure_abi()
        self._call = Call()
        self._lock = RLock()
        self._keep = []
        native = ffi.new("ArgandParticleEmitterOptions *")
        native[0] = lib.argand_particle_emitter_options_default()
        for name in ("seed", "stream", "start_us", "period_us", "emission_limit", "births_per_tick", "capacity",
                     "lifetime_min_us", "lifetime_max_us", "color_easing", "max_births_per_tick", "max_capacity"):
            setattr(native, name, getattr(options, name))
        for name in ("origin", "velocity"):
            (x0, y0), (x1, y1) = getattr(options, name)
            setattr(native, name, {"min": {"x": x0, "y": y0}, "max": {"x": x1, "y": y1}})
        native.acceleration = {"x": options.acceleration[0], "y": options.acceleration[1]}
        native.birth_color, native.end_color = rgba(options.birth_color), rgba(options.end_color)
        native.stepping.rate, native.stepping.quantum, native.stepping.limit = (options.rate, options.quantum,
                                                                                options.limit)
        if deposits is not None:
            native.stepping.deposits = deposits._handle()
        self._deposits = deposits
        if deposits is not None:
            deposits._pin()
        if program is not None:
            hooks = Hooks(self._call, birth=program.birth, spawn=program.spawn, integrate=program.integrate)
            record = ffi.new("ArgandParticleProgram *", {"context": hooks.handle,
                                                     "birth": lib.argand_py_particle_birth,
                                                     "spawn": lib.argand_py_particle_spawn})
            if program.integrate is not None:
                record.integrate = lib.argand_py_particle_integrate
            self._keep.extend((hooks, record))
            native.program = record
        self._options = native
        out = ffi.new("ArgandParticleEmitter **")
        try:
            self._call._finish(lib.argand_particle_emitter_create(ffi.NULL, native, out))
        except BaseException:
            if deposits is not None:
                deposits._unpin()
            raise
        self._native = ffi.gc(out[0], lib.argand_particle_emitter_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand particle emitter is closed")
        return self._native

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)
                if self._deposits is not None:
                    self._deposits._unpin()

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def sample(self, now):
        """Live particles among the newest `capacity` scheduled births, in id order (analytic emitters)."""
        emitter = self._handle()
        count = ffi.new("size_t *")
        check(lib.argand_particle_emitter_sample(emitter, now, ffi.NULL, 0, count))
        samples = ffi.new("ArgandParticleSample[]", max(count[0], 1))
        check(lib.argand_particle_emitter_sample(emitter, now, samples, count[0], count))
        return [_sample(samples[i]) for i in range(count[0])]

    def particle(self, particle_id, now):
        """One particle's analytic sample, or None when it is unborn or expired."""
        alive = ffi.new("bool *")
        out = ffi.new("ArgandParticleSample *")
        check(lib.argand_particle_emitter_particle(self._handle(), particle_id, now, alive, out))
        return _sample(out) if alive[0] else None

    def deadline(self, now, *, motion=lib.ARGAND_MOTION_FULL, frame_interval_us=0):
        """The next admitted birth, expiry or full-motion sample, or None."""
        out = ffi.new("ArgandDeadline *")
        check(lib.argand_particle_emitter_deadline(self._handle(), now, motion, frame_interval_us, out))
        return int(out.at) if out.scheduled else None

    def advance(self, now):
        """Run a stepped emitter's steps due by `now` (time only moves forward)."""
        self._call._finish(lib.argand_particle_emitter_advance(self._handle(), now))

    def states(self):
        """Live particles of a stepped emitter in slot order."""
        emitter = self._handle()
        count = ffi.new("size_t *")
        check(lib.argand_particle_emitter_states(emitter, ffi.NULL, 0, count))
        states = ffi.new("ArgandParticleState[]", max(count[0], 1))
        check(lib.argand_particle_emitter_states(emitter, states, count[0], count))
        return [ParticleState._read(states[i]) for i in range(count[0])]

    @property
    def clock(self):
        """(step, next ordinal, next serial, exhausted) of a stepped emitter."""
        out = ffi.new("ArgandParticleClock *")
        check(lib.argand_particle_emitter_clock(self._handle(), out))
        return int(out.step), int(out.next_ordinal), int(out.next_serial), bool(out.exhausted)

    def remove(self, slot):
        check(lib.argand_particle_emitter_remove(self._handle(), slot))

    def reemit(self, slot, count, velocity=(0.0, 0.0, 0.0)):
        """Release `count` particles held by the stepping store's tile in `slot`."""
        self._call._finish(lib.argand_particle_emitter_reemit(self._handle(), slot, count, list(velocity)))
