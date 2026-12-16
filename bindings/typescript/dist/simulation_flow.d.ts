import type { Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
export interface FlowStage {
    readonly transitUs: bigint;
    readonly residenceUs: bigint;
}
export interface FlowInput {
    readonly beginUs: bigint;
    readonly endUs: bigint;
    readonly rate: number;
}
export interface Flow {
    readonly stages: readonly FlowStage[];
    readonly inputs: readonly FlowInput[];
}
export interface FlowPort {
    readonly volume: number;
    readonly rate: number;
}
export interface FlowSample {
    /** Inlet followed by successive outlets. */
    readonly ports: readonly FlowPort[];
    /** Transit and reservoir volume for each stage. */
    readonly retained: readonly number[];
}
export interface SprayOptions {
    readonly origin: Vec3;
    readonly velocity: Vec3;
    readonly velocitySpread: Vec3;
    readonly acceleration: Vec3;
    readonly lifetimeUs: bigint;
    readonly dropletVolume: number;
    readonly seed: bigint;
    readonly stream: bigint;
}
export interface SprayBatch {
    readonly options: SprayOptions;
    readonly birthUs: bigint;
    readonly firstId: bigint;
    readonly count: number;
    readonly emittedVolume: number;
    readonly remainingVolume: number;
}
export interface SpraySample {
    readonly id: bigint;
    readonly position: Vec3;
    readonly velocity: Vec3;
    readonly volume: number;
    readonly progress: number;
}
export interface FlowSimulation {
    sampleFlow(flow: Flow, timeUs: bigint): FlowSample;
    flowSectionPoint(dry: Vec3, depthDirection: Vec3, depth: number, weight: number): Vec3;
    emitSpray(options: SprayOptions, availableVolume: number, capacity: number, firstId: bigint, birthUs: bigint): SprayBatch;
    /** Return undefined before birth and at or after expiry. */
    sampleSpray(batch: SprayBatch, index: number, nowUs: bigint): SpraySample | undefined;
}
type Failure = (code: number) => Error;
export declare function timeSlot(arena: RawArena, timeUs: bigint): number;
export declare function sizeValue(value: number, failure: Failure): bigint;
export declare function sizeSlot(arena: RawArena, value: number, failure: Failure): number;
export declare function flowSimulation(raw: RawAPI, failure: Failure): FlowSimulation;
export {};
