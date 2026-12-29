import type { Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type RowSource } from "./rows.js";
declare const kinds: readonly ["same", "removed", "added"];
declare const sectionKinds: readonly ["changed", "unchanged", "file"];
declare const layouts: readonly ["oneColumn", "sideBySide", "byWidth"];
declare const events: readonly ["selected", "activated", "folded", "unfolded", "scrolled"];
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
    readonly state: DiffState & {
        readonly firstRow: number;
        readonly firstColumn: number;
    };
    readonly info: DiffInfo;
    /** As they are folded now, and on the last published frame. */
    readonly rows: number;
    readonly visibleRows: number;
    /** Of the longest line, or a few more. */
    readonly columns: number;
    readonly sideBySide: boolean;
}
export declare const DiffIntent = 1314193418;
export interface DiffEvent {
    readonly kind: typeof events[number];
    readonly section?: number;
    /** Undefined for a heading. */
    readonly line?: number;
    /** When scrolled, the first ones now. */
    readonly row: number;
    readonly column: number;
}
export declare function readDiffLines(arena: RawArena, diff: number, first?: number, count?: number): DiffLine[];
export declare function readDiffSections(arena: RawArena, diff: number): DiffSection[];
export declare function diffState(arena: RawArena, state: DiffState): number;
/** Fill an ArgandDiffViewOptions record; what it points to lives as long as the arena. */
export declare function diffViewOptions(arena: RawArena, options: DiffViewOptions): number;
export declare function readDiffShown(arena: RawArena, tree: number, node: number): DiffShown;
export declare function diffEvent(arena: RawArena, intent: number): DiffEvent;
export declare function diffBindings(raw: RawAPI, failure: (code: number) => Error): Diffs;
export {};
