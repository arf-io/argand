import type { CellRect, Color, Style, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";
import { enumSlot, indexOr, nativeBounds, nativeField, packedColor, pointerSlot, realField, setNativeField, setRealField, setTextField, toIndex,
  toU32, valueArray, writeCellStyle } from "./native.js";
import { rowSourceHandle, type RowSource } from "./rows.js";

/* Lanes over time: a line for each thing that goes on, and marks for when it did (<argand/lanes.h>). */

export interface Lane {
  readonly name: Utf8;
  /** What its marks are filled with, unless they say otherwise. Left out: as the style. */
  readonly ink?: Color;
}

export interface LaneMark {
  readonly lane: number;
  readonly start: number;
  /** Left out: a moment, shown as a diamond. */
  readonly end?: number;
  /** It has not ended yet: it goes on to the end of the view. */
  readonly open?: boolean;
  readonly label?: Utf8;
  /** Its filling and its letters. Left out: as the lane, and dark or light by the filling. */
  readonly ground?: Color;
  readonly ink?: Color;
}

/** What is not given stays as the stock colors have it. */
export interface LanesStyle {
  readonly axis?: Style;
  readonly names?: Style;
  readonly normal?: Style;
  readonly selected?: Style;
  /** The filling of the marks of a lane without an ink. */
  readonly mark?: Color;
  readonly cursor?: Color;
  readonly ambiguousWidth?: number;
  readonly emojiWidth?: number;
}

export interface LanesState {
  /** What is in view. Both left out: everything there is, also what is still to come. */
  readonly start?: number;
  readonly end?: number;
  /** Where a line goes through all lanes. */
  readonly cursor?: number;
  /** A mark. */
  readonly selected?: number;
  /** Lines scrolled off. */
  readonly firstLine?: number;
}

export interface LanesOptions {
  readonly lanes?: readonly Lane[];
  readonly marks?: readonly LaneMark[];
  /** Gives the marks as rows, in place of marks: the name of the lane, start, end, and if there is a fourth column, the
   * label. An empty end is a moment, and "+" goes on. */
  readonly source?: RowSource;
  /** What everything reaches over at least. Both left out: from the first mark to the last. */
  readonly first?: number;
  readonly last?: number;
  /** The numbers are seconds, and the axis says 0:42 and 2h 14m. */
  readonly time?: boolean;
  /** When the end of everything is in view and later marks come, so are they. */
  readonly follow?: boolean;
  /** No axis. */
  readonly bare?: boolean;
  /** A line at the bottom about the mark under the pointer, or else the selected one. */
  readonly detail?: boolean;
  /** Marks of a lane that overlap stand under one another, in up to so many lines. */
  readonly stack?: number;
  readonly nameColumns?: number;
  readonly preferredLines?: number;
  readonly ascii?: boolean;
  readonly style?: LanesStyle;
  /** Left out: everything in view and nothing selected, or as the mounted view stands. */
  readonly state?: LanesState;
}

export interface LanesView {
  readonly state: LanesState & { readonly start: number; readonly end: number; readonly firstLine: number };
  /** What is in view, in numbers also when that is everything. */
  readonly start: number;
  readonly end: number;
  /** What everything is. */
  readonly first: number;
  readonly last: number;
  readonly lanes: number;
  readonly marks: number;
  readonly lines: number;
  readonly visibleLines: number;
  /** The mark under the pointer. */
  readonly pointed?: number;
}

export const LanesIntent = 0x4e550009;
const events = ["selected", "activated", "pointed", "viewed", "cursor", "scrolled"] as const;

export interface LanesEvent {
  readonly kind: typeof events[number];
  /** Which was selected, activated or pointed at; undefined when the pointer went from one to an empty place. */
  readonly mark?: number;
  /** When scrolled, the first one now. */
  readonly line: number;
  /** When viewed, what is in view now; with "cursor", start is where that is now. */
  readonly start: number;
  readonly end: number;
}

export function lanesState(arena: RawArena, state: LanesState): number {
  const type = "ArgandLanesState", out = arena.value(type);
  setRealField(arena, out, type, "start", state.start ?? 0);
  setRealField(arena, out, type, "end", state.end ?? 0);
  setRealField(arena, out, type, "cursor", state.cursor ?? 0);
  setNativeField(arena, out, type, "has_cursor", state.cursor === undefined ? 0 : 1);
  setNativeField(arena, out, type, "selected", toIndex(state.selected));
  setNativeField(arena, out, type, "first_line", toU32(state.firstLine ?? 0));
  return out;
}

function lanesStyle(arena: RawArena, style: LanesStyle): number {
  const type = "ArgandLanesStyle", out = arena.call("argand_lanes_style_default");
  for (const name of ["axis", "names", "normal", "selected"] as const) {
    const given = style[name];
    if (given) writeCellStyle(arena, out + arena.api.field(type, name).offset, given);
  }
  for (const name of ["mark", "cursor"] as const) {
    const given = style[name];
    if (given) setNativeField(arena, out, type, name, packedColor(given));
  }
  const width = out + arena.api.field(type, "width").offset;
  if (style.ambiguousWidth !== undefined) setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(style.ambiguousWidth));
  if (style.emojiWidth !== undefined) setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(style.emojiWidth));
  return out;
}

