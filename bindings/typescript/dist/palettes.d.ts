import type { Color } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type NamedPalette } from "./assets.js";
/** The part each color plays on a page: grounds from the darkest, hairlines, four weights of type, five accents, and
 * good, warn and bad. */
export declare const pageRoles: readonly ["ink", "deep", "raised", "line", "faint", "dim", "text", "bright", "a", "b", "c", "d", "e", "good", "warn", "bad"];
export type PageRole = typeof pageRoles[number];
/** Sixteen colors by role. The names are missing for one of your own. */
export interface PagePalette {
    readonly name?: string;
    readonly title?: string;
    readonly subtitle?: string;
    readonly roles: Readonly<Record<PageRole, Color>>;
}
/** By the number of their ARGAND_GLYPHS_ constant. */
export declare const glyphStyles: readonly ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille", "finest", "shapes", "glow", "shades", "shapesSextants"];
export type GlyphStyle = typeof glyphStyles[number];
/** A map from colors to colors. A pair's own color goes exactly to its partner and every other follows the pairs around
 * it, so gradients and shaded pictures keep their shape. */
export interface ColorMap {
    /** The color a color becomes. */
    apply(color: Color): Color;
    /** Throws WRONG_PHASE while a tree shows through the map. */
    close(): void;
}
export interface Palettes {
    /** The SDK's own pages, velvet first. */
    pagePalettes(): PagePalette[];
    /** One of them by name: "tidal". */
    pagePalette(name: string): PagePalette;
    /** A page made of any list of colors. The ground and the ink are chosen from the list unless they are given; with
     * both given the list may be empty. */
    makePagePalette(colors: readonly Color[], ground?: Color, ink?: Color): PagePalette;
    /** The named palettes that come with the SDK. makePagePalette(p.colors, p.background, p.ink) makes a page of one. */
    shippedPalettes(): NamedPalette[];
    shippedPalette(id: string): NamedPalette;
    /** A map of 1 to 256 [from, to] pairs. */
    createColorMap(pairs: readonly (readonly [from: Color, to: Color])[]): ColorMap;
    /** Every role of one page palette to the same role of another. */
    createColorStory(from: PagePalette, to: PagePalette): ColorMap;
}
type Failure = (code: number) => Error;
interface LentMap {
    readonly address: number;
    /** Keep the map open until the function returned is called. */
    hold(): () => void;
}
export declare function colorMapHandle(map: ColorMap, failure: Failure): LentMap;
/** An owned ArgandPagePalette with the roles alone, which is what a picture is drawn with. */
export declare function pagePaletteRecord(arena: RawArena, palette: PagePalette): number;
export declare function paletteBindings(raw: RawAPI, failure: Failure): Palettes;
export {};
