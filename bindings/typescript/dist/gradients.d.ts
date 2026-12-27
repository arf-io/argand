import type { CellGlyphs, Color, ColorInterpolation, ColorSpace, CompositeOptions, GamutPolicy, Gradient, Point, SampledCell, Size, Style, Utf8, WidthPolicy } from "./index.js";
import type { RawArena } from "./raw.js";
export declare const gradientShapes: readonly ["linear", "radial", "conic", "diamond"];
export type GradientShape = typeof gradientShapes[number];
/** "foreground" colors only the characters that stand; "both" also the ground, and "cell" chooses the character of a
 * cell, so that the gradient is finer than one and mixes the colors of a palette. */
export declare const gradientTargets: readonly ["background", "foreground", "both", "cell"];
export type GradientTarget = typeof gradientTargets[number];
/** "subcell" mixes the pictures inside the cells and draws the result with the characters of `glyphs`. A single color, a
 * canvas and a mesh have no such picture, and refuse it. */
export declare const compositeMethods: readonly ["channels", "subcell"];
export type CompositeMethod = typeof compositeMethods[number];
export declare const colorDepths: readonly ["truecolor", "palette", "mono"];
export type ColorDepth = typeof colorDepths[number];
/** What a terminal shows. Nothing said is a terminal of true color. */
export interface TerminalColors {
    readonly depth?: ColorDepth;
    /** At most 256. None, with the depth "palette", are xterm's. */
    readonly palette?: readonly Color[];
    /** What lies beneath a translucent color. */
    readonly matte?: Color;
    /** It shows no UTF-8. */
    readonly ascii?: boolean;
    readonly width?: WidthPolicy;
    /** "halfBlocks" and "braille", where it has none of those. */
    readonly lacks?: readonly CellGlyphs[];
}
export interface CellFitOptions {
    /** None are the finest that the terminal shows. */
    readonly glyphs?: readonly CellGlyphs[];
    readonly terminal?: TerminalColors;
    /** Where the cell is, so that the dots which mix two colors do not line up with those of its neighbors. */
    readonly cell?: Point;
    /** What the samples are averaged and compared in: `oklab` without one, or `oklch`, `linearSrgb` or `srgb`. */
    readonly space?: ColorSpace;
    /** What becomes of a mean in OKLab that lies outside sRGB. Without it, it is clipped. */
    readonly gamut?: GamutPolicy;
}
/** A gradient over a rectangle of cells. */
export interface GradientFill {
    readonly gradient: Gradient;
    readonly shape?: GradientShape;
    /** In cells from the upper left, x and y. Without them it runs from the left edge to the right, or from the center to
     * the middle of the right edge. */
    readonly from?: readonly [number, number];
    readonly to?: readonly [number, number];
    /** Without it, or without its `space` or `gamut`, the colors mix in OKLab, or in OKLCH where `hue` names a direction,
     * and come into the gamut by their chroma. The gradient's own does not count. */
    readonly interpolation?: ColorInterpolation;
    readonly target?: GradientTarget;
    /** "cell": none are the glyph style of the tree, or the finest. */
    readonly glyphs?: readonly CellGlyphs[];
    /** How it lies over what is there. */
    readonly composite?: CompositeOptions;
    /** "both": another gradient for the ground. */
    readonly background?: Gradient;
    /** "both": how far the ground is ahead of the letters. */
    readonly offset?: number;
    /** The height of a cell over its width; without it what the host told, or 2. */
    readonly aspect?: number;
    /** A surface's fill: of what is written. Zero leaves each cell the owner it has. */
    readonly owner?: bigint;
    /** "cell": without it what the tree was told. */
    readonly terminal?: TerminalColors;
}
/** A label whose letters take a gradient, along the text as it is laid out. */
export interface GradientText {
    readonly text: Utf8;
    readonly style?: Style;
    readonly link?: Utf8;
    readonly letters?: number;
    /** The target is "foreground", or not said. */
    readonly ink: GradientFill;
    /** The ground of the whole component, with the target "background" or "cell". */
    readonly under?: GradientFill;
}
/** The native bits of the sets. A name that is none is a bit that the SDK refuses. */
export declare function cellGlyphs(sets?: readonly CellGlyphs[]): number;
export declare function writeColorInterpolation(arena: RawArena, address: number, value?: ColorInterpolation): void;
export declare function writeComposite(arena: RawArena, address: number, options: CompositeOptions): void;
export declare function compositePointer(arena: RawArena, options: CompositeOptions | undefined): number;
export declare function writeGradient(arena: RawArena, address: number, gradient: Gradient): void;
export declare function writePalette(arena: RawArena, address: number, palette: readonly Color[]): void;
export declare function setTreeTerminalColors(arena: RawArena, tree: number, colors: TerminalColors): void;
export declare function treeTerminalColors(arena: RawArena, tree: number): Required<TerminalColors>;
/** The samples of argand_cell_fit and argand_cell_fit_for, the grid, and the options of the latter. */
export declare function cellSamples(arena: RawArena, samples: readonly Color[]): number;
export declare function fitCellFor(arena: RawArena, samples: readonly Color[], grid: Size, options: CellFitOptions, read: (address: number) => SampledCell): SampledCell;
export declare function gradientFill(arena: RawArena, fill: GradientFill): number;
/** `label` writes the text's own record where it is told. */
export declare function gradientText(arena: RawArena, text: GradientText, label: (address: number) => void): number;
