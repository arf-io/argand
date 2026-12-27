import { nativeField, packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64, valueArray, writeCellPoint, writeNativeSize, writePaintColor } from "./native.js";
/* Gradients in characters (<argand/gradient_fill.h>, <argand/gradient_view.h>), what the terminal shows
 * (<argand/color.h>), and the color records they are written with. */
export const gradientShapes = ["linear", "radial", "conic", "diamond"];
/** "foreground" colors only the characters that stand; "both" also the ground, and "cell" chooses the character of a
 * cell, so that the gradient is finer than one and mixes the colors of a palette. */
export const gradientTargets = ["background", "foreground", "both", "cell"];
/** "subcell" mixes the pictures inside the cells and draws the result with the characters of `glyphs`. A single color, a
 * canvas and a mesh have no such picture, and refuse it. */
export const compositeMethods = ["channels", "subcell"];
export const colorDepths = ["truecolor", "palette", "mono"];
const glyphBits = { quadrants: 1, sextants: 2, octants: 4, eighths: 8, wedges: 16, finest: 27,
    shapes: 32, shades: 64, shapesSextants: 128, glow: 256, halfBlocks: 512, braille: 1024 };
/** The native bits of the sets. A name that is none is a bit that the SDK refuses. */
export function cellGlyphs(sets = []) {
    return sets.reduce((all, set) => all | (Object.hasOwn(glyphBits, set) ? glyphBits[set] : 0x40000000), 0);
}
function nameCode(names, name) {
    const index = name === undefined ? 0 : names.indexOf(name);
    return index < 0 ? names.length : index;
}
export function writeColorInterpolation(arena, address, value = {}) {
    const type = "ArgandColorInterpolation";
    setNativeField(arena, address, type, "space", toU32(value.space ?? 0));
    setNativeField(arena, address, type, "gamut", toU32(value.gamut ?? 0));
    setNativeField(arena, address, type, "hue", toU32(value.hue ?? 0));
    setNativeField(arena, address, type, "alpha", toU32(value.alpha ?? 0));
}
export function writeComposite(arena, address, options) {
    const type = "ArgandCompositeOptions";
    setNativeField(arena, address, type, "blend", toU32(options.blend ?? 0));
    setNativeField(arena, address, type, "operation", toU32(options.operation ?? 0));
    setNativeField(arena, address, type, "space", toU32(options.space ?? 1 /* linear sRGB */));
    setNativeField(arena, address, type, "gamut", toU32(options.gamut ?? 0));
    setNativeField(arena, address, type, "hue", toU32(options.hue ?? 0));
    setNativeField(arena, address, type, "seed", toU64(options.seed ?? 0n));
    setNativeField(arena, address, type, "sample_index", toU64(options.sampleIndex ?? 0n));
    setNativeField(arena, address, type, "method", nameCode(compositeMethods, options.method));
    setNativeField(arena, address, type, "glyphs", cellGlyphs(options.glyphs));
}
export function compositePointer(arena, options) {
    if (!options)
        return pointerSlot(arena, 0);
    const address = arena.value("ArgandCompositeOptions");
    writeComposite(arena, address, options);
    return pointerSlot(arena, address);
}
export function writeGradient(arena, address, gradient) {
    const type = "ArgandGradient";
    const stopType = "ArgandGradientStop";
    const stops = gradient.stops;
    const count = toU32(stops.length);
    const size = arena.api.size(stopType);
    const array = count ? arena.allocate(count * size) : 0;
    for (let index = 0; index < count; index++) {
        const stop = stops[index];
        const at = array + index * size;
        arena.setFloat64(at + arena.api.field(stopType, "position").offset, stop.position);
        writePaintColor(arena, at + arena.api.field(stopType, "color").offset, stop.color);
        setNativeField(arena, at, stopType, "from_here", toU32(stop.easing ?? 0));
    }
    setNativeField(arena, address, type, "stops", array);
    setNativeField(arena, address, type, "count", count);
    setNativeField(arena, address, type, "address", toU32(gradient.address ?? 0));
    writeColorInterpolation(arena, address + arena.api.field(type, "interpolation").offset, gradient.interpolation);
}
export function writePalette(arena, address, palette) {
    const type = "ArgandPaletteView";
    const count = toU32(palette.length);
    const size = arena.api.size("ArgandRgba");
    const array = count ? arena.allocate(count * size) : 0;
    for (let index = 0; index < count; index++) {
        arena.setUnsigned(array + index * size, size, BigInt(packedColor(palette[index])));
    }
    setNativeField(arena, address, type, "colors", array);
    setNativeField(arena, address, type, "count", count);
}
function writeTerminal(arena, address, colors) {
    const type = "ArgandTerminalColors";
    const width = address + arena.api.field(type, "width").offset;
    setNativeField(arena, address, type, "depth", nameCode(colorDepths, colors.depth));
    writePalette(arena, address + arena.api.field(type, "palette").offset, colors.palette ?? []);
    setNativeField(arena, address, type, "matte", packedColor(colors.matte ?? [0, 0, 0, 0]));
    setNativeField(arena, address, type, "ascii", colors.ascii ? 1 : 0);
    setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(colors.width?.ambiguous ?? 0));
    setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(colors.width?.emoji ?? 0));
    setNativeField(arena, address, type, "lacks", cellGlyphs(colors.lacks));
}
export function setTreeTerminalColors(arena, tree, colors) {
    const address = arena.value("ArgandTerminalColors");
    writeTerminal(arena, address, colors);
    arena.result("argand_tree_set_terminal_colors", tree, pointerSlot(arena, address));
}
export function treeTerminalColors(arena, tree) {
    const type = "ArgandTerminalColors", view = "ArgandPaletteView", out = arena.value(type);
    arena.result("argand_tree_terminal_colors", tree, pointerSlot(arena, out));
    const palette = out + arena.api.field(type, "palette").offset, width = out + arena.api.field(type, "width").offset;
    const first = nativeField(arena, palette, view, "colors"), lacks = nativeField(arena, out, type, "lacks");
    return {
        depth: colorDepths[nativeField(arena, out, type, "depth")],
        palette: Array.from({ length: nativeField(arena, palette, view, "count") }, (_, index) => readRGBA(arena, first + index * arena.api.size("ArgandRgba"))),
        matte: readRGBA(arena, out + arena.api.field(type, "matte").offset),
        ascii: nativeField(arena, out, type, "ascii") !== 0,
        width: { ambiguous: nativeField(arena, width, "ArgandWidthPolicy", "ambiguous"),
            emoji: nativeField(arena, width, "ArgandWidthPolicy", "emoji") },
        lacks: ["halfBlocks", "braille"].filter(set => lacks & glyphBits[set]),
    };
}
/** The samples of argand_cell_fit and argand_cell_fit_for, the grid, and the options of the latter. */
export function cellSamples(arena, samples) {
    const stride = arena.api.size("ArgandRgba"), input = valueArray(arena, "ArgandRgba", samples.length);
    samples.forEach((color, index) => arena.setUnsigned(input + index * stride, stride, BigInt(packedColor(color))));
    return pointerSlot(arena, input);
}
export function fitCellFor(arena, samples, grid, options, read) {
    const type = "ArgandCellFitOptions", record = arena.value(type), size = arena.value("ArgandCellSize"), out = arena.value("ArgandSampledCell");
    writeNativeSize(arena, size, grid);
    setNativeField(arena, record, type, "glyphs", cellGlyphs(options.glyphs));
    writeTerminal(arena, record + arena.api.field(type, "terminal").offset, options.terminal ?? {});
    writeCellPoint(arena, record + arena.api.field(type, "cell").offset, options.cell ?? { x: 0, y: 0 });
    if (options.space !== undefined) {
        setNativeField(arena, record, type, "set", 1); /* ARGAND_CELL_FIT_SET_SPACE. */
        setNativeField(arena, record, type, "space", options.space);
    }
    setNativeField(arena, record, type, "gamut", options.gamut ?? 0);
    arena.result("argand_cell_fit_for", cellSamples(arena, samples), size, pointerSlot(arena, record), pointerSlot(arena, out));
    return read(out);
}
function writeFill(arena, address, fill) {
    const type = "ArgandGradientFill", at = (field) => address + arena.api.field(type, field).offset;
    const pointed = (native, write) => {
        const target = arena.value(native);
        write(target);
        return target;
    };
    writeGradient(arena, at("gradient"), fill.gradient);
    setNativeField(arena, address, type, "shape", nameCode(gradientShapes, fill.shape));
    for (const [name, [x, y]] of [["from", fill.from ?? [0, 0]], ["to", fill.to ?? [0, 0]]]) {
        arena.setFloat64(at(name) + arena.api.field("ArgandPoint", "x").offset, x);
        arena.setFloat64(at(name) + arena.api.field("ArgandPoint", "y").offset, y);
    }
    /* ARGAND_COLOR_DEFAULT and ARGAND_GAMUT_DEFAULT: a zero would be sRGB and clip. */
    if (fill.interpolation) {
        const { space = 7, gamut = 3, hue, alpha } = fill.interpolation;
        writeColorInterpolation(arena, at("interpolation"), { space, gamut, hue, alpha });
    }
    setNativeField(arena, address, type, "target", nameCode(gradientTargets, fill.target));
    setNativeField(arena, address, type, "glyphs", cellGlyphs(fill.glyphs));
    if (fill.composite)
        writeComposite(arena, at("composite"), fill.composite);
    const background = fill.background, terminal = fill.terminal;
    if (background) {
        setNativeField(arena, address, type, "background", pointed("ArgandGradient", target => writeGradient(arena, target, background)));
    }
    arena.setFloat64(at("offset"), fill.offset ?? 0);
    arena.setFloat64(at("aspect"), fill.aspect ?? 0);
    /* ARGAND_GRADIENT_SET_INTERPOLATION and ARGAND_GRADIENT_SET_COMPOSITE. */
    setNativeField(arena, address, type, "set", (fill.interpolation ? 1 : 0) | (fill.composite ? 2 : 0));
    setNativeField(arena, address, type, "owner", toU64(fill.owner ?? 0n));
    if (terminal) {
        setNativeField(arena, address, type, "terminal", pointed("ArgandTerminalColors", target => writeTerminal(arena, target, terminal)));
    }
}
export function gradientFill(arena, fill) {
    const address = arena.value("ArgandGradientFill");
    writeFill(arena, address, fill);
    return pointerSlot(arena, address);
}
/** `label` writes the text's own record where it is told. */
export function gradientText(arena, text, label) {
    const type = "ArgandGradientTextOptions", address = arena.value(type);
    label(address + arena.api.field(type, "label").offset);
    writeFill(arena, address + arena.api.field(type, "ink").offset, text.ink);
    if (text.under)
        setNativeField(arena, address, type, "under", arena.pointer(gradientFill(arena, text.under)));
    return pointerSlot(arena, address);
}
