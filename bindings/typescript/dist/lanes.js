import { enumSlot, indexOr, nativeBounds, nativeField, packedColor, pointerSlot, realField, setNativeField, setRealField, setTextField, toIndex, toU32, valueArray, writeCellStyle } from "./native.js";
import { rowSourceHandle } from "./rows.js";
export const LanesIntent = 0x4e550009;
const events = ["selected", "activated", "pointed", "viewed", "cursor", "scrolled"];
export function lanesState(arena, state) {
    const type = "ArgandLanesState", out = arena.value(type);
    setRealField(arena, out, type, "start", state.start ?? 0);
    setRealField(arena, out, type, "end", state.end ?? 0);
    setRealField(arena, out, type, "cursor", state.cursor ?? 0);
    setNativeField(arena, out, type, "has_cursor", state.cursor === undefined ? 0 : 1);
    setNativeField(arena, out, type, "selected", toIndex(state.selected));
    setNativeField(arena, out, type, "first_line", toU32(state.firstLine ?? 0));
    return out;
}
function lanesStyle(arena, style) {
    const type = "ArgandLanesStyle", out = arena.call("argand_lanes_style_default");
    for (const name of ["axis", "names", "normal", "selected"]) {
        const given = style[name];
        if (given)
            writeCellStyle(arena, out + arena.api.field(type, name).offset, given);
    }
    for (const name of ["mark", "cursor"]) {
        const given = style[name];
        if (given)
            setNativeField(arena, out, type, name, packedColor(given));
    }
    const width = out + arena.api.field(type, "width").offset;
    if (style.ambiguousWidth !== undefined)
        setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(style.ambiguousWidth));
    if (style.emojiWidth !== undefined)
        setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(style.emojiWidth));
    return out;
}
/** Fill an ArgandLanesOptions record; what it points to lives as long as the arena. */
export function lanesOptions(arena, options) {
    const type = "ArgandLanesOptions", out = arena.value(type);
    const set = (name, value) => setNativeField(arena, out, type, name, value);
    const lanes = options.lanes ?? [], laneType = "ArgandLane", marks = options.marks ?? [], markType = "ArgandLaneMark";
    const laneList = valueArray(arena, laneType, lanes.length), markList = valueArray(arena, markType, marks.length);
    lanes.forEach((lane, index) => {
        const entry = laneList + index * arena.api.size(laneType);
        setTextField(arena, entry, laneType, "name", lane.name);
        if (lane.ink)
            setNativeField(arena, entry, laneType, "ink", packedColor(lane.ink));
    });
    marks.forEach((mark, index) => {
        const entry = markList + index * arena.api.size(markType);
        setNativeField(arena, entry, markType, "lane", toU32(mark.lane));
        setRealField(arena, entry, markType, "start", mark.start);
        setRealField(arena, entry, markType, "end", mark.end ?? mark.start);
        setNativeField(arena, entry, markType, "open", mark.open ? 1 : 0);
        setTextField(arena, entry, markType, "label", mark.label ?? "");
        if (mark.ground)
            setNativeField(arena, entry, markType, "ground", packedColor(mark.ground));
        if (mark.ink)
            setNativeField(arena, entry, markType, "ink", packedColor(mark.ink));
    });
    set("lanes", laneList);
    set("lane_count", lanes.length);
    set("marks", markList);
    set("mark_count", marks.length);
    if (options.source)
        set("source", rowSourceHandle(arena, options.source));
    setRealField(arena, out, type, "first", options.first ?? 0);
    setRealField(arena, out, type, "last", options.last ?? 0);
    for (const name of ["time", "follow", "bare", "detail", "ascii"])
        set(name, options[name] ? 1 : 0);
    set("stack", toU32(options.stack ?? 0));
    set("name_columns", toU32(options.nameColumns ?? 0));
    set("preferred_lines", toU32(options.preferredLines ?? 0));
    if (options.style)
        set("style", lanesStyle(arena, options.style));
    if (options.state)
        set("state", lanesState(arena, options.state));
    return pointerSlot(arena, out);
}
export function lanesView(arena, tree, node) {
    const type = "ArgandLanesView", stateType = "ArgandLanesState", out = arena.value(type);
    arena.result("argand_lanes_view", tree, node, pointerSlot(arena, out));
    const real = (name) => realField(arena, out, type, name), whole = (name) => nativeField(arena, out, type, name);
    const state = out + arena.api.field(type, "state").offset;
    return {
        state: { start: realField(arena, state, stateType, "start"), end: realField(arena, state, stateType, "end"),
            cursor: nativeField(arena, state, stateType, "has_cursor") ? realField(arena, state, stateType, "cursor") : undefined,
            selected: indexOr(nativeField(arena, state, stateType, "selected")), firstLine: nativeField(arena, state, stateType, "first_line") },
        start: real("start"), end: real("end"), first: real("first"), last: real("last"), lanes: whole("lanes"), marks: whole("marks"),
        lines: whole("lines"), visibleLines: whole("visible_lines"), pointed: indexOr(whole("pointed")),
    };
}
export function laneMarkPlace(arena, tree, node, mark) {
    const visible = arena.value("_Bool"), out = arena.value("ArgandCellRect");
    arena.result("argand_lanes_place", tree, node, enumSlot(arena, "uint32_t", mark), pointerSlot(arena, visible), pointerSlot(arena, out));
    if (!arena.unsigned(visible, 1))
        return undefined;
    const { origin, size } = nativeBounds(arena, out);
    return { ...origin, ...size };
}
export function lanesEvent(arena, intent) {
    const type = "ArgandLanesEvent", out = arena.value(type);
    arena.result("argand_lanes_event_decode", intent, pointerSlot(arena, out));
    return { kind: events[nativeField(arena, out, type, "kind")], mark: indexOr(nativeField(arena, out, type, "mark")),
        line: nativeField(arena, out, type, "line"), start: realField(arena, out, type, "start"), end: realField(arena, out, type, "end") };
}
