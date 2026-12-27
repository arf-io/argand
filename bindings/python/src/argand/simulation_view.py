"""The simulation view: a surface simulation scene as one stock component.

`SimulationOptions` holds the mesh, named surfaces (wetness, heat, foam, deposit rules), flows with stages and
rate histories, sinks, floating spheres, weather emitters, the floor and a camera as plain data; zero is stock
throughout and a default record is an inert, empty scene. `Tree.mount_simulation_view` makes it a leaf that steps
on the tree's clock (a fixed 120 steps a second unless set) and paints a layer raster of its cells: environment,
floor, mesh, bodies, particles, deposits and tiles. A node redefined by id keeps the running state of every
surface, flow, body and emitter whose id remains. `fill` is the escape hatch for what this record does not model
(water volumes, hulls, painters and particle programs): it receives the native `ArgandSimulationOptions` and a list
for keeping callback objects, user handles and borrowed arrays alive. It may set any field through `argand.raw`.

All geometry and colors are plain values: vectors are (x, y, z) tuples, colors (r, g, b, a) tuples.
"""

from dataclasses import dataclass, field

from ._base import check
from ._components import require
from ._values import rgba, vec3
from .canvas import GlyphStyle
from .deposit import Deposits, DepositRules
from .raw import ffi, lib

require("spatial", "simulation")

MAX_SURFACES = int(lib.ARGAND_SIM_MAX_SURFACES)
MAX_EMITTERS = int(lib.ARGAND_SIM_MAX_EMITTERS)
MAX_PARTICLES = int(lib.ARGAND_SIM_MAX_PARTICLES)
FLUTTER = int(lib.ARGAND_SIM_FLUTTER)
THERMAL = int(lib.ARGAND_SIM_THERMAL)


@dataclass(frozen=True)
class SimTriangle:
    """One mesh triangle. Surface zero is plain mesh: drawn, never collided."""

    vertices: tuple
    color: tuple = (255, 255, 255, 255)
    alpha: float = 1.0
    surface: int = 0

    def _record(self):
        return {"vertices": [vec3(v) for v in self.vertices], "color": rgba(self.color), "alpha": self.alpha,
                "surface": self.surface}


@dataclass(frozen=True)
class SimSurface:
    """A named surface, 1 to `MAX_SURFACES`. Hidden surfaces are not drawn and passive ones are not collided with;
    `restitution`, `friction` and `settle_speed` rule contacts, `deposits` the matter that settles on it and
    `reentrain_speed` the wind that lifts it again (zero: never). `foam` sources and decays foam per triangle,
    `water` keeps a water cell per triangle, and a nonzero `flow` makes its alpha follow that flow's stage."""

    id: int
    hidden: bool = False
    passive: bool = False
    wetness_gain: float = 0.0
    evaporation: float = 0.0
    heat_gain: float = 0.0
    cooling: float = 0.0
    darkening: float = 0.0
    heat_strength: float = 0.0
    heat_color: tuple = (0, 0, 0, 0)
    restitution: float = 0.0
    friction: float = 0.0
    settle_speed: float = 0.0
    reentrain_speed: float = 0.0
    deposits: DepositRules = field(default_factory=DepositRules)
    foam: bool = False
    foam_color: tuple = (0, 0, 0, 0)
    current: tuple = (0.0, 0.0)
    flow: int = 0
    flow_stage: int = 0
    reference_flux: float = 0.0

    def _record(self):
        return {"id": self.id, "hidden": self.hidden, "passive": self.passive,
                "response": {"wetness_gain": self.wetness_gain, "evaporation": self.evaporation,
                             "heat_gain": self.heat_gain, "cooling": self.cooling},
                "darkening": self.darkening, "heat_strength": self.heat_strength,
                "heat_color": rgba(self.heat_color), "restitution": self.restitution, "friction": self.friction,
                "settle_speed": self.settle_speed, "reentrain_speed": self.reentrain_speed,
                "deposits": self.deposits._record(), "foam": self.foam, "foam_color": rgba(self.foam_color),
                "current": {"x": self.current[0], "y": self.current[1]}, "flow": self.flow,
                "flow_stage": self.flow_stage, "reference_flux": self.reference_flux}


@dataclass(frozen=True)
class SimFlow:
    """A flow: `stages` are (transit_us, residence_us) pairs and `rates` are (at_us, rate) pairs, each holding
    until the next (ascending). `method` is the native `ARGAND_FLOW_*` enumerator."""

    id: int
    stages: tuple = ()
    rates: tuple = ()
    method: int = lib.ARGAND_FLOW_UNIFORMIZED
    series_terms: int = 0
    scaling_norm: float = 0.0

    def _record(self, keep):
        stages = ffi.new("ArgandFlowStage[]", [{"transit_us": a, "residence_us": b} for a, b in self.stages]) \
            if self.stages else ffi.NULL
        rates = ffi.new("ArgandSimRate[]", [{"at_us": a, "rate": r} for a, r in self.rates]) if self.rates else ffi.NULL
        keep.extend((stages, rates))
        return {"id": self.id, "stages": stages, "stage_count": len(self.stages), "rates": rates,
                "rate_count": len(self.rates), "method": self.method, "series_terms": self.series_terms,
                "scaling_norm": self.scaling_norm}


