import type { Color, ColorSpace, GamutPolicy, Intent, PaintColor } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import type { NamedPalette } from "./assets.js";
import { type GlyphStyle, type PagePalette } from "./palettes.js";
/** The kind of a color picker's intent. */
export declare const ColorPickerIntent = 1313013762;
declare const forms: readonly ["sheet", "wheel", "column", "strip", "fieldOnly", "wheelOnly", "trackOnly", "swatchesOnly"];
/** All of it in two columns, the same with a hue wheel, one column, a row for each channel, or one piece alone. */
export type ColorPickerForm = typeof forms[number];
declare const parts: readonly ["spaces", "compare", "field", "tracks", "alpha", "entry", "matches", "palettes", "hints"];
export type ColorPickerPart = typeof parts[number];
declare const paletteSets: readonly ["own", "pages", "shipped"];
/** Your own, the page palettes, and those that ship with the SDK. */
export type PaletteSet = typeof paletteSets[number];
/** Every word the picker writes but the names of the spaces and their channels. */
export declare const colorPickerWords: readonly ["title", "keep", "back", "now", "was", "notSet", "hex", "alpha", "solid", "outside", "nearest", "outsideNearest", "fewer", "palettes", "colorsOf", "take", "give", "given", "cannotGive", "complement", "split", "triad", "neighbors", "lighter", "darker", "text", "matches", "grey", "across", "up", "round", "outward", "badColor", "badNumber", "copied", "hint", "hintMatches", "hintPalettes", "hintSwatches"];
export type ColorPickerWord = typeof colorPickerWords[number];
/** Nothing set is the whole picker in velvet. */
export interface ColorPickerOptions {
    readonly form?: ColorPickerForm;
    /** What a sheet, wheel or column has; missing is everything. */
    readonly parts?: readonly ColorPickerPart[];
    /** The spaces offered; missing is all seven. */
    readonly spaces?: readonly ColorSpace[];
    /** The channel of "trackOnly". */
    readonly channel?: number | "alpha";
    /** What the field, the wheel and the tracks are drawn with; missing is the finest. */
    readonly glyphs?: GlyphStyle;
    /** The colors of the picker itself. */
    readonly page?: PagePalette;
    /** The palettes offered, in this order: own, pages, shipped. Missing is all of them. */
    readonly paletteSets?: readonly PaletteSet[];
    readonly palettes?: readonly NamedPalette[];
    /** The palette of "swatchesOnly", by index of those offered. */
    readonly palette?: number;
    /** A palette shown can be given to the program. */
    readonly give?: boolean;
    /** The palette in use, by index of those offered, which is marked. */
    readonly given?: number;
    /** The sets that can be given; missing is all of them. */
    readonly giveSets?: readonly PaletteSet[];
    /** What a color outside sRGB is shown as: clipped, or with its chroma reduced. */
    readonly gamut?: GamutPolicy;
    /** It stands over a page: a frame, the title, and the two ways out. */
    readonly dialog?: boolean;
    /** The color has no alpha. */
    readonly opaque?: boolean;
    /** The screen shows fewer colors than the picker, which says so. */
    readonly fewColors?: boolean;
    /** What the color is for, beside the first word of a dialog. */
    readonly title?: string;
    /** Your own in place of the stock words. A word can have shorter forms after line breaks. */
    readonly words?: Readonly<Partial<Record<ColorPickerWord, string>>>;
}
declare const changes: {
    readonly changed: 1;
    readonly kept: 8;
    readonly left: 16;
    readonly copied: 32;
    readonly given: 128;
};
export type ColorPickerChange = keyof typeof changes;
export interface ColorPickerEvent {
    readonly changes: readonly ColorPickerChange[];
    readonly color: PaintColor;
    /** With "given": the palette for the program, by index of those offered. */
    readonly palette?: number;
    /** With "copied": for the host's clipboard. */
    readonly text?: string;
}
/** A channel as a person sets it: what may be typed (minimum to maximum), what a control slides over (low to high), and
 * whether it goes round. */
export interface ColorChannel {
    readonly name: string;
    readonly minimum: number;
    readonly maximum: number;
    readonly low: number;
    readonly high: number;
    readonly turns: boolean;
}
/** How colors for telling things apart are made. On a ground each keeps the contrast (3 when left out), lighter or darker
 * than asked where it takes that. */
export interface ColorsApartOptions {
    readonly ground?: Color;
    readonly contrast?: number;
    /** One for all, in OKLCH. 0.75 when left out. */
    readonly lightness?: number;
    /** One for all, 0.12 when left out; no more than every hue has at that lightness. */
    readonly chroma?: number;
    /** Degrees that all hues are turned by. */
    readonly turn?: number;
}
export interface ColorPickers {
    /** What a person types: "#rrggbb", "#rrggbbaa", "#rgb", or a space and its channels, "oklch 0.72 0.11 250" or
     * "hsl(200, 0.5, 0.6 / 0.8)". */
    parseColor(text: string): PaintColor;
    /** "oklch 0.72 0.11 250", with the alpha last when it is not 1. */
    formatColor(color: PaintColor): string;
    /** The space's name as scene documents have it: "oklch". */
    colorSpaceName(space: ColorSpace): string;
    parseColorSpace(name: string): ColorSpace;
    /** The channels of a space in their order. */
    colorChannels(space: ColorSpace): readonly ColorChannel[];
    /** How far apart two colors are in the light they give, 1 to 21: small text is read from 4.5, lines from 3. */
    colorContrast(a: Color, b: Color): number;
    /** That many colors for telling things apart, of one lightness and one chroma, and hues of which each halves the widest
     * gap left before it. More of them leave the first ones as they are. */
    colorsApart(count: number, options?: ColorsApartOptions): readonly Color[];
    /** The stock word, with its shorter forms after line breaks. */
    colorPickerWord(word: ColorPickerWord): string;
    decodeColorPickerIntent(intent: Intent): ColorPickerEvent;
}
/** Fill an ArgandColorPickerOptions record; its strings and palettes live as long as the arena. */
export declare function colorPickerOptions(arena: RawArena, picker: ColorPickerOptions): number;
export declare function colorPickerBindings(raw: RawAPI): ColorPickers;
export {};
