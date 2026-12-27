import type { Vec3 } from "./index.js";
import type { RawAPI } from "./raw.js";
import { type SpatialTransform, type SpatialTriangle } from "./spatial.js";
export interface FloatingBody {
    readonly position: Vec3;
    readonly rotationAxis: Vec3;
    readonly rotationRadians: number;
    readonly mass: number;
    readonly principalInertia: Vec3;
    readonly linearVelocity: Vec3;
    readonly angularVelocity: Vec3;
}
export interface BodyLoad {
    readonly force: Vec3;
    readonly torque: Vec3;
}
export interface LinearStore {
    readonly mass: number;
    readonly velocity: Vec3;
}
export interface AngularStore {
    readonly inertia: Vec3;
    readonly velocity: Vec3;
}
export interface LinearPair {
    readonly first: LinearStore;
    readonly second: LinearStore;
}
export interface AngularPair {
    readonly first: AngularStore;
    readonly second: AngularStore;
}
export interface DragResult {
    readonly firstVelocity: Vec3;
    readonly secondVelocity: Vec3;
    readonly impulseOnSecond: Vec3;
    readonly dissipatedEnergy: number;
}
export type HullTriangle = readonly [number, number, number];
export interface HullGeometry {
    readonly vertices: readonly Vec3[];
    readonly triangles: readonly HullTriangle[];
    /** The most of each, past which is OUT_OF_RANGE; zero or absent: the stock 128 and 252. */
    readonly maxVertices?: number;
    readonly maxTriangles?: number;
}
export interface WaterPlane {
    readonly point: Vec3;
    readonly normal: Vec3;
}
export type WaterTriangle = SpatialTriangle;
export interface HullImmersion {
    readonly fullVolume: number;
    readonly displacedVolume: number;
    readonly center: Vec3;
    readonly centerOffset: Vec3;
}
export interface Buoyancy {
    readonly lift: Vec3;
    readonly weight: Vec3;
    readonly force: Vec3;
    readonly torque: Vec3;
}
/** An owned convex boundary in body space. */
export interface Hull {
    immersePlane(body: FloatingBody, plane: WaterPlane): HullImmersion;
    immerseWater(body: FloatingBody, triangles: readonly WaterTriangle[]): HullImmersion;
    close(): void;
}
export interface BodySimulation {
    createHull(geometry: HullGeometry): Hull;
    floatingBodyTransform(body: FloatingBody): SpatialTransform;
    stepFloatingBody(body: FloatingBody, load: BodyLoad, elapsedUs: bigint): FloatingBody;
    hullBuoyancy(immersion: HullImmersion, body: FloatingBody, density: number, gravity: number): Buoyancy;
    exchangeLinearDrag(stores: LinearPair, conductance: number, elapsedUs: bigint): DragResult;
    exchangeAngularDrag(stores: AngularPair, conductance: Vec3, elapsedUs: bigint): DragResult;
}
type Failure = (code: number) => Error;
export declare function bodySimulation(raw: RawAPI, failure: Failure): BodySimulation;
export {};