@dataclass(frozen=True)
class SimSink:
    """A sink takes `fraction` of a flow's last outlet onto a surface from `created_us`; stored water evaporates
    through a reservoir of `evaporation_us` (zero: none)."""

    surface: int
    flow: int
    fraction: float = 1.0
    capacity: float = 1.0
    evaporation_us: int = 0
    created_us: int = 0

    def _record(self):
        return {name: getattr(self, name) for name in self.__dataclass_fields__}


@dataclass(frozen=True)
class SimBody:
    """A floating sphere on a surface's water: `radius`, `mass`, `fluid_density`, `gravity` and `drag`."""

    id: int
    surface: int
    radius: float = 0.5
    mass: float = 1.0
    fluid_density: float = 0.0
    gravity: float = 0.0
    drag: float = 0.0
    position: tuple = (0.0, 0.0, 0.0)
    velocity: tuple = (0.0, 0.0, 0.0)
    color: tuple = (255, 255, 255, 255)
    hidden: bool = False

    def _record(self):
        return {"id": self.id, "surface": self.surface,
                "sphere": {"radius": self.radius, "mass": self.mass, "fluid_density": self.fluid_density,
                           "gravity": self.gravity, "drag": self.drag},
                "position": vec3(self.position), "velocity": vec3(self.velocity), "color": rgba(self.color),
                "hidden": self.hidden}


@dataclass(frozen=True)
class SimEmitter:
    """A weather emitter: a schedule (`count` births per cycle over `running_us`, or `rate` births a second), a
    spawn (life, size, shape, position, velocity), motion (gravity, drag, wind), contact with the `colliders`
    (surface ids) or the floor, an ending and a look. `shape`, `contact`, `ending` are the native `ARGAND_SIM_*`
    enumerators; `motion` is a mask of `FLUTTER` and `THERMAL`."""

    id: int
    seed: int = 0
    shape: int = lib.ARGAND_SIM_SHAPE_BOX
    count: int = 0
    cycles: int = 0
    rate: float = 0.0
    jitter: bool = False
    start_us: int = 0
    running_us: int = 0
    gap_us: int = 0
    life_min_us: int = 0
    life_max_us: int = 0
    position: tuple = (0.0, 0.0, 0.0)
    extent: tuple = (0.0, 0.0, 0.0)
    velocity: tuple = (0.0, 0.0, 0.0)
    spread: tuple = (0.0, 0.0, 0.0)
    gravity: tuple = (0.0, 0.0, 0.0)
    wind: tuple = (0.0, 0.0, 0.0)
    drag: float = 0.0
    size_min: float = 0.0
    size_max: float = 0.0
    motion: int = 0
    flutter_hz: float = 0.0
    flutter: float = 0.0
    collision: bool = False
    floor: bool = False
    wets: bool = False
    deposit: bool = False
    colliders: tuple = ()
    contact: int = lib.ARGAND_SIM_CONTACT_SETTLE
    ending: int = lib.ARGAND_SIM_ENDING_DRAIN
    tail_us: int = 0
    stop_us: int = 0
    alpha: float = 0.0
    trail_us: int = 0
    color: tuple = (255, 255, 255, 255)
    sampling: int = GlyphStyle.CELL

    def _record(self, keep):
        colliders = ffi.new("uint32_t[]", list(self.colliders)) if self.colliders else ffi.NULL
        keep.append(colliders)
        names = ("id", "seed", "shape", "count", "cycles", "rate", "jitter", "start_us", "running_us", "gap_us",
                 "life_min_us", "life_max_us", "drag", "size_min", "size_max", "motion", "flutter_hz", "flutter",
                 "collision", "floor", "wets", "deposit", "contact", "ending", "tail_us", "stop_us", "alpha",
                 "trail_us", "sampling")
        record = {name: getattr(self, name) for name in names}
        record.update({name: vec3(getattr(self, name)) for name in ("position", "extent", "velocity", "spread",
                                                                    "gravity", "wind")})
        record.update(color=rgba(self.color), colliders=colliders, collider_count=len(self.colliders))
        return record


