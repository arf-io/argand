import type { Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { pointerSlot, setNativeField } from "./native.js";
import { field, readVector, writeVector, type SpatialCamera } from "./spatial.js";

/* Deterministic math (<argand/numeric.h>) and camera poses
 * (<argand/camera_rig.h>). */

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
  cameraPoseBasis(pose: CameraPose, math?: MathSource): { readonly right: Vec3; readonly up: Vec3; readonly forward: Vec3 };
  cameraPoseToSpatial(pose: CameraPose, math?: MathSource): SpatialCamera;
  /** Recover yaw, pitch and roll from right and forward; a vertical forward keeps the previous yaw. */
  cameraPoseOrient(previous: CameraPose, right: Vec3, forward: Vec3, math?: MathSource): CameraPose;
  wrapDegrees(degrees: number): number;
  /** The camera pose elapsedUs into a flight plan. */
  flightPose(plan: FlightPlan, elapsedUs: bigint, math?: MathSource): CameraPose;
  /** The scripted duration; zero for cruise and orbit plans. */
  flightDuration(plan: FlightPlan): bigint;
}

const stepKinds = ["cruise", "turn", "climb", "dive", "roll", "orbit"] as const;
const planKinds = ["steps", "cruise", "orbit"] as const;
const orbitLaws = ["stable", "escape", "falling"] as const;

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
  readonly heading?: { readonly yaw: number; readonly pitch: number };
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

function choiceOf(names: readonly string[], value: string, failure: Failure): number {
  const index = names.indexOf(value);
  if (index < 0) throw failure(1);
  return index;
}

/** An ArgandFlightPlan record with its steps in arena, which must outlive every native read of the plan. */
export function writeFlightPlan(arena: RawArena, plan: FlightPlan, failure: Failure): number {
  const type = "ArgandFlightPlan", out = arena.value(type), stepType = "ArgandFlightStep";
  const steps = plan.steps ?? [], size = arena.api.size(stepType);
  const base = steps.length ? arena.allocate(size * steps.length) : 0;
  steps.forEach((step, index) => {
    const record = base + index * size;
    setNativeField(arena, record, stepType, "kind", choiceOf(stepKinds, step.kind, failure));
    setNativeField(arena, record, stepType, "duration_us", step.durationUs);
    for (const [key, name] of [["speed", "speed"], ["degrees", "degrees"], ["bank", "bank"], ["radius", "radius"],
      ["approachRate", "approach_rate"], ["aimRate", "aim_rate"], ["growth", "growth"], ["bob", "bob"], ["yaw", "yaw"],
      ["pitch", "pitch"], ["roll", "roll"]] as const) {
      arena.setFloat64(field(arena, record, stepType, name), step[key] ?? 0);
    }
    setNativeField(arena, record, stepType, "coordinated", step.coordinated ? 1 : 0);
    if (step.target) writeVector(arena, field(arena, record, stepType, "target"), step.target);
  });
  setNativeField(arena, out, type, "kind", choiceOf(planKinds, plan.kind, failure));
  if (plan.origin) arena.write(field(arena, out, type, "origin"), arena.read(posePointer(arena, plan.origin), arena.api.size("ArgandCameraPose")));
  setNativeField(arena, out, type, "steps", base);
  setNativeField(arena, out, type, "step_count", steps.length);
  setNativeField(arena, out, type, "profile", plan.eased ? 1 : 0);
  setNativeField(arena, out, type, "easing", plan.easing ?? 0);
  setNativeField(arena, out, type, "quadrature", plan.quadrature ?? 0);
  const real = (name: string, value: number | undefined) => arena.setFloat64(field(arena, out, type, name), value ?? 0);
  real("pitch_min", plan.pitchMin);
  real("pitch_max", plan.pitchMax);
  real("cruise_speed", plan.cruiseSpeed);
  if (plan.heading) {
    setNativeField(arena, out, type, "heading", 1);
    real("heading_yaw", plan.heading.yaw);
    real("heading_pitch", plan.heading.pitch);
  }
  if (plan.orbit) {
    const orbit = field(arena, out, type, "orbit"), orbitType = "ArgandFlightOrbit";
    setNativeField(arena, orbit, orbitType, "law", choiceOf(orbitLaws, plan.orbit.law ?? "stable", failure));
    if (plan.orbit.target) writeVector(arena, field(arena, orbit, orbitType, "target"), plan.orbit.target);
    for (const [key, name] of [["periodSeconds", "period_seconds"], ["radialRate", "radial_rate"], ["minRadius", "min_radius"],
      ["bank", "bank"], ["bankSeconds", "bank_seconds"]] as const) {
      arena.setFloat64(field(arena, orbit, orbitType, name), plan.orbit[key] ?? 0);
    }
  }
  if (plan.targetOffset) writeVector(arena, field(arena, out, type, "target_offset"), plan.targetOffset);
  if (plan.look) writeVector(arena, field(arena, out, type, "look"), plan.look);
  real("look_pitch_min", plan.lookPitchMin);
  real("look_pitch_max", plan.lookPitchMax);
  setNativeField(arena, out, type, "repeat", plan.repeat ? 1 : 0);
  return out;
}

