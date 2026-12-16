import { pointerSlot, setNativeField } from "./native.js";
import { field, readVector, writeVector } from "./spatial.js";
const stepKinds = ["cruise", "turn", "climb", "dive", "roll", "orbit"];
const planKinds = ["steps", "cruise", "orbit"];
const orbitLaws = ["stable", "escape", "falling"];
function choiceOf(names, value, failure) {
    const index = names.indexOf(value);
    if (index < 0)
        throw failure(1);
    return index;
}
/** An ArgandFlightPlan record with its steps in arena, which must outlive every native read of the plan. */
export function writeFlightPlan(arena, plan, failure) {
    const type = "ArgandFlightPlan", out = arena.value(type), stepType = "ArgandFlightStep";
    const steps = plan.steps ?? [], size = arena.api.size(stepType);
    const base = steps.length ? arena.allocate(size * steps.length) : 0;
    steps.forEach((step, index) => {
        const record = base + index * size;
        setNativeField(arena, record, stepType, "kind", choiceOf(stepKinds, step.kind, failure));
        setNativeField(arena, record, stepType, "duration_us", step.durationUs);
        for (const [key, name] of [["speed", "speed"], ["degrees", "degrees"], ["bank", "bank"], ["radius", "radius"],
            ["approachRate", "approach_rate"], ["aimRate", "aim_rate"], ["growth", "growth"], ["bob", "bob"], ["yaw", "yaw"],
            ["pitch", "pitch"], ["roll", "roll"]]) {
            arena.setFloat64(field(arena, record, stepType, name), step[key] ?? 0);
        }
        setNativeField(arena, record, stepType, "coordinated", step.coordinated ? 1 : 0);
        if (step.target)
            writeVector(arena, field(arena, record, stepType, "target"), step.target);
    });
    setNativeField(arena, out, type, "kind", choiceOf(planKinds, plan.kind, failure));
    if (plan.origin)
        arena.write(field(arena, out, type, "origin"), arena.read(posePointer(arena, plan.origin), arena.api.size("ArgandCameraPose")));
    setNativeField(arena, out, type, "steps", base);
    setNativeField(arena, out, type, "step_count", steps.length);
    setNativeField(arena, out, type, "profile", plan.eased ? 1 : 0);
    setNativeField(arena, out, type, "easing", plan.easing ?? 0);
    setNativeField(arena, out, type, "quadrature", plan.quadrature ?? 0);
    const real = (name, value) => arena.setFloat64(field(arena, out, type, name), value ?? 0);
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
        if (plan.orbit.target)
            writeVector(arena, field(arena, orbit, orbitType, "target"), plan.orbit.target);
        for (const [key, name] of [["periodSeconds", "period_seconds"], ["radialRate", "radial_rate"], ["minRadius", "min_radius"],
            ["bank", "bank"], ["bankSeconds", "bank_seconds"]]) {
            arena.setFloat64(field(arena, orbit, orbitType, name), plan.orbit[key] ?? 0);
        }
    }
    if (plan.targetOffset)
        writeVector(arena, field(arena, out, type, "target_offset"), plan.targetOffset);
    if (plan.look)
        writeVector(arena, field(arena, out, type, "look"), plan.look);
    real("look_pitch_min", plan.lookPitchMin);
    real("look_pitch_max", plan.lookPitchMax);
    setNativeField(arena, out, type, "repeat", plan.repeat ? 1 : 0);
    return out;
}
export function readPose(arena, pose) {
    const type = "ArgandCameraPose";
    return { position: readVector(arena, field(arena, pose, type, "position")), yaw: arena.float64(field(arena, pose, type, "yaw")),
        pitch: arena.float64(field(arena, pose, type, "pitch")), roll: arena.float64(field(arena, pose, type, "roll")) };
}
export function mathPointer(arena, math, failure) {
    if (!math)
        return pointerSlot(arena, 0);
    const source = ["stock", "table", "bundled"].indexOf(math.source ?? "stock");
    if (source < 0)
        throw failure(1);
    const out = arena.value("ArgandMath");
    setNativeField(arena, out, "ArgandMath", "source", source);
    return pointerSlot(arena, out);
}
function real(arena, value) {
    const out = arena.value("double");
    arena.setFloat64(out, value);
    return out;
}
export function deterministicMath(raw, failure) {
    const unary = (name) => (x) => raw.withArena(arena => arena.float64(arena.call(name, real(arena, x))));
    const binary = (name) => (x, y) => raw.withArena(arena => arena.float64(arena.call(name, real(arena, x), real(arena, y))));
    const degrees = (name) => (value, math) => raw.withArena(arena => arena.float64(arena.call(name, mathPointer(arena, math ?? { source: "stock" }, failure), real(arena, value))));
    return Object.freeze({
        hash32: (value) => raw.withArena(arena => {
            const input = arena.value("uint32_t");
            if (!Number.isInteger(value) || value < 0 || value > 0xffffffff)
                throw new RangeError("Expected an unsigned 32-bit integer");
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
export function posePointer(arena, pose) {
    const type = "ArgandCameraPose", out = arena.value(type);
    writeVector(arena, field(arena, out, type, "position"), pose.position);
    for (const angle of ["yaw", "pitch", "roll"])
        arena.setFloat64(field(arena, out, type, angle), pose[angle]);
    return out;
}
export function cameraPoses(raw, failure) {
    const spatial = () => {
        if (!raw.signature("argand_camera_pose_to_spatial"))
            throw failure(7);
    };
    return Object.freeze({
        cameraPoseBasis: (pose, math) => raw.withArena(arena => {
            spatial();
            const right = arena.value("ArgandVec3"), up = arena.value("ArgandVec3"), forward = arena.value("ArgandVec3");
            arena.result("argand_camera_pose_basis", pointerSlot(arena, posePointer(arena, pose)), mathPointer(arena, math, failure), pointerSlot(arena, right), pointerSlot(arena, up), pointerSlot(arena, forward));
            return { right: readVector(arena, right), up: readVector(arena, up), forward: readVector(arena, forward) };
        }),
        cameraPoseToSpatial: (pose, math) => raw.withArena(arena => {
            spatial();
            const type = "ArgandSpatialCamera", out = arena.value(type);
            arena.result("argand_camera_pose_to_spatial", pointerSlot(arena, posePointer(arena, pose)), mathPointer(arena, math, failure), pointerSlot(arena, out));
            const camera = { position: readVector(arena, field(arena, out, type, "position")),
                right: readVector(arena, field(arena, out, type, "right")), up: readVector(arena, field(arena, out, type, "up")),
                backward: readVector(arena, field(arena, out, type, "backward")) };
            const tolerance = arena.float64(field(arena, out, type, "tolerance"));
            return tolerance ? { ...camera, tolerance } : camera;
        }),
        cameraPoseOrient: (previous, right, forward, math) => raw.withArena(arena => {
            spatial();
            const type = "ArgandCameraPose", pose = posePointer(arena, previous);
            const vector = (value) => {
                const out = arena.value("ArgandVec3");
                writeVector(arena, out, value);
                return out;
            };
            arena.result("argand_camera_pose_orient", pointerSlot(arena, pose), vector(right), vector(forward), mathPointer(arena, math, failure));
            return { position: readVector(arena, field(arena, pose, type, "position")), yaw: arena.float64(field(arena, pose, type, "yaw")),
                pitch: arena.float64(field(arena, pose, type, "pitch")), roll: arena.float64(field(arena, pose, type, "roll")) };
        }),
        wrapDegrees: (degrees) => raw.withArena(arena => {
            spatial();
            return arena.float64(arena.call("argand_camera_wrap_degrees", real(arena, degrees)));
        }),
        flightPose: (plan, elapsedUs, math) => raw.withArena(arena => {
            spatial();
            const out = arena.value("ArgandCameraPose"), elapsed = arena.value("uint64_t");
            arena.setUnsigned(elapsed, 8, elapsedUs);
            arena.result("argand_flight_pose", pointerSlot(arena, writeFlightPlan(arena, plan, failure)), elapsed, mathPointer(arena, math, failure), pointerSlot(arena, out));
            return readPose(arena, out);
        }),
        flightDuration: (plan) => raw.withArena(arena => {
            spatial();
            const out = arena.value("uint64_t");
            arena.result("argand_flight_duration", pointerSlot(arena, writeFlightPlan(arena, plan, failure)), pointerSlot(arena, out));
            return arena.unsigned(out, 8);
        }),
    });
}
