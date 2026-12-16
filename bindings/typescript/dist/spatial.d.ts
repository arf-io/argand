import type { Repeat, Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
export type SpatialTriangle = readonly [Vec3, Vec3, Vec3];
type LinearRow = readonly [number, number, number];
export interface SpatialTransform {
    /** Row-major linear matrix applied to column vectors. */
    readonly linear: readonly [LinearRow, LinearRow, LinearRow];
    readonly translation: Vec3;
}
export interface SpatialTransformOptions {
    readonly translation: Vec3;
    readonly pivot: Vec3;
    readonly scale: Vec3;
    readonly rotationAxis: Vec3;
    readonly rotationRadians: number;
}
export interface SpatialPathOptions {
    readonly points: readonly Vec3[];
    readonly closed?: boolean;
    readonly boundary?: typeof Repeat[keyof typeof Repeat];
}
export interface SpatialPathSample {
    readonly position: Vec3;
    readonly tangent: Vec3;
    readonly distance: number;
    readonly length: number;
}
/** An owned immutable path. It copies the input points. */
export interface SpatialPath {
    length(): number;
    sample(distance: number): SpatialPathSample;
    close(): void;
}
export interface SpatialCamera {
    readonly position: Vec3;
    readonly right: Vec3;
    readonly up: Vec3;
    readonly backward: Vec3;
    /** How far the basis may be from orthonormal; zero or omission selects 64 machine epsilons. */
    readonly tolerance?: number;
}
export interface SpatialProjection {
    readonly kind: "perspective" | "orthographic";
    /** Slopes at depth one in perspective, distances in orthographic view. */
    readonly halfWidth: number;
    readonly halfHeight: number;
    readonly nearDepth: number;
    readonly farDepth: number;
}
/** Coordinates increase right and up on the normalized rectangle [-1, 1]. */
export interface SpatialScreen {
    readonly x: number;
    readonly y: number;
}
export interface SpatialProjected {
    readonly screen: SpatialScreen;
    readonly depth: number;
}
export interface SpatialClipVertex {
    readonly view: Vec3;
    readonly weights: Vec3;
    readonly projected: SpatialProjected;
}
export interface SpatialClippedSegment {
    readonly first: SpatialClipVertex;
    readonly last: SpatialClipVertex;
}
export interface SpatialPickTriangle {
    readonly view: SpatialTriangle;
    readonly objectId: bigint;
    readonly primitiveId: bigint;
}
export interface SpatialHit {
    readonly objectId: bigint;
    readonly primitiveId: bigint;
    readonly triangleIndex: number;
    readonly view: Vec3;
    readonly weights: Vec3;
    readonly depth: number;
}
export interface SpatialSurfaceMotion {
    readonly pivot: Vec3;
    readonly linearVelocity: Vec3;
    readonly angularVelocity: Vec3;
}
export interface SpatialSurfaceSample {
    readonly position: Vec3;
    readonly velocity: Vec3;
}
export interface SpatialSweepTriangle {
    readonly initial: SpatialTriangle;
    readonly displacement: Vec3;
    readonly objectId: bigint;
    readonly primitiveId: bigint;
}
export interface SpatialContact {
    readonly objectId: bigint;
    readonly primitiveId: bigint;
    readonly triangleIndex: number;
    readonly fraction: number;
    readonly position: Vec3;
    readonly weights: Vec3;
    readonly normal: Vec3;
}
export interface SpatialGeometry {
    add(left: Vec3, right: Vec3): Vec3;
    subtract(left: Vec3, right: Vec3): Vec3;
    scale(vector: Vec3, factor: number): Vec3;
    dot(left: Vec3, right: Vec3): number;
    cross(left: Vec3, right: Vec3): Vec3;
    length(vector: Vec3): number;
    normalize(vector: Vec3): Vec3;
    identityTransform(): SpatialTransform;
    defaultTransformOptions(): SpatialTransformOptions;
    /** Apply scale, rotate about the pivot, then translate. */
    createTransform(options: SpatialTransformOptions): SpatialTransform;
    /** Apply inner first and outer second. */
    compose(outer: SpatialTransform, inner: SpatialTransform): SpatialTransform;
    inverse(transform: SpatialTransform): SpatialTransform;
    transformPoint(transform: SpatialTransform, point: Vec3): Vec3;
    transformDirection(transform: SpatialTransform, direction: Vec3): Vec3;
    createPath(options: SpatialPathOptions): SpatialPath;
    lookAt(position: Vec3, target: Vec3, upHint: Vec3): SpatialCamera;
    orbit(target: Vec3, radius: number, azimuth: number, elevation: number): SpatialCamera;
    fly(camera: SpatialCamera, localTranslation: Vec3, yaw: number, pitch: number, roll: number): SpatialCamera;
    toView(camera: SpatialCamera, worldPoint: Vec3): Vec3;
    project(projection: SpatialProjection, view: Vec3): SpatialProjected | undefined;
    unproject(projection: SpatialProjection, screen: SpatialScreen, depth: number): Vec3;
    clipSegment(projection: SpatialProjection, first: Vec3, last: Vec3): SpatialClippedSegment | undefined;
    clipTriangle(projection: SpatialProjection, view: SpatialTriangle): readonly SpatialClipVertex[];
    pick(projection: SpatialProjection, screen: SpatialScreen, triangles: readonly SpatialPickTriangle[]): SpatialHit | undefined;
    /** Map world placement at time zero to a signed elapsed time in seconds. */
    surfacePose(motion: SpatialSurfaceMotion, seconds: number): SpatialTransform;
    sampleSurface(motion: SpatialSurfaceMotion, seconds: number, initial: Vec3): SpatialSurfaceSample;
    /** Find the first contact in the closed interval, with input order on exact ties. */
    sweepPoint(first: Vec3, last: Vec3, triangles: readonly SpatialSweepTriangle[]): SpatialContact | undefined;
}
type Failure = (code: number) => Error;
export declare function field(arena: RawArena, address: number, type: string, name: string): number;
export declare function readUInt(arena: RawArena, address: number, type: string, name: string): bigint;
export declare function writeUInt(arena: RawArena, address: number, type: string, name: string, value: bigint): void;
export declare function pointer(arena: RawArena, target: number): number;
export declare function readDouble(arena: RawArena, address: number, type: string, name: string): number;
export declare function double(arena: RawArena, value: number): number;
export declare function writeVector(arena: RawArena, address: number, vector: Vec3): void;
export declare function readVector(arena: RawArena, address: number): Vec3;
export declare function vector(arena: RawArena, value: Vec3): number;
export declare function checkedCount(count: number, stride: number, failure: Failure): number;
export declare function readTransform(arena: RawArena, address: number): SpatialTransform;
export declare function transformPointer(arena: RawArena, transform: SpatialTransform, failure: Failure): number;
export declare function cameraPointer(arena: RawArena, camera: SpatialCamera): number;
export declare function writeProjection(arena: RawArena, address: number, projection: SpatialProjection, failure: Failure): void;
export declare function writeTriangle(arena: RawArena, address: number, points: SpatialTriangle, failure: Failure): void;
export declare function uint64(value: bigint): bigint;
export declare function spatialGeometry(raw: RawAPI, failure: Failure): SpatialGeometry;
export {};
