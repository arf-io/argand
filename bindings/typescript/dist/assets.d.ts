import type { Color, Point, Size, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type MixRules } from "./charts.js";
export interface ArtCell {
    /** One scalar, or "" for a transparent cell that leaves what is beneath. */
    readonly glyph: string;
    readonly foreground: Color;
    readonly background: Color;
}
/** An owned grid of retained cells. Close it when finished; mounts copy its cells. */
export interface CellArt {
    readonly size: Size;
    cell(at: Point): ArtCell;
    close(): void;
}
export interface AnsiArtOptions {
    readonly maxColumns?: number;
    readonly maxRows?: number;
    readonly maxCells?: bigint;
}
/** How mounted art is drawn: opacity one replaces the cells beneath. */
export interface CellArtOptions {
    readonly opacity?: number;
    readonly mix?: MixRules;
}
export interface NamedPalette {
    readonly id: string;
    readonly name: string;
    readonly group: string;
    readonly note: string;
    readonly background?: Color;
    readonly ink?: Color;
    readonly colors: readonly Color[];
}
export interface Assets {
    /** Decode UTF-8 ANSI art with SGR color into owned cell art. */
    decodeAnsiArt(text: Utf8, options?: AnsiArtOptions): CellArt;
    /** Decode palettes.json-format JSON into copied palettes. */
    decodePalettes(json: Utf8): NamedPalette[];
    /** "#rrggbb" or "#rgb", opaque. */
    parseHexColor(text: string): Color;
    /** Entry 0..255 of the xterm palette. */
    xtermColor(index: number): Color;
}
type Failure = (code: number) => Error;
/** Fill an ArgandCellArtOptions record for a live art. */
export declare function cellArtOptions(arena: RawArena, art: CellArt, options: CellArtOptions, failure: Failure): number;
/** Copy an ArgandNamedPalette. */
export declare function readNamedPalette(arena: RawArena, entry: number): NamedPalette;
export declare function assetBindings(raw: RawAPI, failure: Failure): Assets;
export {};
