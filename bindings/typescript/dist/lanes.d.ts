import type { CellRect, Color, Style, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";
import { type RowSource } from "./rows.js";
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
    readonly state: LanesState & {
        readonly start: number;
        readonly end: number;
        readonly firstLine: number;
    };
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
export declare const LanesIntent = 1314193417;
declare const events: readonly ["selected", "activated", "pointed", "viewed", "cursor", "scrolled"];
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
export declare function lanesState(arena: RawArena, state: LanesState): number;
/** Fill an ArgandLanesOptions record; what it points to lives as long as the arena. */
export declare function lanesOptions(arena: RawArena, options: LanesOptions): number;
export declare function lanesView(arena: RawArena, tree: number, node: number): LanesView;
export declare function laneMarkPlace(arena: RawArena, tree: number, node: number, mark: number): CellRect | undefined;
export declare function lanesEvent(arena: RawArena, intent: number): LanesEvent;
export {};
