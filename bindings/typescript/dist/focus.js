import { Registration } from "./hooks.js";
import { boolSlot, cellPointSlot, enumSlot, nativeBounds, nativeField, nativeSize, packedColor, pointerSlot, readRGBA, setNativeField, sizeSlot, toI32, toU32, valueArray, writeNativeBounds, writeNativeSize } from "./native.js";
import { cString } from "./skin.js";
import { readText, readTruth } from "./clipboard.js";
/* Tab from one thing to click to the next (<argand/focus.h>). */
/** What a stop is. */
export const StopKind = Object.freeze({
    /** A click there does something. */
    click: 0,
    /** No stop: it lies over what was said before it, and takes clicks from it. */
    cover: 1,
    /** No stop: from here on a dialog is drawn. What was said before is out of reach. */
    alone: 2,
    /** No stop: the one the program's own keys have chosen, from which Tab goes on. */
    chosen: 3,
    /** A click there presses a key: a hint such as "n next" that can be pressed. keyHintStop makes one. */
    key: 4,
});
/** What a node does with Tab. */
export const TabUse = Object.freeze({
    /** The component is asked first, as with every key, unless it has stops and nothing is being typed into it. */
    automatic: 0,
    /** The component is asked first always: an editor in which Tab writes. */
    kept: 1,
    /** The component never gets Tab: an editor that Tab leaves. */
    taken: 2,
    /** The component shows a tree of its own, and is asked when Tab comes to it. */
    inner: 3,
    /** Tab passes it by. A click still gives it the focus. */
    passed: 4,
});
/** How the stop that has the focus is marked. */
export const FocusMark = Object.freeze({
    /** Calm: one or two rows are filled, more get a thin line round them. */
    automatic: 0,
    fill: 1,
    /** Strong: a filled edge, one cell wide. */
    edge: 2,
    /** The program draws its own, from Tree.focusStop. */
    none: 3,
});
export const revealBefore = -(2 ** 31);
export const revealAfter = 2 ** 31 - 1;
const stopType = "ArgandFocusStop", optionsType = "ArgandFocusOptions", revealType = "ArgandFocusReveal";
export function stopSlot(arena, stop) {
    const out = arena.value(stopType);
    writeNativeBounds(arena, out + arena.api.field(stopType, "bounds").offset, stop.bounds);
    for (const name of ["id", "data", "section"])
        setNativeField(arena, out, stopType, name, toI32(stop[name] ?? 0));
    setNativeField(arena, out, stopType, "kind", toU32(stop.kind ?? 0));
    return pointerSlot(arena, out);
}
export function focusedStop(scope) {
    const arena = scope.arena, node = arena.value("ArgandNodeId"), stop = arena.value(stopType);
    if (!readTruth(arena, arena.call("argand_tree_focus_stop", scope.handle(), pointerSlot(arena, node), pointerSlot(arena, stop)))) {
        return undefined;
    }
    return { node: scope.adopt(node), stop: readStop(arena, stop) };
}
function readStop(arena, stop) {
    const member = (name) => nativeField(arena, stop, stopType, name, true);
    return { bounds: nativeBounds(arena, stop + arena.api.field(stopType, "bounds").offset),
        id: member("id"), data: member("data"), section: member("section"), kind: member("kind") };
}
export function stopAt(scope, at) {
    const arena = scope.arena, node = arena.value("ArgandNodeId"), stop = arena.value(stopType);
    if (!readTruth(arena, arena.call("argand_tree_stop_at", scope.handle(), cellPointSlot(arena, at), pointerSlot(arena, node), pointerSlot(arena, stop))))
        return undefined;
    const found = readStop(arena, stop);
    return found.bounds.size.columns ? { node: scope.adopt(node), stop: found } : { node: scope.adopt(node) };
}
const hintType = "ArgandKeyHint";
const utf8 = new TextDecoder();
export function keyHints(raw, text) {
    return raw.withArena(arena => {
        const view = arena.byteView(text), out = arena.value("size_t"), zero = arena.value("size_t"), none = arena.value("pointer");
        const total = () => Number(arena.unsigned(out, arena.api.size("size_t")));
        arena.result("argand_key_hints", view, none, zero, pointerSlot(arena, out));
        const count = total(), each = arena.api.size(hintType), found = valueArray(arena, hintType, count);
        if (count === 0)
            return [];
        arena.result("argand_key_hints", view, pointerSlot(arena, found), sizeSlot(arena, count), pointerSlot(arena, out));
        const bytes = typeof text === "string" ? new TextEncoder().encode(text) : undefined;
        const place = (at) => bytes ? utf8.decode(bytes.subarray(0, at)).length : at;
        return Array.from({ length: count }, (_, index) => {
            const member = (name) => nativeField(arena, found + index * each, hintType, name);
            return { begin: place(member("begin")), end: place(member("end")), code: member("key"), modifiers: member("modifiers"),
                more: member("more") };
        });
    });
}
export function keyHintStop(raw, hint, bounds, section = 0) {
    return raw.withArena(arena => {
        const native = arena.value(hintType), area = arena.value("ArgandCellRect");
        setNativeField(arena, native, hintType, "key", toU32(hint.code));
        setNativeField(arena, native, hintType, "modifiers", toU32(hint.modifiers));
        setNativeField(arena, native, hintType, "more", toU32(hint.more));
        writeNativeBounds(arena, area, bounds);
        return { ...readStop(arena, arena.call("argand_key_hint_stop", pointerSlot(arena, native), area)), section };
    });
}
/** What a finger needs, in pixels. */
export const fingerPixels = 44;
export function fingerCells(raw, cell, pixels = fingerPixels) {
    return raw.withArena(arena => {
        const real = (value) => {
            const out = arena.value("double");
            arena.setFloat64(out, value);
            return out;
        };
        return nativeSize(arena, arena.call("argand_finger_cells", real(pixels), real(cell.width), real(cell.height)));
    });
}
/** from: a tree, or with another function what that takes. */
export function takePressedKey(arena, from, by = "argand_tree_take_pressed_key") {
    const type = "ArgandKeyInput", key = arena.value(type), text = arena.value("ArgandByteView");
    if (!readTruth(arena, arena.call(by, from, pointerSlot(arena, key), pointerSlot(arena, text)))) {
        return undefined;
    }
    const member = (name) => nativeField(arena, key, type, name);
    return { kind: 0, key: { code: member("key"), modifiers: member("modifiers"), state: member("state") }, text: readText(arena, text) };
}
export function setFingerSize(arena, tree, cells) {
    const size = arena.value("ArgandCellSize");
    writeNativeSize(arena, size, cells);
    arena.result("argand_tree_set_finger_size", tree, size);
}
export function setFocusOptions(scope, options) {
    const arena = scope.arena, out = arena.value(optionsType);
    setNativeField(arena, out, optionsType, "mark", toU32(options.mark ?? 0));
    if (options.color)
        setNativeField(arena, out, optionsType, "color", packedColor(options.color));
    setNativeField(arena, out, optionsType, "leaves", options.leaves ? 1 : 0);
    if (options.accent)
        setNativeField(arena, out, optionsType, "accent", packedColor(options.accent));
    setNativeField(arena, out, optionsType, "ascii", options.ascii ? 1 : 0);
    arena.result("argand_tree_set_focus_options", scope.handle(), pointerSlot(arena, out));
}
export function focusOptions(scope) {
    const arena = scope.arena, native = arena.call("argand_tree_focus_options", scope.handle());
    return { mark: nativeField(arena, native, optionsType, "mark"),
        color: readRGBA(arena, native + arena.api.field(optionsType, "color").offset),
        leaves: nativeField(arena, native, optionsType, "leaves") !== 0,
        accent: readRGBA(arena, native + arena.api.field(optionsType, "accent").offset),
        ascii: nativeField(arena, native, optionsType, "ascii") !== 0 };
}
export function focusRevealer(host, reveal) {
    const callbacks = host.raw.callbacks({
        ArgandFocusRevealer: frame => {
            const local = frame.arena;
            let shown = false;
            try {
                host.isolate(() => {
                    const asked = local.pointer(frame.argument(0));
                    const section = reveal({ from: nativeField(local, asked, revealType, "from", true),
                        reverse: nativeField(local, asked, revealType, "reverse") !== 0,
                        asking: nativeField(local, asked, revealType, "asking") !== 0 });
                    if (section === undefined)
                        return;
                    const out = local.value("int32_t");
                    local.setUnsigned(out, 4, BigInt(toI32(section)));
                    frame.writeOutput(1, out, 4);
                    shown = true;
                });
            }
            catch (cause) {
                host.fail("focusReveal", cause);
            }
            return frame.returnValue(boolSlot(local, shown));
        },
    });
    return new Registration(callbacks);
}
export function focusMark(raw, name) {
    return raw.withArena(arena => {
        const out = arena.value("ArgandFocusMark");
        arena.result("argand_focus_mark_parse", cString(arena, name), pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size("ArgandFocusMark")));
    });
}
export const tabSlot = (arena, use) => enumSlot(arena, "ArgandTabUse", use);
