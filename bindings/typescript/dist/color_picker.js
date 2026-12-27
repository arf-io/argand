import { glyphStyles, pagePaletteRecord } from "./palettes.js";
import { enumSlot, nativeField, packedColor, paintColorSlot, pointerSlot, readCString, readPaintColor, readRGBA, rgbaSlot, setNativeField, setRealField, sizeSlot, toU32, valueArray } from "./native.js";
import { cString } from "./skin.js";
/* The color picker (<argand/color_picker.h>) and colors in words
 * (<argand/color.h>). */
/** The kind of a color picker's intent. */
export const ColorPickerIntent = 0x4e430002;
const forms = ["sheet", "wheel", "column", "strip", "fieldOnly", "wheelOnly", "trackOnly", "swatchesOnly"];
const parts = ["spaces", "compare", "field", "tracks", "alpha", "entry", "matches", "palettes", "hints"];
const paletteSets = ["own", "pages", "shipped"];
/** Every word the picker writes but the names of the spaces and their channels. */
export const colorPickerWords = ["title", "keep", "back", "now", "was", "notSet", "hex", "alpha", "solid", "outside",
    "nearest", "outsideNearest", "fewer", "palettes", "colorsOf", "take", "give", "given", "cannotGive", "complement",
    "split", "triad", "neighbors", "lighter", "darker", "text", "matches", "grey", "across", "up", "round", "outward",
    "badColor", "badNumber", "copied", "hint", "hintMatches", "hintPalettes", "hintSwatches"];
