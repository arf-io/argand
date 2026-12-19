import type { RawArena } from "./raw.js";
/** One single-column grapheme cluster. An empty string selects the stock glyph. */
export type Glyph = string;
export declare const glyphRampKinds: readonly ["solid", "eighthsRight", "eighthsUp", "brailleRight", "brailleUp", "shade", "squares", "line", "ascii"];
export type GlyphRampKind = typeof glyphRampKinds[number];
/** A stock ramp by name, or two or more coverage steps from untouched to full. A progress bar copies them. */
export type GlyphRamp = GlyphRampKind | readonly Glyph[];
/** Glyphs repeated along a run of cells; a nonzero step makes them travel under full motion. A rule, a wait
 * mark and a caret copy the glyphs. */
export interface GlyphPattern {
    /** Any number of glyphs, or a string holding one glyph per scalar; none selects the stock glyph. */
    readonly glyphs: readonly Glyph[] | string;
    readonly offset?: number;
    readonly stepUs?: bigint;
    readonly backward?: boolean;
}
export declare const borderStyles: readonly ["square", "rounded", "double", "heavy", "ascii"];
export type BorderStyle = typeof borderStyles[number];
export interface BorderGlyphSet {
    readonly horizontal?: Glyph;
    readonly vertical?: Glyph;
    readonly topLeft?: Glyph;
    readonly topRight?: Glyph;
    readonly bottomLeft?: Glyph;
    readonly bottomRight?: Glyph;
}
/** A preset name, or single strokes; an omitted stroke falls back to the stock one. */
export type BorderGlyphs = BorderStyle | BorderGlyphSet;
/** Decorations drawn beside control labels: each a run of one-column scalars, possibly empty. */
export interface ControlMarks {
    readonly buttonOpen?: string;
    readonly buttonClose?: string;
    readonly itemOff?: string;
    readonly itemOn?: string;
    readonly checkboxOff?: string;
    readonly checkboxOn?: string;
    readonly radioOff?: string;
    readonly radioOn?: string;
    readonly listOff?: string;
    readonly listOn?: string;
    readonly choiceDisabled?: string;
    readonly selectClosed?: string;
    readonly selectOpen?: string;
}
export declare function cString(arena: RawArena, text: string): number;
export declare function writeGlyph(arena: RawArena, address: number, glyph: Glyph | undefined): void;
export declare function readGlyph(arena: RawArena, address: number): Glyph;
/** A validated glyph; throws INVALID_ARGUMENT for anything argand_glyph_utf8 refuses. */
export declare function glyph(arena: RawArena, text: string): Glyph;
export declare function writeRamp(arena: RawArena, address: number, ramp: GlyphRamp | undefined): void;
export declare function readRamp(arena: RawArena, address: number): Glyph[];
export declare function glyphRamp(arena: RawArena, kind: GlyphRampKind): Glyph[];
export declare function writePattern(arena: RawArena, address: number, pattern: GlyphPattern | undefined): void;
export declare function readPattern(arena: RawArena, address: number): GlyphPattern;
/** The C pattern constructor: one glyph per scalar of text. */
export declare function glyphPattern(arena: RawArena, text: string, stepUs: bigint): GlyphPattern;
export declare function writeBorder(arena: RawArena, address: number, border: BorderGlyphs | undefined): void;
export declare function borderGlyphs(arena: RawArena, style: BorderStyle): Required<BorderGlyphSet>;
/** Marks start from the stock ASCII set; a given key replaces one mark and "" draws none. */
export declare function writeMarks(arena: RawArena, address: number, marks: ControlMarks): void;
export declare function defaultControlMarks(arena: RawArena): Required<ControlMarks>;
