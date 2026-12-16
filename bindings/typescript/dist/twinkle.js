import { packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64 } from "./native.js";
const shapes = ["none", "sine", "pulse", "envelope"];
const at = (arena, address, type, name) => address + arena.api.field(type, name).offset;
export function writeTwinkle(arena, address, twinkle, failure) {
    if (!twinkle)
        return;
    const type = "ArgandTwinkle", shape = shapes.indexOf(twinkle.shape);
    if (shape < 0)
        throw failure(1);
    setNativeField(arena, address, type, "shape", shape);
    setNativeField(arena, address, type, "period_us", toU64(twinkle.periodUs ?? 0n));
    setNativeField(arena, address, type, "period_range_us", toU64(twinkle.periodRangeUs ?? 0n));
    for (const name of ["floor", "peak", "exponent", "duty", "attack"]) {
        arena.setFloat64(at(arena, address, type, name), twinkle[name] ?? 0);
    }
}
/** A Color array in arena; zero when empty. */
export function colorArray(arena, colors) {
    if (!colors?.length)
        return 0;
    const size = arena.api.size("ArgandRgba"), base = arena.allocate(size * colors.length);
    colors.forEach((color, index) => arena.setUnsigned(base + index * size, 4, BigInt(packedColor(color))));
    return base;
}
/** Fill an ArgandCellStars record; its glyph and palette arrays live in arena, which must outlive every native read. */
export function writeCellStars(arena, address, stars, failure) {
    const type = "ArgandCellStars";
    const scalars = [...(stars.glyphs ?? "")].map(glyph => glyph.codePointAt(0));
    const glyphs = scalars.length ? arena.allocate(4 * scalars.length) : 0;
    scalars.forEach((scalar, index) => arena.setUnsigned(glyphs + 4 * index, 4, BigInt(scalar)));
    setNativeField(arena, address, type, "seed", toU32(stars.seed ?? 0));
    arena.setFloat64(at(arena, address, type, "density"), stars.density ?? 0);
    setNativeField(arena, address, type, "glyphs", glyphs);
    setNativeField(arena, address, type, "glyph_count", scalars.length);
    setNativeField(arena, address, type, "palette", colorArray(arena, stars.palette));
    setNativeField(arena, address, type, "palette_count", stars.palette?.length ?? 0);
    setNativeField(arena, address, type, "color", packedColor(stars.color ?? [0, 0, 0, 0]));
    arena.setFloat64(at(arena, address, type, "alpha"), stars.alpha ?? 0);
    writeTwinkle(arena, at(arena, address, type, "twinkle"), stars.twinkle, failure);
}
function int32Slot(arena, value) {
    if (!Number.isInteger(value) || value < -0x80000000 || value > 0x7fffffff)
        throw new RangeError("Expected a signed 32-bit integer");
    const address = arena.value("uint32_t"); // the bits of an int32_t argument
    arena.setUnsigned(address, 4, BigInt.asUintN(32, BigInt(value)));
    return address;
}
function real(arena, value) {
    const address = arena.value("double");
    arena.setFloat64(address, value);
    return address;
}
export function twinkleBindings(raw, failure) {
    const bool = (arena, address) => arena.unsigned(address, arena.api.size("_Bool")) !== 0n;
    const twinklePointer = (arena, twinkle) => {
        const record = arena.value("ArgandTwinkle");
        writeTwinkle(arena, record, twinkle, failure);
        return pointerSlot(arena, record);
    };
    const starsPointer = (arena, stars) => {
        const record = arena.value("ArgandCellStars");
        writeCellStars(arena, record, stars, failure);
        return pointerSlot(arena, record);
    };
    return Object.freeze({
        twinkleLevel: (twinkle, time, phase = 0, variation = 0) => raw.withArena(arena => {
            const rise = arena.value("double"), time64 = arena.value("uint64_t");
            arena.setUnsigned(time64, 8, toU64(time));
            const level = arena.float64(arena.call("argand_twinkle_level", twinkle ? twinklePointer(arena, twinkle) : pointerSlot(arena, 0), time64, real(arena, phase), real(arena, variation), pointerSlot(arena, rise)));
            return { level, rise: arena.float64(rise) };
        }),
        twinkleValid: (twinkle) => raw.withArena(arena => bool(arena, arena.call("argand_twinkle_valid", twinklePointer(arena, twinkle)))),
        cellStarsValid: (stars) => raw.withArena(arena => bool(arena, arena.call("argand_cell_stars_valid", starsPointer(arena, stars)))),
        sampleCellStars: (stars, time, x, y) => raw.withArena(arena => {
            const visible = arena.value("_Bool"), scalar = arena.value("uint32_t"), color = arena.value("ArgandRgba");
            const alpha = arena.value("double"), time64 = arena.value("uint64_t");
            arena.setUnsigned(time64, 8, toU64(time));
            arena.result("argand_cell_stars_sample", starsPointer(arena, stars), time64, int32Slot(arena, x), int32Slot(arena, y), pointerSlot(arena, visible), pointerSlot(arena, scalar), pointerSlot(arena, color), pointerSlot(arena, alpha));
            const code = Number(arena.unsigned(scalar, 4));
            return { visible: bool(arena, visible), glyph: code ? String.fromCodePoint(code) : "", color: readRGBA(arena, color),
                alpha: arena.float64(alpha) };
        }),
    });
}
