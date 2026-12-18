"""The deposit store: matter that settled, on a floor, on surface triangles or in cells.

One store holds individual deposits and merged tiles. Each deposit belongs to a surface (0 to
`SURFACES - 1`, the caller's receiver) whose `DepositRules` decide what is kept: individual deposits up to
`max_individual`, then a merge into a tile of the same surface, group, kind, key and agreeing normal, else a new
tile while the surface holds fewer than `max_tiles`, else rejection. A nonzero `retention_us` removes an entry
that long after its clock and `fade_us` fades it over the last stretch. The particle state a deposit carries for
re-emission is not exposed here; read and write it through `argand.raw`.
"""

from dataclasses import dataclass
from enum import IntEnum
from threading import RLock

from ._base import check, ensure_abi
from ._values import rgba, rgba_tuple, vec3, vec3_tuple
from .raw import ffi, lib

SURFACES = int(lib.ARGAND_DEPOSIT_SURFACES)
MAX = int(lib.ARGAND_DEPOSIT_MAX)


class DepositOverflow(IntEnum):
    REJECT_NEW = lib.ARGAND_DEPOSIT_REJECT_NEW
    MERGE_TO_TILE = lib.ARGAND_DEPOSIT_MERGE_TO_TILE


class DepositTileColor(IntEnum):
    """FIRST keeps the opening shape's color; MASS_MEAN is the mass-weighted mean of the deposits' colors."""

    FIRST = lib.ARGAND_DEPOSIT_TILE_FIRST
    MASS_MEAN = lib.ARGAND_DEPOSIT_TILE_MASS_MEAN


class DepositOutcome(IntEnum):
    STORED = lib.ARGAND_DEPOSIT_STORED
    MERGED = lib.ARGAND_DEPOSIT_MERGED
    TILED = lib.ARGAND_DEPOSIT_TILED
    REJECTED = lib.ARGAND_DEPOSIT_REJECTED


@dataclass(frozen=True)
class DepositRules:
    """Zero rules keep nothing. `normal_agreement` is the dot product above which normals agree (zero selects
    0.999999; below -1 any normal merges)."""

    max_individual: int = 0
    max_tiles: int = 0
    overflow: int = DepositOverflow.REJECT_NEW
    retention_us: int = 0
    fade_us: int = 0
    normal_agreement: float = 0.0
    tile_color: int = DepositTileColor.FIRST

    def _record(self):
        return {name: getattr(self, name) for name in self.__dataclass_fields__}

    @classmethod
    def _read(cls, native):
        return cls(int(native.max_individual), int(native.max_tiles), DepositOverflow(native.overflow),
                   int(native.retention_us), int(native.fade_us), native.normal_agreement,
                   DepositTileColor(native.tile_color))


@dataclass(frozen=True)
class Deposit:
    """One deposit. `id`, `group`, `key`, `kind` and `user` are the caller's; tiles merge equal keys and kinds. Zero
    mass counts one. `at_us` is set by the store."""

    surface: int = 0
    id: int = 0
    group: int = 0
    key: tuple = (0, 0, 0, 0)
    kind: int = 0
    position: tuple = (0.0, 0.0, 0.0)
    normal: tuple = (0.0, 0.0, 0.0)
    size: float = 0.0
    angle: float = 0.0
    mass: float = 0.0
    color: tuple = (0, 0, 0, 0)
    user: int = 0
    at_us: int = 0

    def _record(self):
        return {"id": self.id, "surface": self.surface, "group": self.group, "key": list(self.key),
                "kind": self.kind, "position": vec3(self.position), "normal": vec3(self.normal),
                "size": self.size, "angle": self.angle, "mass": self.mass, "color": rgba(self.color),
                "user": self.user}

    @classmethod
    def _read(cls, native):
        return cls(int(native.surface), int(native.id), int(native.group), tuple(int(k) for k in native.key),
                   int(native.kind), vec3_tuple(native.position), vec3_tuple(native.normal), native.size,
                   native.angle, native.mass, rgba_tuple(native.color), int(native.user), int(native.at_us))


@dataclass(frozen=True)
class DepositShape:
    """What a newly opened tile looks like: three vertices are a triangle, four a quad."""

    vertices: tuple = ()
    color: tuple = (0, 0, 0, 0)
    user: int = 0

    def _record(self):
        padded = list(self.vertices) + [(0.0, 0.0, 0.0)] * (4 - len(self.vertices))
        return {"vertices": [vec3(v) for v in padded], "vertex_count": len(self.vertices),
                "color": rgba(self.color), "user": self.user}

    @classmethod
    def _read(cls, native):
        return cls(tuple(vec3_tuple(native.vertices[i]) for i in range(native.vertex_count)),
                   rgba_tuple(native.color), int(native.user))


