import type { Bounds, Color, PaintColor, Point, Size, Style, Tint, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";
/** The glyph styles by the number of their ARGAND_GLYPHS_ constant. "asDrawn" leaves each picture its own sampling; any
 * other takes the place of all of them. A part takes the styles it draws: a canvas "cell" to "hybrid", a backdrop's grid
 * "samples", "halfBlock", "halfColumns", "cell" and "dither", a tree "asDrawn" to "shapesSextants". */
export declare const glyphStyles: readonly ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille", "finest", "shapes", "glow", "shades", "shapesSextants", "hybrid", "halfColumns", "samples", "dither"];
export type GlyphStyle = typeof glyphStyles[number];
export declare function toU32(value: number): number;
export declare function toI32(value: number): number;
export declare function toI64(value: bigint): bigint;
export declare function toU64(value: bigint): bigint;
export declare function packedColor(color: Color): number;
export declare function pointerSlot(arena: RawArena, target: number): number;
export declare function boolSlot(arena: RawArena, value: boolean): number;
export declare function sizeSlot(arena: RawArena, count: number): number;
export declare function enumSlot(arena: RawArena, type: string, value: number): number;
/** A member that holds a double. */
export declare function setRealField(arena: RawArena, address: number, type: string, field: string, value: number): void;
export declare function realField(arena: RawArena, address: number, type: string, field: string): number;
/** A member that holds a text; it lives as long as the arena. */
export declare function setTextField(arena: RawArena, address: number, type: string, field: string, value: Utf8): void;
export declare function floatSlot(arena: RawArena, value: number): number;
export declare function timeSlot(arena: RawArena, value: bigint): number;
/** Copy a null-terminated string of the library's; null is "". */
export declare function readCString(arena: RawArena, address: number): string;
export declare function setNativeField(arena: RawArena, address: number, type: string, field: string, value: number | bigint): void;
export declare function nativeField(arena: RawArena, address: number, type: string, field: string, signed?: boolean): number;
export declare function nativeBounds(arena: RawArena, address: number): Bounds;
export declare function nativeCellPoint(arena: RawArena, address: number): Point;
export declare function writeCellPoint(arena: RawArena, address: number, point: Point): void;
export declare function cellPointSlot(arena: RawArena, point: Point): number;
export declare function nativeSize(arena: RawArena, address: number): Size;
export declare function writeNativeSize(arena: RawArena, address: number, size: Size): void;
export declare function writeNativeBounds(arena: RawArena, address: number, bounds: Bounds): void;
export declare function copyNativeValue(arena: RawArena, type: string, destination: number, source: number): void;
export declare function valueArray(arena: RawArena, type: string, count: number): number;
export declare function colorAt(data: DataView, address: number): Color;
export declare function writeCellStyle(arena: RawArena, address: number, style: Style): void;
export declare function readCellStyle(arena: RawArena, address: number): Style;
export declare function rgbaSlot(arena: RawArena, color: Color): number;
export declare function readRGBA(arena: RawArena, address: number): Color;
export declare function writePaintColor(arena: RawArena, address: number, color: PaintColor): void;
export declare function readPaintColor(arena: RawArena, address: number): PaintColor;
export declare function paintColorSlot(arena: RawArena, color: PaintColor): number;
/** What points; `unknown` is a host that cannot tell: a terminal sends fingers as it sends the mouse. */
export declare const PointerDevice: Readonly<{
    readonly unknown: 0;
    readonly mouse: 1;
    readonly finger: 2;
    readonly pen: 3;
}>;
/** What a host may know of a pointer beside where it is. */
export interface PointerDeviceInput {
    /** A PointerDevice. */
    readonly device?: number;
    /** How hard it is pressed, from 0 to 1. */
    readonly pressure?: number;
    /** How far it went since its last event, in cells and parts of one. */
    readonly way?: Point;
}
/** A field that is left out where it says nothing. */
export declare function nonzero<Name extends string>(name: Name, value: number): {
    readonly [key in Name]?: number;
};
export declare function writePointerDevice(arena: RawArena, address: number, input: PointerDeviceInput): void;
export declare function readPointerDevice(arena: RawArena, address: number): PointerDeviceInput;
/** A normalized key, text, paste or pointer event, as hosts deliver it to scenes, prompts and modal editors. */
export type HostEvent = {
    readonly kind: "key";
    readonly code: number;
    readonly modifiers?: number;
    readonly state?: number;
    readonly text?: Utf8;
    readonly place?: number;
} | {
    readonly kind: "text" | "paste";
    readonly text: Utf8;
} | {
    readonly kind: "pointerDown" | "pointerMove" | "pointerUp";
    readonly pointer: bigint;
    readonly at?: Point;
    readonly button?: number;
    readonly pressed?: number;
    readonly modifiers?: number;
} & PointerDeviceInput | {
    readonly kind: "wheel";
    readonly at: Point;
    readonly dx: number;
    readonly dy: number;
    readonly modifiers?: number;
    /** dx and dy are cells to scroll by, as a finger went, and not notches of a wheel. */ readonly cells?: boolean;
}
/** What a menu asks of the focus. Consumed when something was selected, or could be. */
 | {
    readonly kind: "copy" | "cut" | "selectAll";
};
/** Write an ArgandEvent at address; returns the key's associated text. */
export declare function writeEvent(arena: RawArena, event: number, at: bigint, input: HostEvent): Utf8;
/** A color mixed in at alpha (ArgandTint). */
export declare function writeTint(arena: RawArena, address: number, tint: Tint | undefined): void;
/** An index, or nothing: C has UINT32_MAX for that. */
export declare const noIndex = 4294967295;
export declare function indexOr(value: number): number | undefined;
export declare function toIndex(value: number | undefined): number;
