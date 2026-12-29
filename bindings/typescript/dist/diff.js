import { enumSlot, indexOr, nativeField, pointerSlot, setNativeField, setTextField, sizeSlot, toIndex, toU32, writeCellStyle } from "./native.js";
import { rowSourceHandle } from "./rows.js";
/* What became of a text: compared or read out of a patch, applied, and looked at (<argand/diff.h>, <argand/diff_view.h>). */
const kinds = ["same", "removed", "added"];
const sectionKinds = ["changed", "unchanged", "file"];
const layouts = ["oneColumn", "sideBySide", "byWidth"];
const events = ["selected", "activated", "folded", "unfolded", "scrolled"];
export const DiffIntent = 0x4e55000a;
const decoder = new TextDecoder("utf-8", { ignoreBOM: true });
function readBytes(arena, address, type, name) {
    const view = address + arena.api.field(type, name).offset;
    const count = nativeField(arena, view, "ArgandByteView", "count");
    return count ? arena.read(nativeField(arena, view, "ArgandByteView", "data"), count) : new Uint8Array();
}
function writeDiffOptions(arena, address, options) {
    const type = "ArgandDiffOptions";
    setNativeField(arena, address, type, "context", toU32(options.context ?? 0));
    setNativeField(arena, address, type, "whole", options.whole ? 1 : 0);
    setNativeField(arena, address, type, "max_bytes", toU32(options.maxBytes ?? 0));
}
function readInfo(arena, address) {
    const field = (name) => nativeField(arena, address, "ArgandDiffInfo", name);
    return { lines: field("lines"), sections: field("sections"), files: field("files"), removed: field("removed"), added: field("added") };
}
function diffInfo(arena, diff) {
    const out = arena.value("ArgandDiffInfo");
    arena.result("argand_diff_info", pointerSlot(arena, diff), pointerSlot(arena, out));
    return readInfo(arena, out);
}
function each(first, count, limit, read) {
    return Array.from({ length: Math.min(toU32(count), Math.max(limit - toU32(first), 0)) }, (_, index) => read(first + index));
}
export function readDiffLines(arena, diff, first = 0, count) {
    const type = "ArgandDiffLine", out = arena.value(type), span = arena.value("ArgandByteSpan"), index = arena.value("uint32_t"), mark = arena.value("uint32_t"), handle = pointerSlot(arena, diff), line = pointerSlot(arena, out), part = pointerSlot(arena, span);
    const limit = diffInfo(arena, diff).lines;
    return each(first, count ?? limit, limit, at => {
        arena.setUnsigned(index, 4, BigInt(at));
        arena.result("argand_diff_line", handle, index, line);
        const bytes = readBytes(arena, out, type, "text"), field = (name) => nativeField(arena, out, type, name);
        const place = (name) => decoder.decode(bytes.subarray(0, nativeField(arena, span, "ArgandByteSpan", name))).length;
        const marks = Array.from({ length: field("marks") }, (_, which) => {
            arena.setUnsigned(mark, 4, BigInt(which));
            arena.result("argand_diff_mark", handle, index, mark, part);
            return [place("begin"), place("end")];
        });
        return { kind: kinds[field("kind")], before: field("before") || undefined, after: field("after") || undefined, text: decoder.decode(bytes),
            unended: field("unended") !== 0, other: indexOr(field("other")), marks };
    });
}
export function readDiffSections(arena, diff) {
    const type = "ArgandDiffSection", out = arena.value(type), limit = diffInfo(arena, diff).sections;
    return each(0, limit, limit, at => {
        arena.result("argand_diff_section", pointerSlot(arena, diff), enumSlot(arena, "uint32_t", at), pointerSlot(arena, out));
        const field = (name) => nativeField(arena, out, type, name);
        return { kind: sectionKinds[field("kind")], first: field("first"), count: field("count"), before: field("before"), after: field("after"),
            removed: field("removed"), added: field("added"), title: decoder.decode(readBytes(arena, out, type, "title")),
            oldTitle: decoder.decode(readBytes(arena, out, type, "old_title")) };
    });
}
export function diffState(arena, state) {
    const type = "ArgandDiffState", out = arena.value(type);
    setNativeField(arena, out, type, "section", toIndex(state.section));
    setNativeField(arena, out, type, "line", toIndex(state.line));
    setNativeField(arena, out, type, "first_row", toU32(state.firstRow ?? 0));
    setNativeField(arena, out, type, "first_column", toU32(state.firstColumn ?? 0));
    return out;
}
function diffStyle(arena, style) {
    const type = "ArgandDiffStyle", out = arena.call("argand_diff_style_default");
    for (const [name, given] of [["normal", style.normal], ["removed", style.removed], ["added", style.added],
        ["removed_mark", style.removedMark], ["added_mark", style.addedMark], ["numbers", style.numbers],
        ["heading", style.heading], ["selected", style.selected]])
        if (given)
            writeCellStyle(arena, out + arena.api.field(type, name).offset, given);
    const width = out + arena.api.field(type, "width").offset;
    if (style.ambiguousWidth !== undefined)
        setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(style.ambiguousWidth));
    if (style.emojiWidth !== undefined)
        setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(style.emojiWidth));
    return out;
}
/** Fill an ArgandDiffViewOptions record; what it points to lives as long as the arena. */
export function diffViewOptions(arena, options) {
    const type = "ArgandDiffViewOptions", out = arena.value(type);
    for (const name of ["before", "after"]) {
        const given = options[name] ?? "";
        if (typeof given === "string" || given instanceof Uint8Array)
            setTextField(arena, out, type, name, given);
        else
            setNativeField(arena, out, type, `${name}_source`, rowSourceHandle(arena, given));
    }
    setTextField(arena, out, type, "patch", options.patch ?? "");
    writeDiffOptions(arena, out + arena.api.field(type, "compare").offset, options.compare ?? {});
    const layout = layouts.indexOf(options.layout ?? "oneColumn");
    if (layout < 0)
        throw arena.error(1);
    setNativeField(arena, out, type, "layout", layout);
    for (const name of ["headings", "bare", "ascii"])
        setNativeField(arena, out, type, name, options[name] ? 1 : 0);
    setNativeField(arena, out, type, "tab_stop", toU32(options.tabStop ?? 0));
    setNativeField(arena, out, type, "preferred_rows", toU32(options.preferredRows ?? 0));
    setTextField(arena, out, type, "unchanged", options.unchanged ?? "");
    setTextField(arena, out, type, "unended", options.unended ?? "");
    if (options.style)
        setNativeField(arena, out, type, "style", diffStyle(arena, options.style));
    if (options.state)
        setNativeField(arena, out, type, "state", diffState(arena, options.state));
    return pointerSlot(arena, out);
}
export function readDiffShown(arena, tree, node) {
    const type = "ArgandDiffShown", stateType = "ArgandDiffState", out = arena.value(type);
    arena.result("argand_diff_view_shown", tree, node, pointerSlot(arena, out));
    const field = (name) => nativeField(arena, out, type, name);
    const at = out + arena.api.field(type, "state").offset, state = (name) => nativeField(arena, at, stateType, name);
    return { state: { section: indexOr(state("section")), line: indexOr(state("line")), firstRow: state("first_row"),
            firstColumn: state("first_column") }, info: readInfo(arena, out + arena.api.field(type, "info").offset), rows: field("rows"),
        visibleRows: field("visible_rows"), columns: field("columns"), sideBySide: field("side_by_side") !== 0 };
}
export function diffEvent(arena, intent) {
    const type = "ArgandDiffEvent", out = arena.value(type);
    arena.result("argand_diff_event_decode", intent, pointerSlot(arena, out));
    const field = (name) => nativeField(arena, out, type, name);
    return { kind: events[field("kind")], section: indexOr(field("section")), line: indexOr(field("line")), row: field("row"),
        column: field("column") };
}
export function diffBindings(raw, failure) {
    const create = (name, texts, options) => {
        let handle = raw.withArena(arena => {
            const compare = arena.value("ArgandDiffOptions"), out = arena.value("pointer");
            writeDiffOptions(arena, compare, options);
            arena.result(name, pointerSlot(arena, 0), ...texts.map(text => arena.byteView(text)), pointerSlot(arena, compare), pointerSlot(arena, out));
            return arena.pointer(out);
        });
        const live = () => {
            if (!handle)
                throw failure(5);
            return handle;
        };
        return Object.freeze({
            get info() { return raw.withArena(arena => diffInfo(arena, live())); },
            lines: (first, count) => raw.withArena(arena => readDiffLines(arena, live(), first, count)),
            sections: () => raw.withArena(arena => readDiffSections(arena, live())),
            apply: (before, file = 0) => raw.withArena(arena => {
                const view = arena.byteView(before), count = arena.value("size_t"), size = arena.api.size("size_t");
                const call = (out, capacity) => Number(arena.unsigned(arena.call("argand_diff_apply", pointerSlot(arena, live()), enumSlot(arena, "uint32_t", file), view, pointerSlot(arena, out), sizeSlot(arena, capacity), pointerSlot(arena, count)), 4));
                let code = call(0, 0);
                const bytes = Number(arena.unsigned(count, size));
                const out = code === 4 ? arena.allocate(bytes) : 0;
                if (code === 4)
                    code = call(out, bytes);
                if (code)
                    throw failure(code);
                return out ? arena.read(out, bytes) : new Uint8Array();
            }),
            close() {
                if (!handle)
                    return;
                const native = handle;
                handle = 0;
                raw.withArena(arena => arena.call("argand_diff_destroy", pointerSlot(arena, native)));
            },
        });
    };
    return {
        createDiff: (before, after, options = {}) => create("argand_diff_create", [before, after], options),
        readPatch: (patch, options = {}) => create("argand_diff_create_patch", [patch], options),
    };
}
