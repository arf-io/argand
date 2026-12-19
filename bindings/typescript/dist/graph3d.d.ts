import type { Vec3 } from "./index.js";
import type { RawAPI } from "./raw.js";
import { type MathSource } from "./math.js";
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
    layoutGraph3D(nodes: readonly SpatialGraphNode[], edges: readonly SpatialGraphEdge[], options?: SpatialGraphLayoutOptions): SpatialGraphLayout;
}
type Failure = (code: number) => Error;
export declare function spatialGraphs(raw: RawAPI, failure: Failure): SpatialGraphs;
export {};
