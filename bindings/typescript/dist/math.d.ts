import type { Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type SpatialCamera } from "./spatial.js";
/** Where a component's trigonometry comes from. Stock is each component's own; bundled is libm-free. */
export interface MathSource {
    readonly source?: "stock" | "table" | "bundled";
}
/** The bundled, platform-independent functions; every call is the same bits on every host. */
export interface DeterministicMath {
    hash32(value: number): number;
    /** A sine table by whole and fractional degrees. */
    tableSin(degrees: number): number;
    tableCos(degrees: number): number;
    seriesSin(radians: number): number;
    seriesCos(radians: number): number;
    seriesExpNegative(x: number): number;
    seriesPow(x: number, power: number): number;
    seriesPowUnit(x: number, power: number): number;
    newtonSqrt(x: number): number;
    sin(x: number): number;
    cos(x: number): number;
    tan(x: number): number;
    atan(x: number): number;
    atan2(y: number, x: number): number;
    exp(x: number): number;
    expm1(x: number): number;
    log(x: number): number;
    log1p(x: number): number;
    pow(x: number, y: number): number;
    cbrt(x: number): number;
    hypot(x: number, y: number): number;
    /** Sine and cosine of degrees through a math source. */
    sinDegrees(degrees: number, math?: MathSource): number;
    cosDegrees(degrees: number, math?: MathSource): number;
}
/** An Euler camera pose in degrees; zero looks down -Z with +Y up from the origin. */
export interface CameraPose {
    readonly position: Vec3;
    readonly yaw: number;
    readonly pitch: number;
    readonly roll: number;
}
export interface CameraPoses {
    cameraPoseBasis(pose: CameraPose, math?: MathSource): {
        readonly right: Vec3;
        readonly up: Vec3;
        readonly forward: Vec3;
    };
    cameraPoseToSpatial(pose: CameraPose, math?: MathSource): SpatialCamera;
    /** Recover yaw, pitch and roll from right and forward; a vertical forward keeps the previous yaw. */
    cameraPoseOrient(previous: CameraPose, right: Vec3, forward: Vec3, math?: MathSource): CameraPose;
    wrapDegrees(degrees: number): number;
    /** The camera pose elapsedUs into a flight plan. */
    flightPose(plan: FlightPlan, elapsedUs: bigint, math?: MathSource): CameraPose;
    /** The scripted duration; zero for cruise and orbit plans. */
    flightDuration(plan: FlightPlan): bigint;
}
declare const stepKinds: readonly ["cruise", "turn", "climb", "dive", "roll", "orbit"];
declare const planKinds: readonly ["steps", "cruise", "orbit"];
declare const orbitLaws: readonly ["stable", "escape", "falling"];
/** One manoeuvre. degrees is the yaw change of a turn, the pitch change of a climb or dive, the roll of a roll
 * and the sweep of an orbit (zero: a full circle); a coordinated turn banks by bank degrees. yaw, pitch and roll
 * are further changes in degrees made at the same time as the kind's own (pitch positive climbs); on an orbit
 * step they turn the view away from the target. A step of no duration is a jump. */
export interface FlightStep {
    readonly kind: typeof stepKinds[number];
    readonly durationUs: bigint;
    readonly speed?: number;
    readonly degrees?: number;
    readonly bank?: number;
    readonly coordinated?: boolean;
    readonly target?: Vec3;
    readonly radius?: number;
    readonly approachRate?: number;
    readonly aimRate?: number;
    readonly growth?: number;
    readonly bob?: number;
    readonly yaw?: number;
    readonly pitch?: number;
    readonly roll?: number;
}
/** A camera path as a value: the pose follows from origin and the elapsed time. Steps run in order and the
 * last pose holds after them, or with repeat they play again from the pose reached; a cruise travels at
 * cruiseSpeed along the heading (the origin's unless heading is set); an orbit circles orbit.target from the
 * origin's position, looking at it. look is a head offset (yaw, pitch, roll as x, y, z). */
export interface FlightPlan {
    readonly kind: typeof planKinds[number];
    readonly origin?: CameraPose;
    readonly steps?: readonly FlightStep[];
    readonly eased?: boolean;
    readonly easing?: number;
    readonly quadrature?: number;
    readonly pitchMin?: number;
    readonly pitchMax?: number;
    readonly cruiseSpeed?: number;
    readonly heading?: {
        readonly yaw: number;
        readonly pitch: number;
    };
    readonly orbit?: {
        readonly law?: typeof orbitLaws[number];
        readonly target?: Vec3;
        readonly periodSeconds?: number;
        readonly radialRate?: number;
        readonly minRadius?: number;
        readonly bank?: number;
        readonly bankSeconds?: number;
    };
    readonly targetOffset?: Vec3;
    readonly look?: Vec3;
    readonly lookPitchMin?: number;
    readonly lookPitchMax?: number;
    readonly repeat?: boolean;
}
type Failure = (code: number) => Error;
/** An ArgandFlightPlan record with its steps in arena, which must outlive every native read of the plan. */
export declare function writeFlightPlan(arena: RawArena, plan: FlightPlan, failure: Failure): number;
export declare function readPose(arena: RawArena, pose: number): CameraPose;
export declare function mathPointer(arena: RawArena, math: MathSource | undefined, failure: Failure): number;
export declare function deterministicMath(raw: RawAPI, failure: Failure): DeterministicMath;
export declare function posePointer(arena: RawArena, pose: CameraPose): number;
export declare function cameraPoses(raw: RawAPI, failure: Failure): CameraPoses;
export {};