const changes = { changed: 1, kept: 8, left: 16, copied: 32, given: 128 };
function bits(arena, names, chosen) {
    return (chosen ?? []).reduce((value, name) => {
        const bit = names.indexOf(name);
        if (bit < 0)
            throw arena.error(1);
        return value | 1 << bit;
    }, 0);
}
/** Fill an ArgandColorPickerOptions record; its strings and palettes live as long as the arena. */
export function colorPickerOptions(arena, picker) {
    const type = "ArgandColorPickerOptions", out = arena.value(type);
    const set = (field, value) => setNativeField(arena, out, type, field, toU32(value));
    const point = (record, of, field, target) => arena.setPointer(record + arena.api.field(of, field).offset, target);
    const chosen = (names, name) => {
        const index = names.indexOf(name);
        if (index < 0)
            throw arena.error(1);
        return index;
    };
    set("form", chosen(forms, picker.form ?? "sheet"));
    set("parts", bits(arena, parts, picker.parts));
    set("spaces", (picker.spaces ?? []).reduce((value, space) => {
        if (toU32(space) > 6)
            throw arena.error(1);
        return value | 1 << space;
    }, 0));
    set("channel", picker.channel === "alpha" ? 4 : picker.channel ?? 0);
    set("glyphs", chosen(glyphStyles, picker.glyphs ?? "asDrawn"));
    if (picker.page)
        point(out, type, "page", pagePaletteRecord(arena, picker.page));
    set("palette_sets", bits(arena, paletteSets, picker.paletteSets));
    const own = picker.palettes ?? [], entryType = "ArgandNamedPalette", entrySize = arena.api.size(entryType);
    const entries = valueArray(arena, entryType, own.length), colorSize = arena.api.size("ArgandRgba");
    own.forEach((palette, index) => {
        const entry = entries + index * entrySize;
        for (const name of ["id", "name"]) {
            const { offset, size } = arena.api.field(entryType, name);
            arena.write(entry + offset, arena.read(arena.byteView(palette[name]), size));
        }
        if (palette.background)
            setNativeField(arena, entry, entryType, "background", packedColor(palette.background));
        if (palette.ink)
            setNativeField(arena, entry, entryType, "ink", packedColor(palette.ink));
        const colors = valueArray(arena, "ArgandRgba", palette.colors.length);
        palette.colors.forEach((color, at) => arena.setUnsigned(colors + at * colorSize, colorSize, BigInt(packedColor(color))));
        const view = entry + arena.api.field(entryType, "colors").offset;
        point(view, "ArgandPaletteView", "colors", colors);
        setNativeField(arena, view, "ArgandPaletteView", "count", palette.colors.length);
    });
    point(out, type, "palettes", entries);
    set("palette_count", own.length);
    set("palette", picker.palette ?? 0);
    set("give", picker.give ? 1 : 0);
    set("given", picker.given === undefined ? 0 : picker.given + 1);
    set("give_sets", bits(arena, paletteSets, picker.giveSets));
    set("gamut", picker.gamut ?? 0);
    set("dialog", picker.dialog ? 1 : 0);
    set("opaque", picker.opaque ? 1 : 0);
    set("few_colors", picker.fewColors ? 1 : 0);
    if (picker.title)
        point(out, type, "title", arena.pointer(cString(arena, picker.title)));
    const words = Object.entries(picker.words ?? {}).filter(([, text]) => text !== undefined);
    if (words.length) {
        const size = arena.api.size("pointer"), list = arena.allocate(size * colorPickerWords.length);
        for (const [word, text] of words) {
            arena.setPointer(list + chosen(colorPickerWords, word) * size, arena.pointer(cString(arena, text)));
        }
        point(out, type, "words", list);
    }
    return pointerSlot(arena, out);
}
export function colorPickerBindings(raw) {
    return Object.freeze({
        parseColor: text => raw.withArena(arena => {
            const out = arena.value("ArgandColor");
            arena.result("argand_color_parse", arena.byteView(text), pointerSlot(arena, out));
            return readPaintColor(arena, out);
        }),
        formatColor: color => raw.withArena(arena => {
            const size = Number(arena.api.constant("ARGAND_COLOR_TEXT_BYTES")), out = arena.allocate(size);
            arena.result("argand_color_format", paintColorSlot(arena, color), pointerSlot(arena, out), sizeSlot(arena, size), pointerSlot(arena, 0));
            return readCString(arena, out);
        }),
        colorSpaceName: space => raw.withArena(arena => {
            const name = readCString(arena, arena.pointer(arena.call("argand_color_space_name", enumSlot(arena, "ArgandColorSpace", space))));
            if (!name)
                throw arena.error(1);
            return name;
        }),
        parseColorSpace: name => raw.withArena(arena => {
            const type = "ArgandColorSpace", out = arena.value(type);
            arena.result("argand_color_space_parse", cString(arena, name), pointerSlot(arena, out));
            return Number(arena.unsigned(out, arena.api.size(type)));
        }),
        colorChannels: space => raw.withArena(arena => {
            const type = "ArgandColorChannel", of = enumSlot(arena, "ArgandColorSpace", space), out = arena.value(type);
            const count = Number(arena.unsigned(arena.call("argand_color_channel_count", of), 4));
            return Array.from({ length: count }, (_, index) => {
                arena.result("argand_color_channel", of, enumSlot(arena, "uint32_t", index), pointerSlot(arena, out));
                const real = (field) => arena.float64(out + arena.api.field(type, field).offset);
                return { name: readCString(arena, arena.pointer(out + arena.api.field(type, "name").offset)), minimum: real("minimum"),
                    maximum: real("maximum"), low: real("low"), high: real("high"), turns: nativeField(arena, out, type, "turns") !== 0 };
            });
        }),
        colorContrast: (a, b) => raw.withArena(arena => arena.float64(arena.call("argand_color_contrast", rgbaSlot(arena, a), rgbaSlot(arena, b)))),
        colorsApart: (count, options = {}) => raw.withArena(arena => {
            const type = "ArgandColorsApart", record = arena.value(type), size = arena.api.size("ArgandRgba");
            if (options.ground)
                setNativeField(arena, record, type, "ground", packedColor(options.ground));
            for (const name of ["contrast", "lightness", "chroma", "turn"])
                setRealField(arena, record, type, name, options[name] ?? 0);
            const out = valueArray(arena, "ArgandRgba", toU32(count));
            arena.result("argand_colors_apart", pointerSlot(arena, record), pointerSlot(arena, out), sizeSlot(arena, count));
            return Array.from({ length: count }, (_, index) => readRGBA(arena, out + index * size));
        }),
        colorPickerWord: word => raw.withArena(arena => {
            const index = colorPickerWords.indexOf(word);
            if (index < 0)
                throw arena.error(1);
            return readCString(arena, arena.pointer(arena.call("argand_color_picker_word", enumSlot(arena, "ArgandColorPickerWord", index))));
        }),
        decodeColorPickerIntent: intent => raw.withArena(arena => {
            const type = "ArgandIntentView", native = arena.value(type), eventType = "ArgandColorPickerEvent", out = arena.value(eventType);
            setNativeField(arena, native, type, "kind", toU32(intent.kind));
            const payload = arena.api.field(type, "payload");
            arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
            arena.result("argand_color_picker_event_decode", native, pointerSlot(arena, out));
            const said = nativeField(arena, out, eventType, "changes");
            return { changes: Object.keys(changes).filter(change => said & changes[change]),
                color: readPaintColor(arena, out + arena.api.field(eventType, "color").offset),
                ...said & changes.given ? { palette: nativeField(arena, out, eventType, "palette") } : {},
                ...said & changes.copied ? { text: readCString(arena, out + arena.api.field(eventType, "text").offset) } : {} };
        }),
    });
}
