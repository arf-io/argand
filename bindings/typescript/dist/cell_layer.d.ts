import type { Color, Point, Size, Style } from "./index.js";
import type { RawAPI } from "./raw.js";
import { type MixRules } from "./charts.js";
/** One resolved cell: a single scalar (a space for none) over opaque colors. */
export interface LayerCell {
    readonly glyph: string;
    readonly foreground: Color;
    readonly background: Color;
}
export interface CellCompositeOptions {
    readonly origin?: {
        readonly x: number;
        readonly y: number;
    };
    readonly pivot?: Point;
    readonly foregroundWeight?: number;
    readonly backgroundWeight?: number;
    /** A source color that contributes nothing; black when omitted. */
    readonly key?: Color;
    readonly rules?: MixRules;
}
/** A grid of resolved terminal cells for painting after sample resolution. Positions outside are ignored. */
export interface CellLayer {
    readonly size: Size;
    fill(cell: LayerCell): void;
    get(at: Point): LayerCell;
    set(at: Point, cell: LayerCell): void;
    /** Stamp a glyph: the background becomes the flattened cell and the ink mixes from it toward color. */
    glyph(at: Point, glyph: string, color: Color, alpha: number, rules?: MixRules): void;
    tint(at: Point, color: Color, alpha: number, flatten?: boolean, rules?: MixRules): void;
    /** Light one braille dot at a sample of the 2 by 4 grid. */
    dot(sample: Point, color: Color, alpha: number, rules?: MixRules): void;
    /** A braille line between cell-unit points. */
    line(from: {
        readonly x: number;
        readonly y: number;
    }, to: {
        readonly x: number;
        readonly y: number;
    }, color: Color, alpha: number, rules?: MixRules): void;
    /** Place a local layer onto this one. */
    composite(source: CellLayer, options?: CellCompositeOptions): void;
    close(): void;
}
export interface CellLayers {
    createCellLayer(size: Size): CellLayer;
    /** Mix base toward target by alpha under the rules (argand_rgba_mix). */
    mixRgba(base: Color, target: Color, alpha: number, rules?: MixRules): Color;
    /** The one color a glyph over its style flattens to (argand_glyph_flatten). */
    flattenGlyph(glyph: string, style: Style, rules?: MixRules): Color;
}
type Failure = (code: number) => Error;
export declare function cellLayerBindings(raw: RawAPI, failure: Failure): CellLayers;
export {};
