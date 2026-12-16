import { packedColor, samplingModes } from "./native.js";
const samplingCodes = Object.fromEntries(samplingModes.map((name, code) => [name, code]));
const snake = (name) => name.replace(/[A-Z]/g, letter => `_${letter.toLowerCase()}`);
function topFields(arena, type) {
    return arena.api.fields(type).filter(name => !name.includes("."));
}
/** The member holding the count of array member name, if any. */
function countField(fields, name) {
    const stems = [name, name.replace(/ies$/, "y"), name.replace(/es$/, ""), name.replace(/s$/, ""), name.replace(/ices$/, "ex")];
    return stems.map(stem => `${stem}_count`).find(candidate => fields.includes(candidate));
}
function isRecord(arena, type) {
    try {
        return topFields(arena, type).length > 0;
    }
    catch {
        return false;
    }
}
function writeScalar(arena, address, type, size, value) {
    if (type === "double" || type === "float") {
        if (typeof value !== "number")
            throw new TypeError(`Expected a number for ${type}`);
        if (type === "double") {
            arena.setFloat64(address, value);
        }
        else {
            const bits = new DataView(new ArrayBuffer(4));
            bits.setFloat32(0, value, true);
            arena.setUnsigned(address, 4, BigInt(bits.getUint32(0, true)));
        }
        return;
    }
    if (type === "_Bool") {
        if (typeof value !== "boolean")
            throw new TypeError("Expected a boolean");
        arena.setUnsigned(address, size, value ? 1n : 0n);
        return;
    }
    let bits;
    if (typeof value === "bigint")
        bits = value;
    else if (typeof value === "number" && Number.isInteger(value))
        bits = BigInt(value);
    else if (typeof value === "string") {
        const known = samplingCodes[value];
        const named = known !== undefined && type === "ArgandSamplingMode" ? BigInt(known) : arena.api.constant(value);
        if (named === undefined)
            throw arena.error(1);
        bits = named;
    }
    else
        throw new TypeError(`Expected an integer for ${type}`);
    arena.setUnsigned(address, size, BigInt.asUintN(size * 8, bits));
}
/** Write value, an object with camelCase members, into the record of type at address. */
export function writeRecord(arena, type, address, value) {
    const fields = topFields(arena, type);
    for (const [key, member] of Object.entries(value)) {
        if (member === undefined)
            continue;
        const name = snake(key);
        if (!fields.includes(name))
            throw new TypeError(`${type} has no member ${key}`);
        const field = arena.api.field(type, name);
        writeValue(arena, field.type, address + field.offset, field.size, member, fields, name, type);
    }
}
function writeValue(arena, type, address, size, value, siblings, name, owner) {
    const fixed = /^(.*)\[(\d+)\]$/.exec(type);
    if (fixed) {
        const element = fixed[1], length = Number(fixed[2]), stride = size / length;
        if (!Array.isArray(value) || value.length > length)
            throw new TypeError(`Expected at most ${length} items for ${name}`);
        value.forEach((item, index) => writeValue(arena, element, address + index * stride, stride, item, [], name, owner));
        return;
    }
    if (type.includes("(*)") || type === "void *" || type === "const void *") {
        throw new TypeError(`${owner}.${name} is a callback or opaque pointer; use the raw layer`);
    }
    if (type.endsWith("*")) {
        const target = type.replace(/^const /, "").replace(/ \*$/, "");
        const count = countField(siblings, name);
        const items = count ? value : [value];
        if (!Array.isArray(items))
            throw new TypeError(`Expected an array for ${name}`);
        const stride = arena.api.size(target);
        const base = items.length ? arena.allocate(stride * items.length) : 0;
        items.forEach((item, index) => writeValue(arena, target, base + index * stride, stride, item, [], name, owner));
        arena.setPointer(address, base);
        if (count) {
            const countLayout = arena.api.field(owner, count);
            arena.setUnsigned(address - arena.api.field(owner, name).offset + countLayout.offset, countLayout.size, BigInt(items.length));
        }
        return;
    }
    if (type === "ArgandRgba") {
        arena.setUnsigned(address, size, BigInt(packedColor(value)));
        return;
    }
    if (isRecord(arena, type)) {
        if (typeof value !== "object" || value === null || Array.isArray(value))
            throw new TypeError(`Expected an object for ${name}`);
        writeRecord(arena, type, address, value);
        return;
    }
    writeScalar(arena, address, type, size, value);
}