export function readPose(arena: RawArena, pose: number): CameraPose {
  const type = "ArgandCameraPose";
  return { position: readVector(arena, field(arena, pose, type, "position")), yaw: arena.float64(field(arena, pose, type, "yaw")),
    pitch: arena.float64(field(arena, pose, type, "pitch")), roll: arena.float64(field(arena, pose, type, "roll")) };
}

export function mathPointer(arena: RawArena, math: MathSource | undefined, failure: Failure): number {
  if (!math) return pointerSlot(arena, 0);
  const source = ["stock", "table", "bundled"].indexOf(math.source ?? "stock");
  if (source < 0) throw failure(1);
  const out = arena.value("ArgandMath");
  setNativeField(arena, out, "ArgandMath", "source", source);
  return pointerSlot(arena, out);
}

function real(arena: RawArena, value: number): number {
  const out = arena.value("double");
  arena.setFloat64(out, value);
  return out;
}

export function deterministicMath(raw: RawAPI, failure: Failure): DeterministicMath {
  const unary = (name: string) => (x: number) => raw.withArena(arena => arena.float64(arena.call(name, real(arena, x))));
  const binary = (name: string) => (x: number, y: number) =>
    raw.withArena(arena => arena.float64(arena.call(name, real(arena, x), real(arena, y))));
  const degrees = (name: string) => (value: number, math?: MathSource) =>
    raw.withArena(arena => arena.float64(arena.call(name, mathPointer(arena, math ?? { source: "stock" }, failure),
      real(arena, value))));
  return Object.freeze({
    hash32: (value: number) => raw.withArena(arena => {
      const input = arena.value("uint32_t");
      if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) throw new RangeError("Expected an unsigned 32-bit integer");
      arena.setUnsigned(input, 4, BigInt(value));
      return Number(arena.unsigned(arena.call("argand_hash32", input), 4));
    }),
    tableSin: unary("argand_table_sin"), tableCos: unary("argand_table_cos"), seriesSin: unary("argand_series_sin"),
    seriesCos: unary("argand_series_cos"), seriesExpNegative: unary("argand_series_exp_negative"),
    seriesPow: binary("argand_series_pow"), seriesPowUnit: binary("argand_series_pow_unit"), newtonSqrt: unary("argand_newton_sqrt"),
    sin: unary("argand_sin"), cos: unary("argand_cos"), tan: unary("argand_tan"), atan: unary("argand_atan"), atan2: binary("argand_atan2"),
    exp: unary("argand_exp"), expm1: unary("argand_expm1"), log: unary("argand_log"), log1p: unary("argand_log1p"), pow: binary("argand_pow"),
    cbrt: unary("argand_cbrt"), hypot: binary("argand_hypot"),
    sinDegrees: degrees("argand_math_sin"), cosDegrees: degrees("argand_math_cos"),
  });
}

