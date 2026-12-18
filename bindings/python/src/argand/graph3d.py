"""3D graph layout: deterministic placement of a directed graph in world space.

`layout` places nodes with a packed (strongly connected groups share a rank, ranks follow the condensed graph,
components are packed side by side) or grid layout, layered, force or radial, in two or three dimensions. The same
data and options give the same bits on every platform; numeric kernels come from a `Math` (see `argand.numeric`).
World axes are those of `argand.spatial`: +y up, +z toward a camera at zero yaw. Node ids are nonzero and unique;
edges are directed and may form self loops, cycles and parallel edges. The mounted 3D graph scene is in the raw
layer.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._bridge import Call
from ._components import require
from ._values import vec3, vec3_tuple
from .numeric import Math
from .raw import ffi, lib

require("spatial")

MAX_NODES = int(lib.ARGAND_GRAPH_SPATIAL_MAX_NODES)
MAX_EDGES = int(lib.ARGAND_GRAPH_SPATIAL_MAX_EDGES)


class LayoutKind(IntEnum):
    PACKED = lib.ARGAND_GRAPH_SPATIAL_PACKED
    GRID = lib.ARGAND_GRAPH_SPATIAL_GRID


class LayoutMode(IntEnum):
    LAYERED = lib.ARGAND_GRAPH_SPATIAL_LAYERED
    FORCE = lib.ARGAND_GRAPH_SPATIAL_FORCE
    RADIAL = lib.ARGAND_GRAPH_SPATIAL_RADIAL


class LayoutAxis(IntEnum):
    """DOWN stacks ranks downward along y; ACROSS turns the finished packed layout a quarter turn so ranks run
    along +x (pinned nodes stay)."""

    DOWN = lib.ARGAND_GRAPH_SPATIAL_DOWN
    ACROSS = lib.ARGAND_GRAPH_SPATIAL_ACROSS


@dataclass(frozen=True)
class GraphNode:
    """A node. A pinned node stays at `position`; `width` and `height` are the world extent used for spacing
    (zero selects the layout's stock extent)."""

    id: int
    pinned: bool = False
    position: tuple = (0.0, 0.0, 0.0)
    width: float = 0.0
    height: float = 0.0


@dataclass(frozen=True)
class GraphEdge:
    """A directed edge; `weight` is the spring strength factor in [0.01, 100] (zero selects 1)."""

    source: int
    target: int
    weight: float = 0.0


@dataclass(frozen=True)
class PackedControls:
    """With `exact` false every zero field selects its stock value; with `exact` true every field is used as given.
    Ranges are checked either way."""

    seed: int = 0
    iterations: int = 0
    sweeps: int = 0
    node_gap: float = 0.0
    layer_gap: float = 0.0
    depth_gap: float = 0.0
    repulsion: float = 0.0
    spring: float = 0.0
    link_length: float = 0.0
    damping: float = 0.0
    time_step: float = 0.0
    collision: float = 0.0
    exact: bool = False


@dataclass(frozen=True)
class GridControls:
    spacing: float = 0.0
    pitch_x: float = 0.0
    pitch_y: float = 0.0
    stagger: float = 0.0
    origin: tuple = (0.0, 0.0, 0.0)
    iterations: int = 0
    seed: int = 0
    exact: bool = False


@dataclass(frozen=True)
class LayoutOptions:
    kind: int = LayoutKind.PACKED
    mode: int = LayoutMode.LAYERED
    axis: int = LayoutAxis.DOWN
    flat: bool = False
    packed: PackedControls = field(default_factory=PackedControls)
    grid: GridControls = field(default_factory=GridControls)
    math: Math | None = None
    max_nodes: int = 0  # The most nodes it takes; zero is MAX_NODES.
    max_edges: int = 0  # The most edges it takes; zero is MAX_EDGES.


@dataclass(frozen=True)
class Placement:
    """Where a node landed, its rank and component, and its strongly connected group (packed) or rank."""

    id: int
    position: tuple
    rank: int
    component: int
    group: int


@dataclass(frozen=True)
class LayoutSummary:
    ranks: int
    components: int
    groups: int
    cycle_nodes: int


def layout(nodes, edges=(), options=LayoutOptions()):
    """Place a graph. Returns (placements in input order, summary)."""
    if len(nodes) > (options.max_nodes or MAX_NODES) or len(edges) > (options.max_edges or MAX_EDGES):
        raise ValueError("graph exceeds the layout's node or edge limit")
    call, keep = Call(), []
    node_records = ffi.new("ArgandGraphSpatialNode[]", [
        {"id": n.id, "pinned": n.pinned, "position": vec3(n.position), "width": n.width, "height": n.height}
        for n in nodes]) if nodes else ffi.NULL
    edge_records = ffi.new("ArgandGraphSpatialEdge[]", [
        {"source": e.source, "target": e.target, "weight": e.weight} for e in edges]) if edges else ffi.NULL
    data = ffi.new("ArgandGraphSpatialData *", {"nodes": node_records, "node_count": len(nodes), "edges": edge_records,
                                            "edge_count": len(edges)})
    packed = {name: getattr(options.packed, name) for name in options.packed.__dataclass_fields__}
    grid = {name: getattr(options.grid, name) for name in options.grid.__dataclass_fields__ if name != "origin"}
    grid["origin"] = vec3(options.grid.origin)
    native = ffi.new("ArgandGraphSpatialLayoutOptions *", {
        "kind": options.kind, "mode": options.mode, "axis": options.axis, "flat": options.flat,
        "packed": packed, "grid": grid, "max_nodes": options.max_nodes, "max_edges": options.max_edges})
    if options.math is not None:
        native.math = options.math._native(call, keep)[0]
    placed = ffi.new("ArgandGraphSpatialPlacement[]", max(len(nodes), 1))
    summary = ffi.new("ArgandGraphSpatialSummary *")
    call._finish(lib.argand_graph_spatial_layout(ffi.NULL, data, native, placed, summary))
    return ([Placement(int(p.id), vec3_tuple(p.position), int(p.rank), int(p.component), int(p.group))
             for p in list(placed)[:len(nodes)]],
            LayoutSummary(int(summary.ranks), int(summary.components), int(summary.groups),
                          int(summary.cycle_nodes)))
