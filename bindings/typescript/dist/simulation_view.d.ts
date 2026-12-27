import type { Color, Vec3 } from "./index.js";
import type { RawArena } from "./raw.js";
import { glyphStyles } from "./native.js";
export interface SimCamera {
    readonly position?: Vec3;
    readonly yaw?: number;
    readonly pitch?: number;
    readonly roll?: number;
    readonly fov?: number;
    readonly span?: number;
    readonly orthographic?: boolean;
}
export interface SimTriangle {
    readonly vertices: readonly [Vec3, Vec3, Vec3];
    readonly color: Color;
    readonly alpha?: number;
    /** Zero is plain mesh: drawn, never collided. */
    readonly surface?: number;
}
/**
 * The simulation's data, camelCase for the C member names of
 * ArgandSimulationOptions (triangles, surfaces, thickness, flows, sinks, bodies,
 * emitters, floor, camera, stepsPerSecond, ...). Arrays carry their own
 * counts; enumerations take their number or the C constant's name.
 * Callback members (painters, programs, math hooks) are not accepted here.
 */
export interface SimulationOptions {
    readonly background?: Color;
    readonly sampling?: typeof glyphStyles[number];
    readonly meshSampling?: typeof glyphStyles[number];
    readonly camera?: SimCamera;
    readonly triangles?: readonly SimTriangle[];
    readonly stepsPerSecond?: number;
    /** The most of each list and capacity, zero or absent for the stock value: maxTriangles, maxFlows, maxSinks,
     * maxChanges, maxColliders, maxParticles, maxWaves, maxDeposits, maxBodies, maxRates,
     * maxHullVertices, maxHullTriangles. Past one is OUT_OF_RANGE. */
    readonly limits?: {
        readonly [limit: string]: number;
    };
    readonly [member: string]: unknown;
}
export interface SimulationViewOptions {
    readonly simulation: SimulationOptions;
    readonly preferred?: {
        readonly columns: number;
        readonly rows: number;
    };
}
/** Write value, an object with camelCase members, into the record of type at address. */
export declare function writeRecord(arena: RawArena, type: string, address: number, value: Readonly<Record<string, unknown>>): void;