@dataclass(frozen=True)
class DepositTile:
    surface: int
    group: int
    key: tuple
    kind: int
    normal: tuple
    shape: DepositShape
    count: int
    mass: float
    released: int
    opened_us: int
    at_us: int
    first: Deposit

    @classmethod
    def _read(cls, native):
        return cls(int(native.surface), int(native.group), tuple(int(k) for k in native.key), int(native.kind),
                   vec3_tuple(native.normal), DepositShape._read(native.shape), int(native.count), native.mass,
                   int(native.released), int(native.opened_us), int(native.at_us), Deposit._read(native.first))


def fade(rules, at_us, now):
    """The opacity of an entry whose clock reads `at_us`: 1 without retention or fade, else (retention - age) / fade
    clamped to 0..1, and 0 once retained time is over."""
    out = ffi.new("double *")
    check(lib.argand_deposits_fade(ffi.new("ArgandDepositRules *", rules._record()), at_us, now, out))
    return out[0]


class Deposits:
    """An owned store. Zero capacities select 512 deposits and 256 tiles, at most `max_capacity` each
    (zero: `MAX`)."""

    def __init__(self, capacity=0, tile_capacity=0, max_capacity=0):
        ensure_abi()
        options = ffi.new("ArgandDepositsOptions *", {"capacity": capacity, "tile_capacity": tile_capacity,
                                                      "max_capacity": max_capacity})
        out = ffi.new("ArgandDeposits **")
        check(lib.argand_deposits_create(ffi.NULL, options, out))
        self._native = ffi.gc(out[0], lib.argand_deposits_destroy)
        self._lock = RLock()
        self._pins = 0

    def _pin(self):
        with self._lock:
            self._pins += 1

    def _unpin(self):
        with self._lock:
            self._pins -= 1

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand deposit store is closed")
        return self._native

    @classmethod
    def _borrow(cls, native):
        """A read-only view of a store another object owns (a simulation's)."""
        store = cls.__new__(cls)
        store._native = native
        store._lock = RLock()
        store._borrowed = True
        return store

    def close(self):
        """Release the store; raises `RuntimeError` while an emitter steps into it."""
        with self._lock:
            if getattr(self, "_pins", 0):
                raise RuntimeError("the deposit store belongs to a particle emitter")
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL and not getattr(self, "_borrowed", False):
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    @property
    def capacity(self):
        """(deposit capacity, tile capacity)."""
        out = ffi.new("size_t[2]")
        check(lib.argand_deposits_capacity(self._handle(), out, out + 1))
        return int(out[0]), int(out[1])

    def set_rules(self, surface, rules):
        check(lib.argand_deposits_set_rules(self._handle(), surface, ffi.new("ArgandDepositRules *", rules._record())))

    def rules(self, surface):
        out = ffi.new("ArgandDepositRules *")
        check(lib.argand_deposits_rules(self._handle(), surface, out))
        return DepositRules._read(out)

    def add(self, deposit, now, shape=None):
        """Deposit at `now`; returns (outcome, slot). `shape` describes a tile this deposit opens."""
        outcome = ffi.new("ArgandDepositOutcome *")
        slot = ffi.new("size_t *")
        record = ffi.new("ArgandDeposit *", deposit._record())
        native_shape = ffi.new("ArgandDepositShape *", shape._record()) if shape is not None else ffi.NULL
        check(lib.argand_deposits_add(self._handle(), record, native_shape, now, outcome, slot))
        return DepositOutcome(outcome[0]), int(slot[0])

    def advance(self, now):
        """Remove the entries whose retention has run out by now."""
        check(lib.argand_deposits_advance(self._handle(), now))

    def count(self, surface):
        """(held deposits, tiles) of one surface."""
        out = ffi.new("size_t[2]")
        check(lib.argand_deposits_count(self._handle(), surface, out, out + 1))
        return int(out[0]), int(out[1])

    def get(self, slot):
        """The deposit in a slot, or None when it is empty."""
        used = ffi.new("bool *")
        out = ffi.new("ArgandDeposit *")
        check(lib.argand_deposits_get(self._handle(), slot, used, out))
        return Deposit._read(out) if used[0] else None

    def tile(self, slot):
        used = ffi.new("bool *")
        out = ffi.new("ArgandDepositTile *")
        check(lib.argand_deposits_tile(self._handle(), slot, used, out))
        return DepositTile._read(out) if used[0] else None

    def remove(self, slot):
        check(lib.argand_deposits_remove(self._handle(), slot))

    def take(self, tile_slot, count):
        """Take `count` deposits out of a tile; its count and mass shrink and the slot frees at zero."""
        check(lib.argand_deposits_take(self._handle(), tile_slot, count))

    def copy_to(self, other):
        """Copy every slot and rule into another store of equal capacities."""
        check(lib.argand_deposits_copy(self._handle(), other._handle()))
