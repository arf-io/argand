import { nativeBounds, nativeField, pointerSlot, setNativeField } from "./native.js";
import { readText } from "./clipboard.js";
/* What the screen says, in the order a person reads it (<argand/reading.h>): for a screen reader, for a test that asks
 * for a button by its name, for a search, and for a program that has to describe what it shows. */
/** What something on the screen is, in the order of ArgandRole. */
export const roles = ["text", "group", "image", "link", "button", "checkbox", "list", "listItem", "radioGroup", "radio",
    "select", "tabList", "tab", "menuBar", "menu", "menuItem", "slider", "progress", "scrollbar", "textField", "table",
    "columnHeader", "row", "cell", "form", "dialog", "window", "alert", "status", "tooltip", "section", "terminal",
    "heading"];
/** The states an item can be in, in the order of the bits of ArgandReadingState. */
export const readingStates = ["focused", "disabled", "selected", "checked", "expanded", "collapsed", "highlighted",
    "secret", "invalid", "busy", "behind", "ascending", "descending"];
const decoder = new TextDecoder();
export function readTree(arena, tree, options, node) {
    const record = arena.value("ArgandReadingOptions"), out = arena.value("pointer");
    setNativeField(arena, record, "ArgandReadingOptions", "front_only", options.frontOnly ? 1 : 0);
    arena.result("argand_tree_read", tree, pointerSlot(arena, record), pointerSlot(arena, out));
    const held = pointerSlot(arena, arena.pointer(out));
    try {
        const type = "ArgandReadingItem", item = arena.value(type), index = arena.value("size_t"), word = arena.api.size("size_t");
        const count = Number(arena.unsigned(arena.call("argand_reading_count", held), word));
        const items = Array.from({ length: count }, (_, at) => {
            arena.setUnsigned(index, word, BigInt(at));
            arena.result("argand_reading_item", held, index, pointerSlot(arena, item));
            const place = (name) => item + arena.api.field(type, name).offset;
            const state = nativeField(arena, item, type, "state");
            return { ...(node ? { node: node(place("node")) } : {}), role: roles[nativeField(arena, item, type, "role")],
                states: readingStates.filter((_, bit) => state & 1 << bit), level: nativeField(arena, item, type, "level"),
                bounds: nativeBounds(arena, place("bounds")), name: readText(arena, place("name")), value: readText(arena, place("value")),
                place: nativeField(arena, item, type, "place"), places: nativeField(arena, item, type, "places") };
        });
        const required = arena.value("size_t"), none = arena.value("size_t");
        arena.call("argand_reading_text", held, pointerSlot(arena, 0), none, pointerSlot(arena, required));
        const length = Number(arena.unsigned(required, word));
        if (!length)
            return { items, text: "" };
        const text = arena.allocate(length);
        arena.result("argand_reading_text", held, pointerSlot(arena, text), required, pointerSlot(arena, 0));
        return { items, text: decoder.decode(arena.read(text, length)) };
    }
    finally {
        arena.call("argand_reading_destroy", held);
    }
}
