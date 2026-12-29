import { writeComposite } from "./gradients.js";
import { packedColor, pointerSlot, setNativeField, toU32, writeCellStyle } from "./native.js";
export function writeGlass(arena, address, glass) {
    const type = "ArgandGlass";
    if (glass.tint)
        setNativeField(arena, address, type, "tint", packedColor(glass.tint));
    arena.setFloat64(address + arena.api.field(type, "frost").offset, glass.frost ?? 0);
    const moved = address + arena.api.field(type, "refraction").offset;
    arena.setFloat64(moved + arena.api.field("ArgandPoint", "x").offset, glass.refraction?.[0] ?? 0);
    arena.setFloat64(moved + arena.api.field("ArgandPoint", "y").offset, glass.refraction?.[1] ?? 0);
    if (!glass.composite)
        return;
    writeComposite(arena, address + arena.api.field(type, "composite").offset, glass.composite);
    setNativeField(arena, address, type, "as_given", 1);
}
export function glassPointer(arena, glass) {
    const address = arena.value("ArgandGlass");
    writeGlass(arena, address, glass);
    return pointerSlot(arena, address);
}
/** The options of a glass panel, from a slot that points to those of its panel. */
export function glassPanelPointer(arena, panel, glass) {
    const type = "ArgandGlassPanelOptions";
    const address = arena.value(type);
    arena.write(address + arena.api.field(type, "panel").offset, arena.read(arena.pointer(panel), arena.api.size("ArgandPanelOptions")));
    writeGlass(arena, address + arena.api.field(type, "glass").offset, glass);
    return pointerSlot(arena, address);
}
export function blendedCells(arena, cells) {
    const type = "ArgandShadeCell";
    const size = arena.api.size(type);
    const array = cells.length ? arena.allocate(cells.length * size) : 0;
    cells.forEach((cell, index) => {
        const address = array + index * size;
        if (cell.glyph !== undefined && cell.glyph.length) {
            const text = arena.byteView(cell.glyph);
            arena.write(address + arena.api.field(type, "glyph").offset, arena.read(text, arena.api.size("ArgandByteView")));
        }
        setNativeField(arena, address, type, "columns", toU32(cell.columns ?? (cell.glyph?.length ? 1 : 0)));
        writeCellStyle(arena, address + arena.api.field(type, "style").offset, cell.style);
    });
    return pointerSlot(arena, array);
}
