import type { Color, Motion, Point } from "./index.js";
import type { RawAPI, RawArena, RawCallbacks } from "./raw.js";
import { Registration, type HookHost } from "./hooks.js";
import { type Glyph } from "./skin.js";
export declare const sampleAverages: readonly ["linear", "srgb", "srgbFloor", "oklab", "oklch", "hsl", "last", "newest"];
/** How the samples behind one cell color combine. "linear" is the stock rule. */
export type SampleAverage = typeof sampleAverages[number];
export declare const lineRules: readonly ["rounded", "bresenham", "cutBresenham"];
export type LineRule = typeof lineRules[number];
export declare const cellRules: readonly ["mean", "block"];
/** What cell sampling writes for a covered tile. */
export type CellRule = typeof cellRules[number];
export declare const mixRoundings: readonly ["stock", "nearest", "weighted", "truncatePermille", "linearLight", "ratioNearest", "ratioFloor"];
export type MixRounding = typeof mixRoundings[number];
export declare const flattens: readonly ["stock", "coverage", "halfBlocks", "background"];
export type Flatten = typeof flattens[number];
/** One channel mix and glyph flatten rule set. Omitted members are the carrying record's stock. */
export interface MixRules {
    readonly rounding?: MixRounding;
    readonly flatten?: Flatten;
    /** Coverage units per whole, for the ratio rules. */
    readonly scale?: number;
    /** Replaces flatten: the share of the cell a glyph's ink covers, whether it tints and whether it is decorative. */
    classify?(glyph: string): {
        readonly coverage: number;
        readonly tint?: boolean;
        readonly decorative?: boolean;
    };
    /** Replaces rounding: from moved toward to by coverage, already divided by the scale. */
    mix?(from: Color, to: Color, coverage: number): Color;
}
/** Where callback-bearing mix rules keep their callbacks and report thrown causes. */
export interface MixScope {
    readonly raw: RawAPI;
    keep(callbacks: RawCallbacks): void;
    fail(cause: unknown): void;
}
/** What a chart's samples are drawn over. */
export interface PlotGround {
    readonly kind?: "fill" | "beneath";
    /** Mix each covered sample's ink over its ground at this alpha; zero selects one. */
    readonly inkAlpha?: number;
    readonly mix?: MixRules;
}
export interface PlotInkAt {
    readonly index: number;
    readonly point: Point;
    readonly progress: number;
    readonly now: bigint;
    readonly motion: Motion;
}
/** Ink for each datum, asked once per datum per paint. Return a color to replace the datum's ink. */
export interface PlotInk {
    color(at: PlotInkAt, ink: Color): Color | undefined | void;
    readonly repaintUs?: bigint;
}
export interface DigitsSegment {
    /** Character slot from the left. */
    readonly slot: number;
    /** Top, upper right, lower right, bottom, lower left, upper left, middle; 7 is a decimal point. */
    readonly segment: number;
    readonly now: bigint;
    readonly motion: Motion;
}
/** Ink for the segments and blocks faces. Return a color to replace the foreground. */
export interface DigitsInk {
    color(segment: DigitsSegment, ink: Color): Color | undefined | void;
    readonly repaintUs?: bigint;
}
/** A caller's character face: each face cell is a glyph colored by one segment's ink. */
export interface DigitsCellFace {
    readonly columns: number;
    readonly rows: number;
    readonly gap?: number;
    /** The cell at (x, y) of a character, or undefined to leave it untouched. */
    cell(character: string, x: number, y: number): {
        readonly glyph: Glyph;
        readonly segment: number;
    } | undefined | void;
}
export declare function averageCode(arena: RawArena, average?: SampleAverage): number;
export declare function lineRuleCode(arena: RawArena, rule?: LineRule): number;
export declare function cellRuleCode(arena: RawArena, rule?: CellRule): number;
export declare function writeMixRules(arena: RawArena, address: number, rules?: MixRules, scope?: MixScope): void;
/** Run call with a scope for transient mix rule callbacks; a thrown cause is rethrown after the call. */
export declare function withMixScope<T>(raw: RawAPI, call: (scope: MixScope) => T): T;
export declare function writeGround(arena: RawArena, address: number, ground?: PlotGround, scope?: MixScope): void;
/** Fill an ArgandPlotInk record and register its callback. */
export declare function plotInkRecord(host: HookHost, arena: RawArena, address: number, ink: PlotInk): Registration;
/** Register a pie or donut angle rule and fill the options' turn fields. */
export declare function plotTurnRecord(host: HookHost, arena: RawArena, options: number, turn: (offset: Point) => number): Registration;
/** Fill an ArgandDigitsInk record and register its callback. */
export declare function digitsInkRecord(host: HookHost, arena: RawArena, address: number, ink: DigitsInk): Registration;
/** Fill an ArgandDigitsCellFace record and register its callback. */
export declare function digitsCellFaceRecord(host: HookHost, arena: RawArena, address: number, face: DigitsCellFace): Registration;