/** Fill an ArgandLanesOptions record; what it points to lives as long as the arena. */
export function lanesOptions(arena: RawArena, options: LanesOptions): number {
  const type = "ArgandLanesOptions", out = arena.value(type);
  const set = (name: string, value: number) => setNativeField(arena, out, type, name, value);
  const lanes = options.lanes ?? [], laneType = "ArgandLane", marks = options.marks ?? [], markType = "ArgandLaneMark";
  const laneList = valueArray(arena, laneType, lanes.length), markList = valueArray(arena, markType, marks.length);
  lanes.forEach((lane, index) => {
    const entry = laneList + index * arena.api.size(laneType);
    setTextField(arena, entry, laneType, "name", lane.name);
    if (lane.ink) setNativeField(arena, entry, laneType, "ink", packedColor(lane.ink));
  });
  marks.forEach((mark, index) => {
    const entry = markList + index * arena.api.size(markType);
    setNativeField(arena, entry, markType, "lane", toU32(mark.lane));
    setRealField(arena, entry, markType, "start", mark.start);
    setRealField(arena, entry, markType, "end", mark.end ?? mark.start);
    setNativeField(arena, entry, markType, "open", mark.open ? 1 : 0);
    setTextField(arena, entry, markType, "label", mark.label ?? "");
    if (mark.ground) setNativeField(arena, entry, markType, "ground", packedColor(mark.ground));
    if (mark.ink) setNativeField(arena, entry, markType, "ink", packedColor(mark.ink));
  });
  set("lanes", laneList);
  set("lane_count", lanes.length);
  set("marks", markList);
  set("mark_count", marks.length);
  if (options.source) set("source", rowSourceHandle(arena, options.source));
  setRealField(arena, out, type, "first", options.first ?? 0);
  setRealField(arena, out, type, "last", options.last ?? 0);
  for (const name of ["time", "follow", "bare", "detail", "ascii"] as const) set(name, options[name] ? 1 : 0);
  set("stack", toU32(options.stack ?? 0));
  set("name_columns", toU32(options.nameColumns ?? 0));
  set("preferred_lines", toU32(options.preferredLines ?? 0));
  if (options.style) set("style", lanesStyle(arena, options.style));
  if (options.state) set("state", lanesState(arena, options.state));
  return pointerSlot(arena, out);
}

export function lanesView(arena: RawArena, tree: number, node: number): LanesView {
  const type = "ArgandLanesView", stateType = "ArgandLanesState", out = arena.value(type);
  arena.result("argand_lanes_view", tree, node, pointerSlot(arena, out));
  const real = (name: string) => realField(arena, out, type, name), whole = (name: string) => nativeField(arena, out, type, name);
  const state = out + arena.api.field(type, "state").offset;
  return {
    state: { start: realField(arena, state, stateType, "start"), end: realField(arena, state, stateType, "end"),
      cursor: nativeField(arena, state, stateType, "has_cursor") ? realField(arena, state, stateType, "cursor") : undefined,
      selected: indexOr(nativeField(arena, state, stateType, "selected")), firstLine: nativeField(arena, state, stateType, "first_line") },
    start: real("start"), end: real("end"), first: real("first"), last: real("last"), lanes: whole("lanes"), marks: whole("marks"),
    lines: whole("lines"), visibleLines: whole("visible_lines"), pointed: indexOr(whole("pointed")),
  };
}

export function laneMarkPlace(arena: RawArena, tree: number, node: number, mark: number): CellRect | undefined {
  const visible = arena.value("_Bool"), out = arena.value("ArgandCellRect");
  arena.result("argand_lanes_place", tree, node, enumSlot(arena, "uint32_t", mark), pointerSlot(arena, visible), pointerSlot(arena, out));
  if (!arena.unsigned(visible, 1)) return undefined;
  const { origin, size } = nativeBounds(arena, out);
  return { ...origin, ...size };
}

export function lanesEvent(arena: RawArena, intent: number): LanesEvent {
  const type = "ArgandLanesEvent", out = arena.value(type);
  arena.result("argand_lanes_event_decode", intent, pointerSlot(arena, out));
  return { kind: events[nativeField(arena, out, type, "kind")], mark: indexOr(nativeField(arena, out, type, "mark")),
    line: nativeField(arena, out, type, "line"), start: realField(arena, out, type, "start"), end: realField(arena, out, type, "end") };
}