@dataclass(frozen=True)
class SimFloor:
    """The floor plane: collides when enabled, drawn when visible; deposits on it are surface 0 and tile by
    `cell_size` cells (zero: 3)."""

    enabled: bool = False
    visible: bool = False
    height: float = 0.0
    restitution: float = 0.0
    friction: float = 0.0
    settle_speed: float = 0.0
    reentrain_speed: float = 0.0
    cell_size: float = 0.0
    alpha: float = 0.0
    evaporation: float = 0.0
    wetness_gain: float = 0.0
    deposits: DepositRules = field(default_factory=DepositRules)
    sampling: int = GlyphStyle.CELL
    line_color: tuple = (0, 0, 0, 0)
    matte_color: tuple = (0, 0, 0, 0)

    def _record(self):
        names = ("enabled", "visible", "height", "restitution", "friction", "settle_speed", "reentrain_speed",
                 "cell_size", "alpha", "evaporation", "wetness_gain", "sampling")
        record = {name: getattr(self, name) for name in names}
        record.update(deposits=self.deposits._record(), line_color=rgba(self.line_color),
                      matte_color=rgba(self.matte_color))
        return record


@dataclass(frozen=True)
class SimCamera:
    """Yaw, pitch, roll and fov in degrees (zero fov selects 60); orthographic with `span` world units across."""

    position: tuple = (0.0, 0.0, 0.0)
    yaw: float = 0.0
    pitch: float = 0.0
    roll: float = 0.0
    fov: float = 0.0
    span: float = 0.0
    orthographic: bool = False
    columns: int = 0
    rows: int = 0
    near_plane: float = 0.0
    far_plane: float = 0.0

    def _record(self):
        record = {name: getattr(self, name) for name in self.__dataclass_fields__ if name != "position"}
        record["position"] = vec3(self.position)
        return record


@dataclass(frozen=True)
class SimulationOptions:
    """Everything of a scene as data. `steps_per_second` and the capacities are fixed at creation."""

    background: tuple = (0, 0, 0, 255)
    sampling: int = GlyphStyle.CELL
    mesh_sampling: int = GlyphStyle.CELL
    camera: SimCamera = field(default_factory=SimCamera)
    floor: SimFloor = field(default_factory=SimFloor)
    triangles: tuple = ()
    surfaces: tuple = ()
    flows: tuple = ()
    sinks: tuple = ()
    bodies: tuple = ()
    emitters: tuple = ()
    steps_per_second: int = 0
    particle_capacity: int = 0
    deposit_capacity: int = 0
    tile_capacity: int = 0
    # The most of each list and capacity, zero for the stock value (ArgandSimLimits): max_triangles, max_flows,
    # max_sinks, max_changes, max_colliders, max_particles, max_waves, max_deposits,
    # max_bodies, max_rates, max_hull_vertices, max_hull_triangles.
    limits: dict = field(default_factory=dict)
    fill: object = None

    def _native(self, keep):
        native = ffi.new("ArgandSimulationOptions *")
        native.background = rgba(self.background)
        native.sampling, native.mesh_sampling = self.sampling, self.mesh_sampling
        native.camera = ffi.new("ArgandSimCamera *", self.camera._record())[0]
        native.floor = ffi.new("ArgandSimFloor *", self.floor._record())[0]

        def array(ctype, items):
            if not items:
                return ffi.NULL
            built = ffi.new(f"{ctype}[]", items)
            keep.append(built)
            return built

        native.triangles = array("ArgandSimTriangle", [t._record() for t in self.triangles])
        native.triangle_count = len(self.triangles)
        native.surfaces = array("ArgandSimSurface", [s._record() for s in self.surfaces])
        native.surface_count = len(self.surfaces)
        native.flows = array("ArgandSimFlow", [f._record(keep) for f in self.flows])
        native.flow_count = len(self.flows)
        native.sinks = array("ArgandSimSink", [s._record() for s in self.sinks])
        native.sink_count = len(self.sinks)
        native.bodies = array("ArgandSimBody", [b._record() for b in self.bodies])
        native.body_count = len(self.bodies)
        native.emitters = array("ArgandSimEmitter", [e._record(keep) for e in self.emitters])
        native.emitter_count = len(self.emitters)
        native.steps_per_second, native.particle_capacity = self.steps_per_second, self.particle_capacity
        native.deposit_capacity, native.tile_capacity = self.deposit_capacity, self.tile_capacity
        native.limits = ffi.new("ArgandSimLimits *", dict(self.limits))[0]
        if self.fill is not None:
            self.fill(native, keep)
        keep.append(native)
        return native


@dataclass(frozen=True)
class SimulationViewOptions:
    """The simulation and the cells it asks for on an unbounded axis (`preferred`)."""

    simulation: SimulationOptions = field(default_factory=SimulationOptions)
    preferred: tuple = (0, 0)

    def _native(self, keep):
        native = ffi.new("ArgandSimulationViewOptions *")
        native.simulation = self._simulation(keep)[0]
        native.preferred = {"columns": self.preferred[0], "rows": self.preferred[1]}
        return native

    def _simulation(self, keep):
        return self.simulation._native(keep)


