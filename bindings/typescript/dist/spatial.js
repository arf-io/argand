export function field(arena, address, type, name) {
    return address + arena.api.field(type, name).offset;
}
export function readUInt(arena, address, type, name) {
    const { offset, size } = arena.api.field(type, name);
    return arena.unsigned(address + offset, size);
}
export function writeUInt(arena, address, type, name, value) {
    const { offset, size } = arena.api.field(type, name);
    arena.setUnsigned(address + offset, size, value);
}
export function pointer(arena, target) {
    const slot = arena.value("pointer");
    arena.setPointer(slot, target);
    return slot;
}
export function readDouble(arena, address, type, name) {
    return arena.float64(field(arena, address, type, name));
}
export function double(arena, value) {
    const slot = arena.value("double");
    arena.setFloat64(slot, value);
    return slot;
}
export function writeVector(arena, address, vector) {
    for (const axis of ["x", "y", "z"]) {
        arena.setFloat64(field(arena, address, "ArgandVec3", axis), vector[axis]);
    }
}
export function readVector(arena, address) {
    return { x: readDouble(arena, address, "ArgandVec3", "x"),
        y: readDouble(arena, address, "ArgandVec3", "y"), z: readDouble(arena, address, "ArgandVec3", "z") };
}
export function vector(arena, value) {
    const slot = arena.value("ArgandVec3");
    writeVector(arena, slot, value);
    return slot;
}
function writeVectors(arena, address, data, count) {
    const stride = arena.api.size("ArgandVec3");
    for (let i = 0; i < count; i++)
        writeVector(arena, address + i * stride, data[i]);
}
export function checkedCount(count, stride, failure) {
    if (!Number.isSafeInteger(count) || count < 0)
        throw failure(1);
    if (count > Math.floor(0xffffffff / stride))
        throw failure(2);
    return count;
}
export function readTransform(arena, address) {
    const type = "ArgandSpatialTransform";
    const matrix = field(arena, address, type, "linear"), stride = arena.api.size("double");
    const row = (i) => {
        const start = matrix + 3 * i * stride;
        return [arena.float64(start), arena.float64(start + stride), arena.float64(start + 2 * stride)];
    };
    return { linear: [row(0), row(1), row(2)], translation: readVector(arena, field(arena, address, type, "translation")) };
}
export function transformPointer(arena, transform, failure) {
    const type = "ArgandSpatialTransform", address = arena.value(type);
    const matrix = field(arena, address, type, "linear"), stride = arena.api.size("double");
    const linear = transform.linear;
    if (linear.length !== 3)
        throw failure(1);
    for (let i = 0; i < 3; i++) {
        const row = linear[i];
        if (row.length !== 3)
            throw failure(1);
        for (let j = 0; j < 3; j++)
            arena.setFloat64(matrix + (3 * i + j) * stride, row[j]);
    }
    writeVector(arena, field(arena, address, type, "translation"), transform.translation);
    return pointer(arena, address);
}
const transformOptionsType = "ArgandSpatialTransformOptions";
const transformOptionVectors = {
    translation: "translation", pivot: "pivot", scale: "scale", rotationAxis: "rotation_axis",
};
function transformOptions(arena, options) {
    const address = arena.value(transformOptionsType);
    for (const key of Object.keys(transformOptionVectors)) {
        writeVector(arena, field(arena, address, transformOptionsType, transformOptionVectors[key]), options[key]);
    }
    arena.setFloat64(field(arena, address, transformOptionsType, "rotation_radians"), options.rotationRadians);
    return pointer(arena, address);
}
const cameraType = "ArgandSpatialCamera";
function readCamera(arena, address) {
    return { position: readVector(arena, field(arena, address, cameraType, "position")),
        right: readVector(arena, field(arena, address, cameraType, "right")),
        up: readVector(arena, field(arena, address, cameraType, "up")),
        backward: readVector(arena, field(arena, address, cameraType, "backward")) };
}
export function cameraPointer(arena, camera) {
    const address = arena.value(cameraType);
    for (const key of ["position", "right", "up", "backward"]) {
        writeVector(arena, field(arena, address, cameraType, key), camera[key]);
    }
    if (camera.tolerance !== undefined)
        arena.setFloat64(field(arena, address, cameraType, "tolerance"), camera.tolerance);
    return pointer(arena, address);
}
export function writeProjection(arena, address, projection, failure) {
    const type = "ArgandSpatialProjection";
    const { kind, halfWidth, halfHeight, nearDepth, farDepth } = projection;
    if (kind !== "perspective" && kind !== "orthographic")
        throw failure(1);
    writeUInt(arena, address, type, "kind", kind === "perspective" ? 0n : 1n);
    arena.setFloat64(field(arena, address, type, "half_width"), halfWidth);
    arena.setFloat64(field(arena, address, type, "half_height"), halfHeight);
    arena.setFloat64(field(arena, address, type, "near_depth"), nearDepth);
    arena.setFloat64(field(arena, address, type, "far_depth"), farDepth);
}
function projectionPointer(arena, projection, failure) {
    const address = arena.value("ArgandSpatialProjection");
    writeProjection(arena, address, projection, failure);
    return pointer(arena, address);
}
function screenSlot(arena, screen) {
    const type = "ArgandSpatialScreen", slot = arena.value(type);
    arena.setFloat64(field(arena, slot, type, "x"), screen.x);
    arena.setFloat64(field(arena, slot, type, "y"), screen.y);
    return slot;
}
function readProjected(arena, address) {
    const type = "ArgandSpatialProjected";
    const screenType = "ArgandSpatialScreen", screen = field(arena, address, type, "screen");
    return { screen: { x: readDouble(arena, screen, screenType, "x"), y: readDouble(arena, screen, screenType, "y") },
        depth: readDouble(arena, address, type, "depth") };
}
function readClipVertex(arena, address) {
    const type = "ArgandSpatialClipVertex";
    return { view: readVector(arena, field(arena, address, type, "view")),
        weights: readVector(arena, field(arena, address, type, "weights")),
        projected: readProjected(arena, field(arena, address, type, "projected")) };
}
function readHit(arena, address) {
    const type = "ArgandSpatialHit";
    return { objectId: readUInt(arena, address, type, "object_id"),
        primitiveId: readUInt(arena, address, type, "primitive_id"),
        triangleIndex: Number(readUInt(arena, address, type, "triangle_index")),
        view: readVector(arena, field(arena, address, type, "view")),
        weights: readVector(arena, field(arena, address, type, "weights")),
        depth: readDouble(arena, address, type, "depth") };
}
export function writeTriangle(arena, address, points, failure) {
    if (points.length !== 3)
        throw failure(1);
    writeVectors(arena, address, points, 3);
}
export function uint64(value) {
    if (typeof value !== "bigint" || BigInt.asUintN(64, value) !== value) {
        throw new RangeError("Expected an unsigned 64-bit bigint");
    }
    return value;
}
function writeTriangleIDs(arena, address, type, objectId, primitiveId) {
    writeUInt(arena, address, type, "object_id", uint64(objectId));
    writeUInt(arena, address, type, "primitive_id", uint64(primitiveId));
}
function pickArguments(arena, triangles, failure) {
    const type = "ArgandSpatialPickTriangle", stride = arena.api.size(type);
    const count = checkedCount(triangles.length, stride, failure);
    const data = count === 0 ? 0 : arena.allocate(count * stride);
    const countSlot = arena.value("size_t");
    arena.setUnsigned(countSlot, arena.api.size("size_t"), BigInt(count));
    for (let i = 0; i < count; i++) {
        const { view, objectId, primitiveId } = triangles[i];
        const address = data + i * stride;
        writeTriangleIDs(arena, address, type, objectId, primitiveId);
        writeTriangle(arena, field(arena, address, type, "view"), view, failure);
    }
    return [pointer(arena, data), countSlot];
}
function motionPointer(arena, motion) {
    const type = "ArgandSpatialSurfaceMotion", address = arena.value(type);
    const { pivot, linearVelocity, angularVelocity } = motion;
    writeVector(arena, field(arena, address, type, "pivot"), pivot);
    writeVector(arena, field(arena, address, type, "linear_velocity"), linearVelocity);
    writeVector(arena, field(arena, address, type, "angular_velocity"), angularVelocity);
    return pointer(arena, address);
}
function readSurfaceSample(arena, address) {
    const type = "ArgandSpatialSurfaceSample";
    return { position: readVector(arena, field(arena, address, type, "position")),
        velocity: readVector(arena, field(arena, address, type, "velocity")) };
}
function sweepArguments(arena, triangles, failure) {
    const type = "ArgandSpatialSweepTriangle", stride = arena.api.size(type);
    const count = checkedCount(triangles.length, stride, failure);
    const data = count === 0 ? 0 : arena.allocate(count * stride);
    const countSlot = arena.value("size_t");
    arena.setUnsigned(countSlot, arena.api.size("size_t"), BigInt(count));
    for (let i = 0; i < count; i++) {
        const { initial, displacement, objectId, primitiveId } = triangles[i];
        const address = data + i * stride;
        writeTriangleIDs(arena, address, type, objectId, primitiveId);
        writeTriangle(arena, field(arena, address, type, "initial"), initial, failure);
        writeVector(arena, field(arena, address, type, "displacement"), displacement);
    }
    return [pointer(arena, data), countSlot];
}
function readContact(arena, address) {
    const type = "ArgandSpatialContact";
    return { objectId: readUInt(arena, address, type, "object_id"),
        primitiveId: readUInt(arena, address, type, "primitive_id"),
        triangleIndex: Number(readUInt(arena, address, type, "triangle_index")),
        fraction: readDouble(arena, address, type, "fraction"),
        position: readVector(arena, field(arena, address, type, "position")),
        weights: readVector(arena, field(arena, address, type, "weights")),
        normal: readVector(arena, field(arena, address, type, "normal")) };
}
class OwnedSpatialPath {
    #raw;
    #failure;
    #handle;
    constructor(raw, handle, failure) {
        this.#raw = raw;
        this.#failure = failure;
        this.#handle = handle;
    }
    #active(arena) {
        if (this.#handle === 0)
            throw this.#failure(5);
        return pointer(arena, this.#handle);
    }
    length() {
        return this.#raw.withArena(arena => {
            const out = arena.value("double");
            arena.result("argand_spatial_path_length", this.#active(arena), pointer(arena, out));
            return arena.float64(out);
        });
    }
    sample(distance) {
        return this.#raw.withArena(arena => {
            const type = "ArgandSpatialPathSample", out = arena.value(type);
            const input = double(arena, distance);
            arena.result("argand_spatial_path_sample", this.#active(arena), input, pointer(arena, out));
            return { position: readVector(arena, field(arena, out, type, "position")),
                tangent: readVector(arena, field(arena, out, type, "tangent")),
                distance: readDouble(arena, out, type, "distance"), length: readDouble(arena, out, type, "length") };
        });
    }
    close() {
        if (this.#handle === 0)
            return;
        this.#raw.withArena(arena => arena.call("argand_spatial_path_destroy", pointer(arena, this.#handle)));
        this.#handle = 0;
    }
}
function createPath(raw, options, failure) {
    return raw.withArena(arena => {
        const type = "ArgandSpatialPathOptions", input = arena.value(type);
        const stride = arena.api.size("ArgandVec3");
        const { points, closed = false, boundary = 0 } = options;
        if (boundary !== 0 && boundary !== 1 && boundary !== 2)
            throw failure(1);
        const count = checkedCount(points.length, stride, failure);
        const data = count === 0 ? 0 : arena.allocate(count * stride);
        writeVectors(arena, data, points, count);
        arena.setPointer(field(arena, input, type, "points"), data);
        writeUInt(arena, input, type, "count", BigInt(count));
        writeUInt(arena, input, type, "closed", closed ? 1n : 0n);
        writeUInt(arena, input, type, "boundary", BigInt(boundary));
        const out = arena.value("pointer");
        arena.result("argand_spatial_path_create", pointer(arena, 0), pointer(arena, input), pointer(arena, out));
        return new OwnedSpatialPath(raw, arena.pointer(out), failure);
    });
}
export function spatialGeometry(raw, failure) {
    function result(name, type, input, read) {
        return raw.withArena(arena => {
            const out = arena.value(type);
            arena.result(name, ...input(arena), pointer(arena, out));
            return read(arena, out);
        });
    }
    function hitResult(name, type, input, read) {
        return raw.withArena(arena => {
            const out = arena.value(type), hit = arena.value("_Bool");
            arena.result(name, ...input(arena), pointer(arena, hit), pointer(arena, out));
            return arena.unsigned(hit, arena.api.size("_Bool")) === 0n ? undefined : read(arena, out);
        });
    }
    const twoVectors = (left, right) => arena => [vector(arena, left), vector(arena, right)];
    const oneVector = (value) => arena => [vector(arena, value)];
    const scalar = (arena, out) => arena.float64(out);
    const transform = "ArgandSpatialTransform";
    const vec = "ArgandVec3";
    return Object.freeze({
        add: (left, right) => result("argand_spatial_vec_add", vec, twoVectors(left, right), readVector),
        subtract: (left, right) => result("argand_spatial_vec_subtract", vec, twoVectors(left, right), readVector),
        scale: (value, factor) => result("argand_spatial_vec_scale", vec, arena => [vector(arena, value), double(arena, factor)], readVector),
        dot: (left, right) => result("argand_spatial_vec_dot", "double", twoVectors(left, right), scalar),
        cross: (left, right) => result("argand_spatial_vec_cross", vec, twoVectors(left, right), readVector),
        length: value => result("argand_spatial_vec_length", "double", oneVector(value), scalar),
        normalize: value => result("argand_spatial_vec_normalize", vec, oneVector(value), readVector),
        identityTransform: () => raw.withArena(arena => readTransform(arena, arena.call("argand_spatial_transform_identity"))),
        defaultTransformOptions: () => raw.withArena(arena => {
            const out = arena.call("argand_spatial_transform_options_default");
            const at = (key) => field(arena, out, transformOptionsType, transformOptionVectors[key]);
            return { translation: readVector(arena, at("translation")), pivot: readVector(arena, at("pivot")),
                scale: readVector(arena, at("scale")), rotationAxis: readVector(arena, at("rotationAxis")),
                rotationRadians: readDouble(arena, out, transformOptionsType, "rotation_radians") };
        }),
        createTransform: options => result("argand_spatial_transform_create", transform, arena => [transformOptions(arena, options)], readTransform),
        compose: (outer, inner) => result("argand_spatial_transform_compose", transform, arena => [transformPointer(arena, outer, failure), transformPointer(arena, inner, failure)], readTransform),
        inverse: value => result("argand_spatial_transform_inverse", transform, arena => [transformPointer(arena, value, failure)], readTransform),
        transformPoint: (value, point) => result("argand_spatial_transform_point", vec, arena => [transformPointer(arena, value, failure), vector(arena, point)], readVector),
        transformDirection: (value, direction) => result("argand_spatial_transform_direction", vec, arena => [transformPointer(arena, value, failure), vector(arena, direction)], readVector),
        createPath: options => createPath(raw, options, failure),
        lookAt: (position, target, upHint) => result("argand_spatial_camera_look_at", cameraType, arena => [vector(arena, position), vector(arena, target), vector(arena, upHint)], readCamera),
        orbit: (target, radius, azimuth, elevation) => result("argand_spatial_camera_orbit", cameraType, arena => [vector(arena, target), double(arena, radius), double(arena, azimuth), double(arena, elevation)], readCamera),
        fly: (camera, translation, yaw, pitch, roll) => result("argand_spatial_camera_fly", cameraType, arena => [cameraPointer(arena, camera), vector(arena, translation), double(arena, yaw), double(arena, pitch),
            double(arena, roll)], readCamera),
        toView: (camera, point) => result("argand_spatial_camera_to_view", vec, arena => [cameraPointer(arena, camera), vector(arena, point)], readVector),
        project: (projection, view) => hitResult("argand_spatial_project", "ArgandSpatialProjected", arena => [projectionPointer(arena, projection, failure), vector(arena, view)], readProjected),
        unproject: (projection, screen, depth) => result("argand_spatial_unproject", vec, arena => [projectionPointer(arena, projection, failure), screenSlot(arena, screen), double(arena, depth)], readVector),
        clipSegment: (projection, first, last) => hitResult("argand_spatial_clip_segment", "ArgandSpatialClippedSegment", arena => [projectionPointer(arena, projection, failure), vector(arena, first), vector(arena, last)], (arena, out) => ({
            first: readClipVertex(arena, field(arena, out, "ArgandSpatialClippedSegment", "first")),
            last: readClipVertex(arena, field(arena, out, "ArgandSpatialClippedSegment", "last")),
        })),
        clipTriangle: (projection, view) => result("argand_spatial_clip_triangle", "ArgandSpatialClippedPolygon", arena => {
            const data = arena.allocate(3 * arena.api.size(vec));
            writeTriangle(arena, data, view, failure);
            return [projectionPointer(arena, projection, failure), pointer(arena, data)];
        }, (arena, out) => {
            const type = "ArgandSpatialClippedPolygon";
            const count = Number(readUInt(arena, out, type, "count"));
            const start = field(arena, out, type, "vertices"), stride = arena.api.size("ArgandSpatialClipVertex");
            return Array.from({ length: count }, (_, i) => readClipVertex(arena, start + i * stride));
        }),
        pick: (projection, screen, triangles) => hitResult("argand_spatial_pick", "ArgandSpatialHit", arena => [
            projectionPointer(arena, projection, failure), screenSlot(arena, screen), ...pickArguments(arena, triangles, failure),
        ], readHit),
        surfacePose: (motion, seconds) => result("argand_spatial_surface_pose", transform, arena => [motionPointer(arena, motion), double(arena, seconds)], readTransform),
        sampleSurface: (motion, seconds, initial) => result("argand_spatial_surface_sample", "ArgandSpatialSurfaceSample", arena => [motionPointer(arena, motion), double(arena, seconds), vector(arena, initial)], readSurfaceSample),
        sweepPoint: (first, last, triangles) => hitResult("argand_spatial_sweep_point", "ArgandSpatialContact", arena => [
            vector(arena, first), vector(arena, last), ...sweepArguments(arena, triangles, failure),
        ], readContact),
    });
}
