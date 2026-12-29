import type { Color, CompositeOptions, Style, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";
/** A pane over what is on the screen. */
export interface Glass {
    /** The color of the glass, with the alpha it has. */
    readonly tint?: Color;
    /** How far what lies beneath is blurred, in columns, up to 64. Letters in it are no longer to be read. */
    readonly frost?: number;
    /** How far what lies beneath is moved, in columns and rows, in parts of a cell too. */
    readonly refraction?: readonly [number, number];
    /** Without it the tint is mixed inside the cells ("subcell"), in OKLab, and comes into the gamut by its chroma.
     * The method "channels" keeps each character as it is. */
    readonly composite?: CompositeOptions;
}
/** A cell to lay over another. Without a glyph it is a ground alone. */
export interface BlendedCell {
    readonly glyph?: Utf8;
    /** One, or two for a wide character. Without it, one where there is a glyph. */
    readonly columns?: number;
    readonly style: Style;
}
export declare function writeGlass(arena: RawArena, address: number, glass: Glass): void;
export declare function glassPointer(arena: RawArena, glass: Glass): number;
/** The options of a glass panel, from a slot that points to those of its panel. */
export declare function glassPanelPointer(arena: RawArena, panel: number, glass: Glass): number;
export declare function blendedCells(arena: RawArena, cells: readonly BlendedCell[]): number;