def _callback_addresses(record):
    for name, field in ffi.typeof(record).fields:
        if field.type.kind == "function" or field.type == ffi.typeof("void *"):
            yield int(ffi.cast("uintptr_t", getattr(record, name)))
        elif field.type.kind == "struct":
            yield from _callback_addresses(getattr(record, name))


def _simulation_borrows(options):
    """Read the borrows that survive the native copy of each definition."""
    records = (options.math, options.wave_math, options.random, options.painters)
    return (
        tuple(address for record in records for address in _callback_addresses(record)),
        tuple(tuple(_callback_addresses(options.environment[i])) for i in range(options.environment_count)),
        tuple(tuple(_callback_addresses(options.emitters[i])) for i in range(options.emitter_count)),
    )


class SimulationViewMixin:
    """Tree methods for the simulation view."""

    def mount_simulation_view(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        with self._lock:
            keep = []
            native = options._native(keep)
            node = self._mount_stock(lib.argand_simulation_view_mount, parent, (enabled, focusable, hit_testable), native)
            self.retain(node, "simulation_view", _simulation_borrows(native.simulation), options, *keep)
            return node

    def set_simulation_view(self, node, options):
        """Redefine now, keeping the running state of every id that remains; all or nothing."""
        self._set_simulation_view(node, options, lib.argand_simulation_view_set)

    def set_simulation_view_at(self, node, options, at_us):
        """Redefine as the simulation would after running every step due by `at_us`."""
        self._set_simulation_view(node, options, lib.argand_simulation_view_set_at, at_us)

    def _set_simulation_view(self, node, options, operation, *when):
        with self._lock:
            keep = []
            native = options._native(keep)
            simulation = self._simulation(node)
            current = _simulation_borrows(lib.argand_simulation_options(simulation))
            slots = self._retained.get((node.slot, node.generation), {})
            pending = slots.get("simulation_view_pending")
            active = slots.get("simulation_view")
            # The native clock can advance when a callback fails. Observe the
            # installed callbacks before replacing the pending owners.
            if pending and pending[0] == current and (not active or active[0] != current):
                self.retain(node, "simulation_view", *pending)
                self.retain(node, "simulation_view_pending")
            if when:
                at = ffi.new("ArgandTimeUs *", when[0])[0]
                scheduled = at > self.simulation_clock(node)[1]
            else:
                scheduled = False
            result = self._call(operation, self._id(node), native, *when)
            if scheduled:
                if result == lib.ARGAND_RESULT_OK:
                    self.retain(node, "simulation_view_pending", _simulation_borrows(native.simulation), options, *keep)
            else:
                if when:
                    self.retain(node, "simulation_view_pending")
                installed = _simulation_borrows(lib.argand_simulation_options(simulation))
                if result == lib.ARGAND_RESULT_OK or installed != current:
                    self.retain(node, "simulation_view", installed, options, *keep)
            self._finish(result)

    def _simulation(self, node):
        out = ffi.new("ArgandSimulation **")
        check(lib.argand_simulation_view_get(self._handle(), self._id(node), out))
        return out[0]

    def simulation_clock(self, node):
        """(last step run, its time in microseconds)."""
        with self._lock:
            step, at = ffi.new("uint64_t *"), ffi.new("ArgandTimeUs *")
            check(lib.argand_simulation_clock(self._simulation(node), step, at))
            return int(step[0]), int(at[0])

    def simulation_particle_count(self, node):
        with self._lock:
            count = ffi.new("size_t *")
            check(lib.argand_simulation_particles(self._simulation(node), ffi.NULL, 0, count))
            return int(count[0])

    def simulation_deposits(self, node):
        """A view of the scene's deposit store, valid while the node lives; do not close it."""
        with self._lock:
            return Deposits._borrow(ffi.cast("ArgandDeposits *", lib.argand_simulation_deposits(self._simulation(node))))

    def simulation_triangle_count(self, node):
        with self._lock:
            count = ffi.new("size_t *")
            check(lib.argand_simulation_triangle_count(self._simulation(node), count))
            return int(count[0])

    def capture_simulation(self, node):
        """The whole running state (not the definition) as self-checking bytes."""
        with self._lock:
            simulation = self._simulation(node)
            size = ffi.new("size_t *")
            check(lib.argand_simulation_capture(simulation, ffi.NULL, 0, size))
            buffer = ffi.new("char[]", max(size[0], 1))
            check(lib.argand_simulation_capture(simulation, buffer, size[0], size))
            return bytes(ffi.buffer(buffer, size[0]))

    def restore_simulation(self, node, state):
        """Restore a capture into a simulation made from the same definition, wholesale or not at all."""
        with self._lock:
            check(lib.argand_simulation_restore(self._simulation(node), state, len(state)))
