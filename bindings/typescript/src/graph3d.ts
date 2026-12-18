import type { Vec3 } from "./index.js";
import type { RawAPI } from "./raw.js";
import { mathPointer, type MathSource } from "./math.js";
import { pointerSlot, setNativeField } from "./native.js";
import { field, readVector, writeVector } from "./spatial.js";

/* Graphs placed in world space (<argand/graph_spatial.h>). */

export interface SpatialGraphNode {
  readonly id: bigint;
  /** A pinned node stays at its position. */
  readonly pinned?: boolean;
  readonly position?: Vec3;
  readonly width?: number;
  readonly height?: number;
}

export interface SpatialGraphEdge {
  readonly source: bigint;
  readonly target: bigint;
  readonly weight?: number;
}

/** Omitted members select the stock packed, layered layout with ranks stacked downward. */
export interface SpatialGraphLayoutOptions {
  readonly kind?: "packed" | "grid";
  readonly mode?: "layered" | "force" | "radial";
  readonly axis?: "down" | "across";
  /** Two dimensions: z stays zero. */
  readonly flat?: boolean;
  readonly seed?: number;
  readonly math?: MathSource;
  /** The most nodes and edges it takes; absent or zero: 512 and 4096. */
  readonly maxNodes?: number;
  readonly maxEdges?: number;
}

export interface SpatialGraphPlacement {
  readonly id: bigint;
  readonly position: Vec3;
  readonly rank: number;
  readonly component: number;
  readonly group: number;
}

export interface SpatialGraphLayout {
  readonly placements: readonly SpatialGraphPlacement[];
  readonly ranks: number;
  readonly components: number;
  readonly groups: number;
  readonly cycleNodes: number;
}

export interface SpatialGraphs {
  /** Deterministic: the same graph and options give the same bits on every host. */
  layoutGraph3D(nodes: readonly SpatialGraphNode[], edges: readonly SpatialGraphEdge[],
    options?: SpatialGraphLayoutOptions): SpatialGraphLayout;
}

type Failure = (code: number) => Error;

function choice(names: readonly string[], value: string | undefined, failure: Failure): number {
  if (value === undefined) return 0;
  const index = names.indexOf(value);
  if (index < 0) throw failure(1);
  return index;
}

export function spatialGraphs(raw: RawAPI, failure: Failure): SpatialGraphs {
  return Object.freeze({
    layoutGraph3D(nodes: readonly SpatialGraphNode[], edges: readonly SpatialGraphEdge[], options: SpatialGraphLayoutOptions = {}) {
      if (!raw.signature("argand_graph_spatial_layout")) throw failure(7);
      return raw.withArena(arena => {
        const nodeType = "ArgandGraphSpatialNode", edgeType = "ArgandGraphSpatialEdge";
        const nodeSize = arena.api.size(nodeType), edgeSize = arena.api.size(edgeType);
        const nodeBase = nodes.length ? arena.allocate(nodeSize * nodes.length) : 0;
        nodes.forEach((node, index) => {
          const at = nodeBase + index * nodeSize;
          setNativeField(arena, at, nodeType, "id", node.id);
          setNativeField(arena, at, nodeType, "pinned", node.pinned ? 1 : 0);
          if (node.position) writeVector(arena, field(arena, at, nodeType, "position"), node.position);
          arena.setFloat64(field(arena, at, nodeType, "width"), node.width ?? 0);
          arena.setFloat64(field(arena, at, nodeType, "height"), node.height ?? 0);
        });
        const edgeBase = edges.length ? arena.allocate(edgeSize * edges.length) : 0;
        edges.forEach((edge, index) => {
          const at = edgeBase + index * edgeSize;
          setNativeField(arena, at, edgeType, "source", edge.source);
          setNativeField(arena, at, edgeType, "target", edge.target);
          arena.setFloat64(field(arena, at, edgeType, "weight"), edge.weight ?? 0);
        });
        const dataType = "ArgandGraphSpatialData", data = arena.value(dataType);
        setNativeField(arena, data, dataType, "nodes", nodeBase);
        setNativeField(arena, data, dataType, "node_count", nodes.length);
        setNativeField(arena, data, dataType, "edges", edgeBase);
        setNativeField(arena, data, dataType, "edge_count", edges.length);
        const type = "ArgandGraphSpatialLayoutOptions", settings = arena.value(type);
        setNativeField(arena, settings, type, "kind", choice(["packed", "grid"], options.kind, failure));
        setNativeField(arena, settings, type, "mode", choice(["layered", "force", "radial"], options.mode, failure));
        setNativeField(arena, settings, type, "axis", choice(["down", "across"], options.axis, failure));
        setNativeField(arena, settings, type, "flat", options.flat ? 1 : 0);
        setNativeField(arena, settings, type, "max_nodes", options.maxNodes ?? 0);
        setNativeField(arena, settings, type, "max_edges", options.maxEdges ?? 0);
        if (options.seed !== undefined) {
          setNativeField(arena, field(arena, settings, type, "packed"), "ArgandGraphSpatialPacked", "seed", options.seed);
          setNativeField(arena, field(arena, settings, type, "grid"), "ArgandGraphSpatialGrid", "seed", options.seed);
        }
        if (options.math) {
          const math = arena.pointer(mathPointer(arena, options.math, failure));
          arena.write(field(arena, settings, type, "math"), arena.read(math, arena.api.size("ArgandMath")));
        }
        const placementType = "ArgandGraphSpatialPlacement", placementSize = arena.api.size(placementType);
        const out = nodes.length ? arena.allocate(placementSize * nodes.length) : 0;
        const summaryType = "ArgandGraphSpatialSummary", summary = arena.value(summaryType);
        arena.result("argand_graph_spatial_layout", pointerSlot(arena, 0), pointerSlot(arena, data), pointerSlot(arena, settings),
          pointerSlot(arena, out), pointerSlot(arena, summary));
        const count = (at: number, kind: string, name: string) => Number(arena.unsigned(field(arena, at, kind, name), 4));
        return {
          placements: nodes.map((_, index) => {
            const at = out + index * placementSize;
            return { id: arena.unsigned(field(arena, at, placementType, "id"), 8),
              position: readVector(arena, field(arena, at, placementType, "position")),
              rank: count(at, placementType, "rank"), component: count(at, placementType, "component"),
              group: count(at, placementType, "group") };
          }),
          ranks: count(summary, summaryType, "ranks"), components: count(summary, summaryType, "components"),
          groups: count(summary, summaryType, "groups"), cycleNodes: count(summary, summaryType, "cycle_nodes"),
        };
      });
    },
  });
}
