import { sizeSlot, sizeValue, timeSlot } from "./simulation_flow.js";
import { checkedCount, double, field, pointer, readDouble, readTransform, readVector, vector, writeTriangle, writeUInt, writeVector } from "./spatial.js";
const bodyType = "ArgandFloatingBody";
const immersionType = "ArgandHullImmersion";
const bodyVectors = {
    position: "position", rotationAxis: "rotation_axis", principalInertia: "principal_inertia",
    linearVelocity: "linear_velocity", angularVelocity: "angular_velocity",
};
function bodyPointer(arena, body) {
    const input = arena.value(bodyType);
    for (const key of Object.keys(bodyVectors)) {
        writeVector(arena, field(arena, input, bodyType, bodyVectors[key]), body[key]);
    }
    arena.setFloat64(field(arena, input, bodyType, "rotation_radians"), body.rotationRadians);
    arena.setFloat64(field(arena, input, bodyType, "mass"), body.mass);
    return pointer(arena, input);
}
function readBody(arena, address) {
    const vec = (key) => readVector(arena, field(arena, address, bodyType, bodyVectors[key]));
    return { position: vec("position"), rotationAxis: vec("rotationAxis"), principalInertia: vec("principalInertia"),
        linearVelocity: vec("linearVelocity"), angularVelocity: vec("angularVelocity"),
        rotationRadians: readDouble(arena, address, bodyType, "rotation_radians"), mass: readDouble(arena, address, bodyType, "mass") };
}
function immersionPointer(arena, immersion) {
    const type = immersionType, address = arena.value(type);
    arena.setFloat64(field(arena, address, type, "full_volume"), immersion.fullVolume);
    arena.setFloat64(field(arena, address, type, "displaced_volume"), immersion.displacedVolume);
    writeVector(arena, field(arena, address, type, "center"), immersion.center);
    writeVector(arena, field(arena, address, type, "center_offset"), immersion.centerOffset);
    return pointer(arena, address);
}
function readImmersion(arena, address) {
    const type = immersionType;
    return { fullVolume: readDouble(arena, address, type, "full_volume"),
        displacedVolume: readDouble(arena, address, type, "displaced_volume"),
        center: readVector(arena, field(arena, address, type, "center")),
        centerOffset: readVector(arena, field(arena, address, type, "center_offset")) };
}
function readDrag(arena, address) {
    const type = "ArgandDragResult";
    return { firstVelocity: readVector(arena, field(arena, address, type, "first_velocity")),
        secondVelocity: readVector(arena, field(arena, address, type, "second_velocity")),
        impulseOnSecond: readVector(arena, field(arena, address, type, "impulse_on_second")),
        dissipatedEnergy: readDouble(arena, address, type, "dissipated_energy") };
}
function hullPointer(arena, geometry, failure) {
    const type = "ArgandHullGeometry", input = arena.value(type);
    const { vertices, triangles } = geometry;
    const vertexStride = arena.api.size("ArgandVec3"), triangleType = "ArgandHullTriangle", triangleStride = arena.api.size(triangleType);
    const vertexCount = checkedCount(vertices.length, vertexStride, failure);
    const triangleCount = checkedCount(triangles.length, triangleStride, failure);
    if (vertexCount > Number(arena.api.constant("ARGAND_HULL_MAX_VERTICES")) ||
        triangleCount > Number(arena.api.constant("ARGAND_HULL_MAX_TRIANGLES")))
        throw failure(2);
    const points = vertexCount ? arena.allocate(vertexCount * vertexStride) : 0;
    const faces = triangleCount ? arena.allocate(triangleCount * triangleStride) : 0;
    for (let i = 0; i < vertexCount; i++)
        writeVector(arena, points + i * vertexStride, vertices[i]);
    const indexSize = arena.api.size("uint32_t");
    for (let i = 0; i < triangleCount; i++) {
        const triangle = triangles[i], start = field(arena, faces + i * triangleStride, triangleType, "indices");
        if (triangle.length !== 3)
            throw failure(1);
        for (let j = 0; j < 3; j++)
            arena.setUnsigned(start + j * indexSize, indexSize, sizeValue(triangle[j], failure));
    }
    arena.setPointer(field(arena, input, type, "vertices"), points);
    arena.setPointer(field(arena, input, type, "triangles"), faces);
    writeUInt(arena, input, type, "vertex_count", BigInt(vertexCount));
    writeUInt(arena, input, type, "triangle_count", BigInt(triangleCount));
    return pointer(arena, input);
}
function waterArguments(arena, triangles, failure) {
    const type = "ArgandWaterTriangle", stride = arena.api.size(type);
    const count = checkedCount(triangles.length, stride, failure);
    if (count > Number(arena.api.constant("ARGAND_WATER_MAX_TRIANGLES")))
        throw failure(2);
    const input = count ? arena.allocate(count * stride) : 0;
    for (let i = 0; i < count; i++) {
        writeTriangle(arena, field(arena, input + i * stride, type, "vertices"), triangles[i], failure);
    }
    return [pointer(arena, input), sizeSlot(arena, count, failure)];
}
function ownHull(raw, failure, initial) {
    let handle = initial;
    function immersion(name, body, input) {
        if (!handle)
            throw failure(5);
        return raw.withArena(arena => {
            const placement = bodyPointer(arena, body), water = input(arena), out = arena.value(immersionType);
            // A caller accessor may have closed the hull while the inputs were copied.
            if (!handle)
                throw failure(5);
            arena.result(name, pointer(arena, handle), placement, ...water, pointer(arena, out));
            return readImmersion(arena, out);
        });
    }
    return Object.freeze({
        immersePlane: (body, plane) => immersion("argand_hull_immerse_plane", body, arena => {
            const type = "ArgandWaterPlane", input = arena.value(type);
            writeVector(arena, field(arena, input, type, "point"), plane.point);
            writeVector(arena, field(arena, input, type, "normal"), plane.normal);
            return [pointer(arena, input)];
        }),
        immerseWater: (body, triangles) => immersion("argand_hull_immerse_water", body, arena => waterArguments(arena, triangles, failure)),
        close() {
            if (!handle)
                return;
            raw.withArena(arena => arena.call("argand_hull_destroy", pointer(arena, handle)));
            handle = 0;
        },
    });
}
export function bodySimulation(raw, failure) {
    return {
        createHull: geometry => raw.withArena(arena => {
            const out = arena.value("pointer");
            arena.result("argand_hull_create", pointer(arena, 0), hullPointer(arena, geometry, failure), pointer(arena, out));
            return ownHull(raw, failure, arena.pointer(out));
        }),
        floatingBodyTransform: body => raw.withArena(arena => {
            const out = arena.value("ArgandSpatialTransform");
            arena.result("argand_floating_body_transform", bodyPointer(arena, body), pointer(arena, out));
            return readTransform(arena, out);
        }),
        stepFloatingBody: (body, load, elapsedUs) => raw.withArena(arena => {
            const type = "ArgandBodyLoad", input = arena.value(type), out = arena.value(bodyType);
            writeVector(arena, field(arena, input, type, "force"), load.force);
            writeVector(arena, field(arena, input, type, "torque"), load.torque);
            arena.result("argand_floating_body_step", bodyPointer(arena, body), pointer(arena, input), timeSlot(arena, elapsedUs), pointer(arena, out));
            return readBody(arena, out);
        }),
        hullBuoyancy: (immersion, body, density, gravity) => raw.withArena(arena => {
            const type = "ArgandBuoyancy", out = arena.value(type);
            arena.result("argand_hull_buoyancy", immersionPointer(arena, immersion), bodyPointer(arena, body), double(arena, density), double(arena, gravity), pointer(arena, out));
            const vec = (name) => readVector(arena, field(arena, out, type, name));
            return { lift: vec("lift"), weight: vec("weight"), force: vec("force"), torque: vec("torque") };
        }),
        exchangeLinearDrag: (stores, conductance, elapsedUs) => raw.withArena(arena => {
            const type = "ArgandLinearPair", storeType = "ArgandLinearStore", input = arena.value(type), out = arena.value("ArgandDragResult");
            for (const key of ["first", "second"]) {
                const at = field(arena, input, type, key), store = stores[key];
                arena.setFloat64(field(arena, at, storeType, "mass"), store.mass);
                writeVector(arena, field(arena, at, storeType, "velocity"), store.velocity);
            }
            arena.result("argand_linear_drag_exchange", pointer(arena, input), double(arena, conductance), timeSlot(arena, elapsedUs), pointer(arena, out));
            return readDrag(arena, out);
        }),
        exchangeAngularDrag: (stores, conductance, elapsedUs) => raw.withArena(arena => {
            const type = "ArgandAngularPair", storeType = "ArgandAngularStore", input = arena.value(type), out = arena.value("ArgandDragResult");
            for (const key of ["first", "second"]) {
                const at = field(arena, input, type, key), store = stores[key];
                writeVector(arena, field(arena, at, storeType, "inertia"), store.inertia);
                writeVector(arena, field(arena, at, storeType, "velocity"), store.velocity);
            }
            arena.result("argand_angular_drag_exchange", pointer(arena, input), vector(arena, conductance), timeSlot(arena, elapsedUs), pointer(arena, out));
            return readDrag(arena, out);
        }),
    };
}
