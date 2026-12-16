import type { Color } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
type Failure = (code: number) => Error;
declare const shapes: readonly ["none", "sine", "pulse", "envelope"];
export type TwinkleShape = typeof shapes[number];
/** A light's brightness over time. Each light's period is periodUs plus its
 * variation's share of periodRangeUs. A zero peak is 1; "none", or a zero
 * period, is a steady light at 1. A pulse flares once a period, sharper with
 * the exponent (zero: 8); an envelope is lit for duty of the period (zero:
 * 0.5), rising for attack of the lit time (zero: 0.35). */
export interface Twinkle {
    readonly shape: TwinkleShape;
    readonly periodUs?: bigint;
    readonly periodRangeUs?: bigint;
    readonly floor?: number;
    readonly peak?: number;
    readonly exponent?: number;
    readonly duty?: number;
    readonly attack?: number;
}
/** Stock twinkling cells fixed to the screen. A cell holds a star with
 * probability density (zero: 0.03), chosen by a hash of seed and the cell.
 * The star draws one of glyphs (single scalars; empty: a middle dot, a
 * period, a plus and an asterisk) in one of palette (empty: color, or a pale
 * white when that is omitted or transparent), at alpha (zero: 1) times the
 * twinkle. */
export interface CellStars {
    readonly seed?: number;
    readonly density?: number;
    readonly glyphs?: string;
    readonly palette?: readonly Color[];
    readonly color?: Color;
    readonly alpha?: number;
    readonly twinkle?: Twinkle;
}
/** One sampled cell of a sky of cell stars. */
export interface CellStar {
    /** False for an empty cell or a star whose light is out. */
    readonly visible: boolean;
    readonly glyph: string;
    readonly color: Color;
    readonly alpha: number;
}
export interface TwinkleLevel {
    readonly level: number;
    /** How far the light is from floor (0) toward peak (1). */
    readonly rise: number;
}
export interface Twinkles {
    /** The brightness in [0, 1] at time of a light with phase and variation in [0, 1). Undefined, or an invalid
     * twinkle, is a steady light at 1. */
    twinkleLevel(twinkle: Twinkle | undefined, time: bigint, phase?: number, variation?: number): TwinkleLevel;
    twinkleValid(twinkle: Twinkle): boolean;
    cellStarsValid(stars: CellStars): boolean;
    /** The star of cell (x, y) at time: the pure function a backdrop cell layer and a prompt draw from. */
    sampleCellStars(stars: CellStars, time: bigint, x: number, y: number): CellStar;
}
export declare function writeTwinkle(arena: RawArena, address: number, twinkle: Twinkle | undefined, failure: Failure): void;
/** A Color array in arena; zero when empty. */
export declare function colorArray(arena: RawArena, colors: readonly Color[] | undefined): number;
/** Fill an ArgandCellStars record; its glyph and palette arrays live in arena, which must outlive every native read. */
export declare function writeCellStars(arena: RawArena, address: number, stars: CellStars, failure: Failure): void;
export declare function twinkleBindings(raw: RawAPI, failure: Failure): Twinkles;
export {};
