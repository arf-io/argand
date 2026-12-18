import type { CallbackFailure, Color, CompositeOptions, OffscreenFrame, PaintAddress, PlotOptions, Point, SampleOptions, Size, Utf8, Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type SpatialCamera, type SpatialProjection, type SpatialTransform } from "./spatial.js";
export interface SpatialVertex {
    readonly position: Vec3;
    readonly uv: Point;
}
export interface SpatialFace {
    readonly indices: readonly [number, number, number];
    readonly primitiveId: bigint;
}
export interface SpatialMeshData {
    readonly vertices: readonly SpatialVertex[];
    readonly faces: readonly SpatialFace[];
    /** One per vertex; a fragment multiplies the tint by its interpolated vertex colors. */
    readonly vertexColors?: readonly Color[];
    /** One per face. */
    readonly faceColors?: readonly Color[];
}
export interface SpatialObjOptions {
    /** Reject nonplanar and self-crossing polygons instead of cutting them. */
    readonly strictPolygons?: boolean;
    /** The longest number or index, in bytes; zero or absent: 128. */
    readonly maxNumberBytes?: number;
    /** The most corners of one face; zero or absent: 256. */
    readonly maxFaceVertices?: number;
}
/** Depth-tested segments: consecutive pairs, or one connected strip. */
export interface SpatialLines {
    readonly points: readonly Vec3[];
    /** One per point; omit to use color. */
    readonly colors?: readonly Color[];
    readonly color?: Color;
    readonly strip?: boolean;
    /** View units toward the camera. */
    readonly depthBias?: number;
    readonly transform?: SpatialTransform;
    readonly objectId?: bigint;
    readonly owner?: bigint;
}
/** Depth-tested discs; radius in samples and worldRadius in world units add. */
export interface SpatialPoints {
    readonly points: readonly Vec3[];
    readonly colors?: readonly Color[];
    readonly color?: Color;
    readonly radius?: number;
    readonly worldRadius?: number;
    readonly depthBias?: number;
    readonly transform?: SpatialTransform;
    readonly objectId?: bigint;
    readonly owner?: bigint;
}
/** Flat lighting; a zero direction leaves colors unlit. */
export interface SpatialLight {
    readonly direction: Vec3;
    readonly ambient?: number;
    /** The direction is relative to the camera and follows it. */
    readonly viewSpace?: boolean;
}
export interface SpatialFragment {
    readonly kind: "triangle" | "line" | "point";
    readonly objectId: bigint;
    readonly primitiveId: bigint;
    readonly sample: Point;
    readonly depth: number;
    readonly view: Vec3;
    readonly normal: Vec3;
    readonly weights: Vec3;
    readonly uv: Point;
    /** Tint, mesh colors, texture and light applied. */
    readonly color: Color;
}
/** Replace a fragment's color before it is layered; alpha zero discards it. Return nothing to keep it. */
export type SpatialShade = (fragment: SpatialFragment) => Color | undefined | void;
export interface SpatialMesh {
    /** Copy the indexed triangles and vertices. */
    data(): SpatialMeshData;
    close(): void;
}
export interface SpatialTexture {
    readonly pixels: readonly Color[];
    readonly size: Size;
    /** Row stride in pixels. Zero or omission means tightly packed. */
    readonly stride?: number;
    readonly filter?: "nearest" | "bilinear";
    readonly horizontal?: PaintAddress;
    readonly vertical?: PaintAddress;
}
export interface SpatialMeshInstance {
    readonly mesh: SpatialMesh;
    readonly transform?: SpatialTransform;
    readonly objectId: bigint;
    readonly owner: bigint;
    readonly tint: Color;
    readonly texture?: SpatialTexture;
}
export interface SpatialRasterOptions {
    readonly projection: SpatialProjection;
    /** Omit the camera when transformed positions are already in view space. */
    readonly camera?: SpatialCamera;
    readonly samples: Size;
    readonly background: Color;
    readonly sampleLimit?: number;
    readonly triangleLimit?: number;
    readonly lines?: readonly SpatialLines[];
    readonly points?: readonly SpatialPoints[];
    readonly light?: SpatialLight;
    /** Translucent fragments kept per sample, 1 to 16; zero selects 4. */
    readonly layers?: number;
    readonly composite?: CompositeOptions;
    readonly shade?: SpatialShade;
}
export interface SpatialRasterSample {
    readonly color: Color;
    readonly owner: bigint;
    readonly covered: boolean;
    readonly objectId: bigint;
    readonly primitiveId: bigint;
    readonly depth: number;
    readonly uv: Point;
}
export interface SpatialCellHit {
    readonly samplePosition: Point;
    readonly sample: SpatialRasterSample;
}
export type SpatialSampling = NonNullable<PlotOptions["sampling"]>;
/** A sampling mode, or a mode with the rule that averages the samples behind each cell. */
export type SpatialCellSampling = SpatialSampling | SampleOptions;
export interface SpatialRaster {
    readonly size: Size;
    readonly cellSize: Size;
    sample(position: Point): SpatialRasterSample;
    cellHit(cell: Point): SpatialCellHit | undefined;
    /** Produce a new frame whose cells remain valid after the raster is closed. */
    frame(mode: SpatialCellSampling): OffscreenFrame;
    close(): void;
}
export interface SpatialMeshes {
    createMesh(data: SpatialMeshData): SpatialMesh;
    decodeOBJ(source: Utf8, options?: SpatialObjOptions): SpatialMesh;
    rasterize(options: SpatialRasterOptions, instances: readonly SpatialMeshInstance[]): SpatialRaster;
}
type Failure = (code: number) => Error;
type FrameFactory = (handle: number) => OffscreenFrame;
/** What the mesh bindings borrow from the typed layer. */
export interface MeshHost {
    composite(arena: RawArena, options: CompositeOptions | undefined): number;
    callError(native: Error | null, failures: CallbackFailure[]): Error;
}
/** Write ArgandSpatialLines or ArgandSpatialPoints records into arena; returns the array address. */
export declare function geometryArray(arena: RawArena, kind: "lines" | "points", items: readonly (SpatialLines | SpatialPoints)[], failure: Failure): number;
export declare function writeLight(arena: RawArena, address: number, light: SpatialLight): void;
export declare function writeSampleOptions(arena: RawArena, address: number, sampling: SpatialCellSampling, failure: Failure): void;
/** Register a fragment shade; failures are collected for the caller. */
export declare function spatialShade(raw: RawAPI, shade: SpatialShade, report: (failure: CallbackFailure) => void, name?: string): import("./raw.js").RawCallbacks;
export declare function spatialMeshBindings(raw: RawAPI, failure: Failure, createFrame: FrameFactory, host: MeshHost): {
    methods: SpatialMeshes;
    /** Keep a mesh's native object alive while a mount borrows it. */
    retainMesh(mesh: SpatialMesh): {
        address: number;
        release(): void;
    };
    paint(raster: SpatialRaster, context: number, origin: Point, mode: SpatialCellSampling, borrow: () => void): void;
};
export {};
