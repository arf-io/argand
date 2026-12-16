import { readNamedPalette } from "./assets.js";
import { packedColor, pointerSlot, readCString, readRGBA, rgbaSlot, sizeSlot, valueArray } from "./native.js";
/* Palettes as whole pages (<argand/page_palette.h>), the palettes that ship
 * with the SDK, and color maps (<argand/color_map.h>). */
/** The part each color plays on a page: grounds from the darkest, hairlines, four weights of type, five accents, and
 * good, warn and bad. */
export const pageRoles = ["ink", "deep", "raised", "line", "faint", "dim", "text", "bright", "a", "b", "c", "d", "e",
    "good", "warn", "bad"];
/** By the number of their ARGAND_GLYPHS_ constant. */
export const glyphStyles = ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille",
    "finest", "shapes", "glow", "shades", "shapesSextants"];
const maps = new WeakMap();
export function colorMapHandle(map, failure) {
    const lend = maps.get(map);
    if (!lend)
        throw failure(1);
    return lend();
}
/** An owned ArgandPagePalette with the roles alone, which is what a picture is drawn with. */
export function pagePaletteRecord(arena, palette) {
    const type = "ArgandPagePalette", out = arena.value(type), size = arena.api.size("ArgandRgba");
    const roles = out + arena.api.field(type, "roles").offset;
    pageRoles.forEach((role, index) => {
        const color = palette.roles[role];
        if (!color)
            throw arena.error(1);
        arena.setUnsigned(roles + index * size, size, BigInt(packedColor(color)));
    });
    return out;
}
function readPagePalette(arena, page) {
    const type = "ArgandPagePalette", size = arena.api.size("ArgandRgba");
    const roles = page + arena.api.field(type, "roles").offset;
    const word = (name) => {
        const text = readCString(arena, arena.pointer(page + arena.api.field(type, name).offset));
        return text ? { [name]: text } : {};
    };
    return { ...word("name"), ...word("title"), ...word("subtitle"), roles: Object.fromEntries(pageRoles.map((role, index) => [role, readRGBA(arena, roles + index * size)])) };
}
function listed(arena, count, get, type, read) {
    const total = Number(arena.unsigned(arena.call(count), arena.api.size("size_t")));
    return Array.from({ length: total }, (_, index) => {
        const out = arena.value(type);
        arena.result(get, sizeSlot(arena, index), pointerSlot(arena, out));
        return read(out);
    });
}
export function paletteBindings(raw, failure) {
    function own(address) {
        let handle = address, shown = 0;
        const live = () => {
            if (!handle)
                throw failure(5);
            return handle;
        };
        const map = Object.freeze({
            apply: color => raw.withArena(arena => readRGBA(arena, arena.call("argand_color_map_apply", pointerSlot(arena, live()), rgbaSlot(arena, color)))),
            close() {
                if (!handle)
                    return;
                if (shown)
                    throw failure(6);
                const native = handle;
                handle = 0;
                raw.withArena(arena => arena.call("argand_color_map_destroy", pointerSlot(arena, native)));
            },
        });
        maps.set(map, () => ({ address: live(), hold() {
                shown++;
                return () => { shown--; };
            } }));
        return map;
    }
    const made = (create) => raw.withArena(arena => {
        const out = arena.value("pointer");
        create(arena, pointerSlot(arena, out));
        return own(arena.pointer(out));
    });
    const pages = () => raw.withArena(arena => listed(arena, "argand_page_palette_count", "argand_page_palette_get", "ArgandPagePalette", page => readPagePalette(arena, page)));
    return Object.freeze({
        pagePalettes: pages,
        pagePalette(name) {
            const found = pages().find(page => page.name === name);
            if (!found)
                throw failure(1);
            return found;
        },
        makePagePalette: (colors, ground, ink) => raw.withArena(arena => {
            const type = "ArgandPaletteView", view = arena.value(type), size = arena.api.size("ArgandRgba");
            const list = valueArray(arena, "ArgandRgba", colors.length), out = arena.value("ArgandPagePalette");
            colors.forEach((color, index) => arena.setUnsigned(list + index * size, size, BigInt(packedColor(color))));
            arena.setPointer(view + arena.api.field(type, "colors").offset, list);
            arena.write(view + arena.api.field(type, "count").offset, arena.read(sizeSlot(arena, colors.length), arena.api.size("size_t")));
            arena.result("argand_page_palette_make", view, rgbaSlot(arena, ground ?? [0, 0, 0, 0]), rgbaSlot(arena, ink ?? [0, 0, 0, 0]), pointerSlot(arena, out));
            return readPagePalette(arena, out);
        }),
        shippedPalettes: () => raw.withArena(arena => listed(arena, "argand_shipped_palette_count", "argand_shipped_palette_get", "ArgandNamedPalette", entry => readNamedPalette(arena, entry))),
        shippedPalette: id => raw.withArena(arena => {
            const index = arena.value("size_t"), entry = arena.value("ArgandNamedPalette");
            arena.result("argand_shipped_palette_find", arena.byteView(id), pointerSlot(arena, index));
            arena.result("argand_shipped_palette_get", index, pointerSlot(arena, entry));
            return readNamedPalette(arena, entry);
        }),
        createColorMap: pairs => made((arena, out) => {
            const type = "ArgandColorPair", size = arena.api.size(type), list = valueArray(arena, type, pairs.length);
            pairs.forEach(([from, to], index) => {
                for (const [field, color] of [["from", from], ["to", to]]) {
                    const { offset, size: bytes } = arena.api.field(type, field);
                    arena.setUnsigned(list + index * size + offset, bytes, BigInt(packedColor(color)));
                }
            });
            arena.result("argand_color_map_create", pointerSlot(arena, 0), pointerSlot(arena, list), sizeSlot(arena, pairs.length), out);
        }),
        createColorStory: (from, to) => made((arena, out) => arena.result("argand_color_map_story", pointerSlot(arena, 0), pointerSlot(arena, pagePaletteRecord(arena, from)), pointerSlot(arena, pagePaletteRecord(arena, to)), out)),
    });
}
