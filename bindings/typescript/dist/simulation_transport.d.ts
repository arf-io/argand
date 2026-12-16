import type { RawAPI } from "./raw.js";
export interface TransportCell {
    readonly water: number;
    readonly foam: number;
    readonly energy: number;
}
export interface TransportCellOptions {
    readonly waterCapacity: number;
    readonly foamCapacity: number;
    readonly substrateHeatCapacity: number;
    readonly inletRate?: number;
    readonly inletTemperature?: number;
    readonly foamGeneration?: number;
    readonly foamDecay?: number;
    readonly evaporation?: number;
    readonly latentHeat?: number;
    readonly ambientTemperature?: number;
    readonly ambientConductance?: number;
    readonly power?: number;
}
export interface TransportEdge {
    readonly source: number;
    readonly destination: number | "drain";
    readonly waterRate?: number;
    readonly foamRate?: number;
    readonly conductance?: number;
}
export interface TransportOptions {
    readonly cells: readonly TransportCellOptions[];
    readonly edges: readonly TransportEdge[];
    readonly waterHeatCapacity: number;
}
export interface TransportBudget {
    readonly waterInlet: number;
    readonly waterDrained: number;
    readonly waterSpilled: number;
    readonly waterEvaporated: number;
    readonly foamGenerated: number;
    readonly foamDrained: number;
    readonly foamSpilled: number;
    readonly foamDecayed: number;
    readonly heatInlet: number;
    readonly heatDrained: number;
    readonly heatSpilled: number;
    readonly heatEvaporated: number;
    readonly heatLatent: number;
    readonly heatApplied: number;
    readonly heatAmbient: number;
}
export interface TransportStep {
    readonly cells: readonly TransportCell[];
    readonly budget: TransportBudget;
}
export interface SurfaceTransportSimulation {
    /** Return owned cells and the external budget for a single explicit interval. */
    stepSurfaceTransport(options: TransportOptions, cells: readonly TransportCell[], elapsedUs: bigint): TransportStep;
}
type Failure = (code: number) => Error;
export declare function surfaceTransportSimulation(raw: RawAPI, failure: Failure): SurfaceTransportSimulation;
export {};
