/* Low-level record helpers shared by the typed wrappers. */
/** The glyph styles by the number of their ARGAND_GLYPHS_ constant. "asDrawn" leaves each picture its own sampling; any
 * other takes the place of all of them. A part takes the styles it draws: a canvas "cell" to "hybrid", a backdrop's grid
 * "samples", "halfBlock", "halfColumns", "cell" and "dither", a tree "asDrawn" to "shapesSextants". */
export const glyphStyles = ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille", "finest", "shapes", "glow",
    "shades", "shapesSextants", "hybrid", "halfColumns", "samples", "dither"];
export function toU32(value) {
    if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) {
        throw new RangeError("Expected an unsigned 32-bit integer");
    }
    return value;
}
export function toI32(value) {
    if (!Number.isInteger(value) || value < -0x80000000 || value > 0x7fffffff) {
        throw new RangeError("Expected a signed 32-bit integer");
    }
    return value;
}
export function toI64(value) {
    if (typeof value !== "bigint" || BigInt.asIntN(64, value) !== value) {
        throw new RangeError("Expected a signed 64-bit bigint");
    }
    return value;
}
export function toU64(value) {
    if (typeof value !== "bigint" || value < 0n || value > 0xffffffffffffffffn) {
        throw new RangeError("Expected an unsigned 64-bit bigint");
    }
    return value;
}
export function packedColor(color) {
    return color.reduce((value, channel, index) => {
        if (toU32(channel) > 255)
            throw new RangeError("Expected a color channel from zero to 255");
        return value | (channel << (index * 8));
    }, 0) >>> 0;
}
export function pointerSlot(arena, target) {
    const address = arena.value("pointer");
    arena.setPointer(address, target);
    return address;
}
export function boolSlot(arena, value) {
    const address = arena.value("_Bool");
    arena.setUnsigned(address, arena.api.size("_Bool"), value ? 1n : 0n);
    return address;
}
export function sizeSlot(arena, count) {
    const address = arena.value("size_t");
    arena.setUnsigned(address, arena.api.size("size_t"), BigInt(toU32(count)));
    return address;
}
export function enumSlot(arena, type, value) {
    const address = arena.value(type);
    arena.setUnsigned(address, arena.api.size(type), BigInt(toU32(value)));
    return address;
}
/** A member that holds a double. */
export function setRealField(arena, address, type, field, value) {
    arena.setFloat64(address + arena.api.field(type, field).offset, value);
}
export function realField(arena, address, type, field) {
    return arena.float64(address + arena.api.field(type, field).offset);
}
/** A member that holds a text; it lives as long as the arena. */
export function setTextField(arena, address, type, field, value) {
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, field).offset, arena.byteView(value));
}
export function floatSlot(arena, value) {
    const address = arena.value("double");
    arena.setFloat64(address, value);
    return address;
}
export function timeSlot(arena, value) {
    const address = arena.value("uint64_t");
    arena.setUnsigned(address, arena.api.size("uint64_t"), toU64(value));
    return address;
}
const decoder = new TextDecoder();
/** Copy a null-terminated string of the library's; null is "". */
export function readCString(arena, address) {
    const bytes = [];
    if (address)
        for (let at = address, byte; (byte = Number(arena.unsigned(at, 1))); at++)
            bytes.push(byte);
    return decoder.decode(Uint8Array.from(bytes));
}
export function setNativeField(arena, address, type, field, value) {
    const { offset, size } = arena.api.field(type, field);
    arena.setUnsigned(address + offset, size, BigInt(value));
}
export function nativeField(arena, address, type, field, signed = false) {
    const { offset, size } = arena.api.field(type, field);
    const bits = arena.unsigned(address + offset, size);
    return Number(signed ? BigInt.asIntN(8 * size, bits) : bits);
}
export function nativeBounds(arena, address) {
    const point = address + arena.api.field("ArgandCellRect", "origin").offset;
    const size = address + arena.api.field("ArgandCellRect", "size").offset;
    return {
        origin: nativeCellPoint(arena, point),
        size: nativeSize(arena, size),
    };
}
export function nativeCellPoint(arena, address) {
    return { x: nativeField(arena, address, "ArgandCellPoint", "x", true),
        y: nativeField(arena, address, "ArgandCellPoint", "y", true) };
}
export function writeCellPoint(arena, address, point) {
    setNativeField(arena, address, "ArgandCellPoint", "x", toI32(point.x));
    setNativeField(arena, address, "ArgandCellPoint", "y", toI32(point.y));
}
export function cellPointSlot(arena, point) {
    const out = arena.value("ArgandCellPoint");
    writeCellPoint(arena, out, point);
    return out;
}
export function nativeSize(arena, address) {
    return { columns: nativeField(arena, address, "ArgandCellSize", "columns"),
        rows: nativeField(arena, address, "ArgandCellSize", "rows") };
}
export function writeNativeSize(arena, address, size) {
    setNativeField(arena, address, "ArgandCellSize", "columns", toU32(size.columns));
    setNativeField(arena, address, "ArgandCellSize", "rows", toU32(size.rows));
}
export function writeNativeBounds(arena, address, bounds) {
    const point = address + arena.api.field("ArgandCellRect", "origin").offset;
    writeCellPoint(arena, point, bounds.origin);
    writeNativeSize(arena, address + arena.api.field("ArgandCellRect", "size").offset, bounds.size);
}
export function copyNativeValue(arena, type, destination, source) {
    arena.write(destination, arena.read(source, arena.api.size(type)));
}
export function valueArray(arena, type, count) {
    return count === 0 ? 0 : arena.allocate(arena.api.size(type) * count);
}
export function colorAt(data, address) {
    return [data.getUint8(address), data.getUint8(address + 1), data.getUint8(address + 2), data.getUint8(address + 3)];
}
export function writeCellStyle(arena, address, style) {
    setNativeField(arena, address, "ArgandCellStyle", "foreground", packedColor(style.foreground));
    setNativeField(arena, address, "ArgandCellStyle", "background", packedColor(style.background));
}
export function readCellStyle(arena, address) {
    const color = (field) => {
        const layout = arena.api.field("ArgandCellStyle", field);
        const rgba = arena.read(address + layout.offset, layout.size);
        return [rgba[0], rgba[1], rgba[2], rgba[3]];
    };
    return { foreground: color("foreground"), background: color("background") };
}
export function rgbaSlot(arena, color) {
    const out = arena.value("ArgandRgba");
    arena.setUnsigned(out, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
    return out;
}
export function readRGBA(arena, address) {
    return colorAt(new DataView(arena.read(address, arena.api.size("ArgandRgba")).buffer), 0);
}
export function writePaintColor(arena, address, color) {
    const type = "ArgandColor";
    const channels = address + arena.api.field(type, "channel").offset;
    const step = arena.api.size("double");
    const [a, b, c, d = 0] = color.channels;
    for (const [index, channel] of [a, b, c, d].entries()) {
        arena.setFloat64(channels + index * step, channel);
    }
    setNativeField(arena, address, type, "space", toU32(color.space));
    arena.setFloat64(address + arena.api.field(type, "alpha").offset, color.alpha);
}
export function readPaintColor(arena, address) {
    const type = "ArgandColor";
    const channels = address + arena.api.field(type, "channel").offset;
    const step = arena.api.size("double");
    return {
        space: nativeField(arena, address, type, "space"),
        channels: [arena.float64(channels), arena.float64(channels + step),
            arena.float64(channels + 2 * step), arena.float64(channels + 3 * step)],
        alpha: arena.float64(address + arena.api.field(type, "alpha").offset),
    };
}
export function paintColorSlot(arena, color) {
    const address = arena.value("ArgandColor");
    writePaintColor(arena, address, color);
    return address;
}
/** What points; `unknown` is a host that cannot tell: a terminal sends fingers as it sends the mouse. */
export const PointerDevice = Object.freeze({ unknown: 0, mouse: 1, finger: 2, pen: 3 });
/** A field that is left out where it says nothing. */
export function nonzero(name, value) {
    return (value ? { [name]: value } : {});
}
export function writePointerDevice(arena, address, input) {
    const type = "ArgandPointerInput";
    setNativeField(arena, address, type, "kind", toU32(input.device ?? 0));
    for (const [name, value] of Object.entries({ pressure: input.pressure, dx: input.way?.x, dy: input.way?.y }))
        arena.setFloat32(address + arena.api.field(type, name).offset, value ?? 0);
}
export function readPointerDevice(arena, address) {
    const type = "ArgandPointerInput", at = (name) => arena.float32(address + arena.api.field(type, name).offset);
    const way = { x: at("dx"), y: at("dy") };
    return { ...nonzero("device", nativeField(arena, address, type, "kind")), ...nonzero("pressure", at("pressure")),
        ...way.x || way.y ? { way } : {} };
}
/** Write an ArgandEvent at address; returns the key's associated text. */
export function writeEvent(arena, event, at, input) {
    const type = "ArgandEvent";
    const kinds = { key: 0, text: 1, paste: 2, pointerDown: 3, pointerMove: 4, pointerUp: 5, wheel: 6,
        copy: 12, cut: 13, selectAll: 14 };
    if (!Object.hasOwn(kinds, input.kind))
        throw arena.error(1);
    setNativeField(arena, event, type, "kind", kinds[input.kind]);
    setNativeField(arena, event, type, "at", toU64(at));
    if (input.kind === "copy" || input.kind === "cut" || input.kind === "selectAll")
        return "";
    if (input.kind === "key") {
        const key = event + arena.api.field(type, "data.key").offset;
        setNativeField(arena, key, "ArgandKeyInput", "key", toU32(input.code));
        setNativeField(arena, key, "ArgandKeyInput", "modifiers", toU32(input.modifiers ?? 0));
        setNativeField(arena, key, "ArgandKeyInput", "state", toU32(input.state ?? 0));
        setNativeField(arena, key, "ArgandKeyInput", "place", toU32(input.place ?? 0));
        return input.text ?? "";
    }
    if (input.kind === "wheel") {
        const wheel = event + arena.api.field(type, "data.wheel").offset, wheelType = "ArgandWheelInput";
        writeCellPoint(arena, wheel + arena.api.field(wheelType, "position").offset, input.at);
        setNativeField(arena, wheel, wheelType, "dx", toI32(input.dx) >>> 0);
        setNativeField(arena, wheel, wheelType, "dy", toI32(input.dy) >>> 0);
        setNativeField(arena, wheel, wheelType, "modifiers", toU32(input.modifiers ?? 0));
        setNativeField(arena, wheel, wheelType, "cells", input.cells ? 1 : 0);
        return "";
    }
    if ("pointer" in input) {
        const pointer = event + arena.api.field(type, "data.pointer").offset, pointerType = "ArgandPointerInput";
        setNativeField(arena, pointer, pointerType, "id", toU64(input.pointer));
        setNativeField(arena, pointer, pointerType, "button", toU32(input.button ?? 0));
        setNativeField(arena, pointer, pointerType, "pressed", toU32(input.pressed ?? 0));
        setNativeField(arena, pointer, pointerType, "modifiers", toU32(input.modifiers ?? 0));
        if (input.at) {
            setNativeField(arena, pointer, pointerType, "has_position", 1);
            writeCellPoint(arena, pointer + arena.api.field(pointerType, "position").offset, input.at);
        }
        writePointerDevice(arena, pointer, input);
        return "";
    }
    arena.write(event + arena.api.field(type, "data.text").offset, arena.read(arena.byteView(input.text), arena.api.size("ArgandByteView")));
    return "";
}
/** A color mixed in at alpha (ArgandTint). */
export function writeTint(arena, address, tint) {
    if (!tint)
        return;
    setNativeField(arena, address, "ArgandTint", "color", packedColor(tint.color));
    arena.setFloat64(address + arena.api.field("ArgandTint", "alpha").offset, tint.alpha);
}
/** An index, or nothing: C has UINT32_MAX for that. */
export const noIndex = 0xffffffff;
export function indexOr(value) {
    return value === noIndex ? undefined : value;
}
export function toIndex(value) {
    if (value === noIndex)
        throw new RangeError("The greatest number stands for no index");
    return value === undefined ? noIndex : toU32(value);
}
