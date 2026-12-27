import type { Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { enumSlot, indexOr, nativeField, pointerSlot, setNativeField, setTextField, sizeSlot, toIndex, toU32,
  writeCellStyle } from "./native.js";
import { rowSourceHandle, type RowSource } from "./rows.js";

/* What became of a text: compared or read out of a patch, applied, and looked at (<argand/diff.h>, <argand/diff_view.h>). */

const kinds = ["same", "removed", "added"] as const;
const sectionKinds = ["changed", "unchanged", "file"] as const;
const layouts = ["oneColumn", "sideBySide", "byWidth"] as const;
const events = ["selected", "activated", "folded", "unfolded", "scrolled"] as const;

export interface DiffOptions {
  /** How many unchanged lines stay with a change; 3 when omitted. */
  readonly context?: number;
  /** The unchanged lines get no sections of their own. */
  readonly whole?: boolean;
  /** A longer text is refused; 16 MiB each when omitted. */
  readonly maxBytes?: number;
}

export interface DiffInfo {
  readonly lines: number;
  readonly sections: number;
  /** Zero for two texts, and for a patch that names none. */
  readonly files: number;
  readonly removed: number;
  readonly added: number;
}

export interface DiffLine {
  readonly kind: typeof kinds[number];
  /** Its number in each text, from 1. */
  readonly before?: number;
  readonly after?: number;
  /** Without its end. */
  readonly text: string;
  /** It is the last of its text and no line end follows it. */
  readonly unended: boolean;
  /** The line it was, or that it became, by index. */
  readonly other?: number;
  /** The parts of its text that are not in the other one, for slice(). */
  readonly marks: readonly (readonly [start: number, end: number])[];
}

export interface DiffSection {
  /** A "file" is a name without lines. The sections up to the next one are its own. */
  readonly kind: typeof sectionKinds[number];
  /** Its lines. */
  readonly first: number;
  readonly count: number;
  /** The numbers of its first line in each text. */
  readonly before: number;
  readonly after: number;
  readonly removed: number;
  readonly added: number;
  readonly title: string;
  /** The name a file had, if that was another one. */
  readonly oldTitle: string;
}

/** Two texts line by line: which lines are new, which are gone, and what in a line is another word now. */
export interface Diff {
  readonly info: DiffInfo;
  /** All lines, or count from the line first on. */
  lines(first?: number, count?: number): readonly DiffLine[];
  sections(): readonly DiffSection[];
  /** Make the text after out of the text before. file is one of a patch. Refused if the lines it takes out or leaves are
   * not where it says. */
  apply(before: Utf8, file?: number): Uint8Array;
  close(): void;
}

export interface Diffs {
  /** Compare two texts line by line. */
  createDiff(before: Utf8, after: Utf8, options?: DiffOptions): Diff;
  /** Read a patch as diff -u and git write them, with one file or many. */
  readPatch(patch: Utf8, options?: Pick<DiffOptions, "maxBytes">): Diff;
}

/** What is not given stays as the stock colors have it. */
export interface DiffStyle {
  readonly normal?: Style;
  /** Whole lines. */
  readonly removed?: Style;
  readonly added?: Style;
  /** What changed within them. */
  readonly removedMark?: Style;
  readonly addedMark?: Style;
  readonly numbers?: Style;
  readonly heading?: Style;
  readonly selected?: Style;
  readonly ambiguousWidth?: number;
  readonly emojiWidth?: number;
}

/** What is selected and what is in view. A line given without its section finds it. */
export interface DiffState {
  readonly section?: number;
  readonly line?: number;
  readonly firstRow?: number;
  readonly firstColumn?: number;
}

/** Two texts, or a patch in place of both. */
export interface DiffViewOptions {
  /** A source gives a text as rows, a line to each, of its first column. When rows change the view compares again. */
  readonly before?: Utf8 | RowSource;
  readonly after?: Utf8 | RowSource;
  readonly patch?: Utf8;
  readonly compare?: DiffOptions;
  /** "byWidth" is side by side from 100 columns on. */
  readonly layout?: typeof layouts[number];
  /** A row above every changed part of two texts too. A patch always has them. */
  readonly headings?: boolean;
  /** No line numbers. The signs stay. */
  readonly bare?: boolean;
  readonly ascii?: boolean;
  readonly tabStop?: number;
  readonly preferredRows?: number;
  /** What stands after the count of lines that are folded away. */
  readonly unchanged?: Utf8;
  /** After a changed last line without a line end. */
  readonly unended?: Utf8;
  readonly style?: DiffStyle;
  /** Left out: the beginning and nothing selected, or as the mounted view stands. */
  readonly state?: DiffState;
}

export interface DiffShown {
  readonly state: DiffState & { readonly firstRow: number; readonly firstColumn: number };
  readonly info: DiffInfo;
  /** As they are folded now, and on the last published frame. */
  readonly rows: number;
  readonly visibleRows: number;
  /** Of the longest line, or a few more. */
  readonly columns: number;
  readonly sideBySide: boolean;
}

export const DiffIntent = 0x4e55000a;

export interface DiffEvent {
  readonly kind: typeof events[number];
  readonly section?: number;
  /** Undefined for a heading. */
  readonly line?: number;
  /** When scrolled, the first ones now. */
  readonly row: number;
  readonly column: number;
}

const decoder = new TextDecoder("utf-8", { ignoreBOM: true });

function readBytes(arena: RawArena, address: number, type: string, name: string): Uint8Array {
  const view = address + arena.api.field(type, name).offset;
  const count = nativeField(arena, view, "ArgandByteView", "count");
  return count ? arena.read(nativeField(arena, view, "ArgandByteView", "data"), count) : new Uint8Array();
}

function writeDiffOptions(arena: RawArena, address: number, options: DiffOptions): void {
  const type = "ArgandDiffOptions";
  setNativeField(arena, address, type, "context", toU32(options.context ?? 0));
  setNativeField(arena, address, type, "whole", options.whole ? 1 : 0);
  setNativeField(arena, address, type, "max_bytes", toU32(options.maxBytes ?? 0));
}

function readInfo(arena: RawArena, address: number): DiffInfo {
  const field = (name: string) => nativeField(arena, address, "ArgandDiffInfo", name);
  return { lines: field("lines"), sections: field("sections"), files: field("files"), removed: field("removed"), added: field("added") };
}

function diffInfo(arena: RawArena, diff: number): DiffInfo {
  const out = arena.value("ArgandDiffInfo");
  arena.result("argand_diff_info", pointerSlot(arena, diff), pointerSlot(arena, out));
  return readInfo(arena, out);
}

function each<T>(first: number, count: number, limit: number, read: (index: number) => T): T[] {
  return Array.from({ length: Math.min(toU32(count), Math.max(limit - toU32(first), 0)) }, (_, index) => read(first + index));
}

export function readDiffLines(arena: RawArena, diff: number, first = 0, count?: number): DiffLine[] {
  const type = "ArgandDiffLine", out = arena.value(type), span = arena.value("ArgandByteSpan"), index = arena.value("uint32_t"),
    mark = arena.value("uint32_t"), handle = pointerSlot(arena, diff), line = pointerSlot(arena, out), part = pointerSlot(arena, span);
  const limit = diffInfo(arena, diff).lines;
  return each(first, count ?? limit, limit, at => {
    arena.setUnsigned(index, 4, BigInt(at));
    arena.result("argand_diff_line", handle, index, line);
    const bytes = readBytes(arena, out, type, "text"), field = (name: string) => nativeField(arena, out, type, name);
    const place = (name: string) => decoder.decode(bytes.subarray(0, nativeField(arena, span, "ArgandByteSpan", name))).length;
    const marks = Array.from({ length: field("marks") }, (_, which) => {
      arena.setUnsigned(mark, 4, BigInt(which));
      arena.result("argand_diff_mark", handle, index, mark, part);
      return [place("begin"), place("end")] as const;
    });
    return { kind: kinds[field("kind")], before: field("before") || undefined, after: field("after") || undefined, text: decoder.decode(bytes),
      unended: field("unended") !== 0, other: indexOr(field("other")), marks };
  });
}

export function readDiffSections(arena: RawArena, diff: number): DiffSection[] {
  const type = "ArgandDiffSection", out = arena.value(type), limit = diffInfo(arena, diff).sections;
  return each(0, limit, limit, at => {
    arena.result("argand_diff_section", pointerSlot(arena, diff), enumSlot(arena, "uint32_t", at), pointerSlot(arena, out));
    const field = (name: string) => nativeField(arena, out, type, name);
    return { kind: sectionKinds[field("kind")], first: field("first"), count: field("count"), before: field("before"), after: field("after"),
      removed: field("removed"), added: field("added"), title: decoder.decode(readBytes(arena, out, type, "title")),
      oldTitle: decoder.decode(readBytes(arena, out, type, "old_title")) };
  });
}

export function diffState(arena: RawArena, state: DiffState): number {
  const type = "ArgandDiffState", out = arena.value(type);
  setNativeField(arena, out, type, "section", toIndex(state.section));
  setNativeField(arena, out, type, "line", toIndex(state.line));
  setNativeField(arena, out, type, "first_row", toU32(state.firstRow ?? 0));
  setNativeField(arena, out, type, "first_column", toU32(state.firstColumn ?? 0));
  return out;
}

function diffStyle(arena: RawArena, style: DiffStyle): number {
  const type = "ArgandDiffStyle", out = arena.call("argand_diff_style_default");
  for (const [name, given] of [["normal", style.normal], ["removed", style.removed], ["added", style.added],
                               ["removed_mark", style.removedMark], ["added_mark", style.addedMark], ["numbers", style.numbers],
                               ["heading", style.heading], ["selected", style.selected]] as const)
    if (given) writeCellStyle(arena, out + arena.api.field(type, name).offset, given);
  const width = out + arena.api.field(type, "width").offset;
  if (style.ambiguousWidth !== undefined) setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(style.ambiguousWidth));
  if (style.emojiWidth !== undefined) setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(style.emojiWidth));
  return out;
}