export function posePointer(arena: RawArena, pose: CameraPose): number {
  const type = "ArgandCameraPose", out = arena.value(type);
  writeVector(arena, field(arena, out, type, "position"), pose.position);
  for (const angle of ["yaw", "pitch", "roll"] as const) arena.setFloat64(field(arena, out, type, angle), pose[angle]);
  return out;
}

export function cameraPoses(raw: RawAPI, failure: Failure): CameraPoses {
  const spatial = () => {
    if (!raw.signature("argand_camera_pose_to_spatial")) throw failure(7);
  };
  return Object.freeze({
    cameraPoseBasis: (pose: CameraPose, math?: MathSource) => raw.withArena(arena => {
      spatial();
      const right = arena.value("ArgandVec3"), up = arena.value("ArgandVec3"), forward = arena.value("ArgandVec3");
      arena.result("argand_camera_pose_basis", pointerSlot(arena, posePointer(arena, pose)), mathPointer(arena, math, failure),
        pointerSlot(arena, right), pointerSlot(arena, up), pointerSlot(arena, forward));
      return { right: readVector(arena, right), up: readVector(arena, up), forward: readVector(arena, forward) };
    }),
    cameraPoseToSpatial: (pose: CameraPose, math?: MathSource) => raw.withArena(arena => {
      spatial();
      const type = "ArgandSpatialCamera", out = arena.value(type);
      arena.result("argand_camera_pose_to_spatial", pointerSlot(arena, posePointer(arena, pose)), mathPointer(arena, math, failure),
        pointerSlot(arena, out));
      const camera = { position: readVector(arena, field(arena, out, type, "position")),
        right: readVector(arena, field(arena, out, type, "right")), up: readVector(arena, field(arena, out, type, "up")),
        backward: readVector(arena, field(arena, out, type, "backward")) };
      const tolerance = arena.float64(field(arena, out, type, "tolerance"));
      return tolerance ? { ...camera, tolerance } : camera;
    }),
    cameraPoseOrient: (previous: CameraPose, right: Vec3, forward: Vec3, math?: MathSource) => raw.withArena(arena => {
      spatial();
      const type = "ArgandCameraPose", pose = posePointer(arena, previous);
      const vector = (value: Vec3) => {
        const out = arena.value("ArgandVec3");
        writeVector(arena, out, value);
        return out;
      };
      arena.result("argand_camera_pose_orient", pointerSlot(arena, pose), vector(right), vector(forward), mathPointer(arena, math, failure));
      return { position: readVector(arena, field(arena, pose, type, "position")), yaw: arena.float64(field(arena, pose, type, "yaw")),
        pitch: arena.float64(field(arena, pose, type, "pitch")), roll: arena.float64(field(arena, pose, type, "roll")) };
    }),
    wrapDegrees: (degrees: number) => raw.withArena(arena => {
      spatial();
      return arena.float64(arena.call("argand_camera_wrap_degrees", real(arena, degrees)));
    }),
    flightPose: (plan: FlightPlan, elapsedUs: bigint, math?: MathSource) => raw.withArena(arena => {
      spatial();
      const out = arena.value("ArgandCameraPose"), elapsed = arena.value("uint64_t");
      arena.setUnsigned(elapsed, 8, elapsedUs);
      arena.result("argand_flight_pose", pointerSlot(arena, writeFlightPlan(arena, plan, failure)), elapsed,
        mathPointer(arena, math, failure), pointerSlot(arena, out));
      return readPose(arena, out);
    }),
    flightDuration: (plan: FlightPlan) => raw.withArena(arena => {
      spatial();
      const out = arena.value("uint64_t");
      arena.result("argand_flight_duration", pointerSlot(arena, writeFlightPlan(arena, plan, failure)), pointerSlot(arena, out));
      return arena.unsigned(out, 8);
    }),
  });
}