/** Fill an ArgandDiffViewOptions record; what it points to lives as long as the arena. */
export function diffViewOptions(arena: RawArena, options: DiffViewOptions): number {
  const type = "ArgandDiffViewOptions", out = arena.value(type);
  for (const name of ["before", "after"] as const) {
    const given = options[name] ?? "";
    if (typeof given === "string" || given instanceof Uint8Array) setTextField(arena, out, type, name, given);
    else setNativeField(arena, out, type, `${name}_source`, rowSourceHandle(arena, given));
  }
  setTextField(arena, out, type, "patch", options.patch ?? "");
  writeDiffOptions(arena, out + arena.api.field(type, "compare").offset, options.compare ?? {});
  const layout = layouts.indexOf(options.layout ?? "oneColumn");
  if (layout < 0) throw arena.error(1);
  setNativeField(arena, out, type, "layout", layout);
  for (const name of ["headings", "bare", "ascii"] as const) setNativeField(arena, out, type, name, options[name] ? 1 : 0);
  setNativeField(arena, out, type, "tab_stop", toU32(options.tabStop ?? 0));
  setNativeField(arena, out, type, "preferred_rows", toU32(options.preferredRows ?? 0));
  setTextField(arena, out, type, "unchanged", options.unchanged ?? "");
  setTextField(arena, out, type, "unended", options.unended ?? "");
  if (options.style) setNativeField(arena, out, type, "style", diffStyle(arena, options.style));
  if (options.state) setNativeField(arena, out, type, "state", diffState(arena, options.state));
  return pointerSlot(arena, out);
}

export function readDiffShown(arena: RawArena, tree: number, node: number): DiffShown {
  const type = "ArgandDiffShown", stateType = "ArgandDiffState", out = arena.value(type);
  arena.result("argand_diff_view_shown", tree, node, pointerSlot(arena, out));
  const field = (name: string) => nativeField(arena, out, type, name);
  const at = out + arena.api.field(type, "state").offset, state = (name: string) => nativeField(arena, at, stateType, name);
  return { state: { section: indexOr(state("section")), line: indexOr(state("line")), firstRow: state("first_row"),
    firstColumn: state("first_column") }, info: readInfo(arena, out + arena.api.field(type, "info").offset), rows: field("rows"),
    visibleRows: field("visible_rows"), columns: field("columns"), sideBySide: field("side_by_side") !== 0 };
}

export function diffEvent(arena: RawArena, intent: number): DiffEvent {
  const type = "ArgandDiffEvent", out = arena.value(type);
  arena.result("argand_diff_event_decode", intent, pointerSlot(arena, out));
  const field = (name: string) => nativeField(arena, out, type, name);
  return { kind: events[field("kind")], section: indexOr(field("section")), line: indexOr(field("line")), row: field("row"),
    column: field("column") };
}

export function diffBindings(raw: RawAPI, failure: (code: number) => Error): Diffs {
  const create = (name: string, texts: readonly Utf8[], options: DiffOptions): Diff => {
    let handle = raw.withArena(arena => {
      const compare = arena.value("ArgandDiffOptions"), out = arena.value("pointer");
      writeDiffOptions(arena, compare, options);
      arena.result(name, pointerSlot(arena, 0), ...texts.map(text => arena.byteView(text)), pointerSlot(arena, compare), pointerSlot(arena, out));
      return arena.pointer(out);
    });
    const live = (): number => {
      if (!handle) throw failure(5);
      return handle;
    };
    return Object.freeze<Diff>({
      get info() { return raw.withArena(arena => diffInfo(arena, live())); },
      lines: (first, count) => raw.withArena(arena => readDiffLines(arena, live(), first, count)),
      sections: () => raw.withArena(arena => readDiffSections(arena, live())),
      apply: (before, file = 0) => raw.withArena(arena => {
        const view = arena.byteView(before), count = arena.value("size_t"), size = arena.api.size("size_t");
        const call = (out: number, capacity: number) => Number(arena.unsigned(arena.call("argand_diff_apply", pointerSlot(arena, live()),
          enumSlot(arena, "uint32_t", file), view, pointerSlot(arena, out), sizeSlot(arena, capacity), pointerSlot(arena, count)), 4));
        let code = call(0, 0);
        const bytes = Number(arena.unsigned(count, size));
        const out = code === 4 ? arena.allocate(bytes) : 0;
        if (code === 4) code = call(out, bytes);
        if (code) throw failure(code);
        return out ? arena.read(out, bytes) : new Uint8Array();
      }),
      close() {
        if (!handle) return;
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
