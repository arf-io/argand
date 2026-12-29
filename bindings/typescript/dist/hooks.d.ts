import type { Bounds, Color, Motion, Paint, Point, Size, Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena, RawCallbackFrame, RawCallbacks } from "./raw.js";
/** One glyph a component is about to write. Positions are component-local. */
export interface PaintCell {
    readonly lead: Point;
    readonly glyph: string;
    readonly columns: number;
    readonly style: Style;
    readonly assigned: Size;
    readonly now: bigint;
    readonly motion: Motion;
    /** Glyphs the component offered before this one in this paint. */
    readonly sequence: number;
}
export interface PaintCellChange {
    readonly lead?: Point;
    readonly glyph?: Utf8;
    readonly columns?: number;
    readonly style?: Style;
}
/** One background fill a component is about to write. */
export interface PaintFillCell {
    readonly bounds: Bounds;
    readonly color: Color;
    readonly assigned: Size;
    readonly now: bigint;
    readonly motion: Motion;
}
export interface PaintFillChange {
    readonly bounds?: Bounds;
    readonly color?: Color;
}
/** One cell a glyph or fill is about to change, for a hook that composites by its own rule. */
export interface PaintBlendCell {
    readonly lead: Point;
    readonly fill: boolean;
    readonly beneathGlyph: string;
    readonly beneath: Style;
    readonly glyph: string;
    readonly style: Style;
    readonly assigned: Size;
    readonly now: bigint;
    readonly motion: Motion;
}
/** What the cell keeps. An omitted member keeps the value as written; an empty glyph clears it. */
export interface PaintBlendResult {
    readonly glyph?: Utf8;
    readonly style?: Style;
}
/**
 * Every member is optional. Callbacks run synchronously during publication;
 * return a change, `false` to drop the glyph or fill, or nothing to keep it.
 * A thrown cause fails the frame and reaches the publishing call in `CallError`.
 */
export interface PaintHook {
    glyph?(cell: PaintCell): PaintCellChange | false | undefined | void;
    fill?(fill: PaintFillCell): PaintFillChange | false | undefined | void;
    /** Paint beneath the component's own output. */
    before?(paint: Paint, assigned: Size): void;
    /** Paint above it. */
    after?(paint: Paint, assigned: Size): void;
    /** Decide the glyph and colors of every cell the component writes. */
    blend?(cell: PaintBlendCell): PaintBlendResult | undefined | void;
    /** Skip the component's own paint, leaving before and after. */
    readonly replace?: boolean;
    /** Repaint on this cadence under full motion. */
    readonly repaintUs?: bigint;
}
export type HookPhase = "paintHook" | "shade" | "digitsInk" | "digitsCell" | "plotInk" | "plotTurn" | "postProcess" | "surfaceTap" | "fragmentBlend" | "depositExpired" | "simulationView" | "caretStyle" | "promptInk" | "modalExecute" | "frameColorMap" | "mixRule" | "statusInk" | "sceneOp" | "sceneCallback" | "modelShade" | "segmentInk" | "shaderPainter" | "focusReveal";
export interface HookHost {
    readonly raw: RawAPI;
    fail(phase: HookPhase, cause: unknown): void;
    paint(context: number, borrow: () => void): Paint;
    isolate<T>(call: () => T): T;
}
export declare function motionOf(code: number): Motion;
export declare function readByteView(arena: RawArena, address: number): string;
/**
 * Interned UTF-8 that outlives the callback that produced it: C copies
 * replacement bytes after the callback returns.
 */
export declare class LastingBytes {
    #private;
    constructor(api: RawAPI);
    /** Write a counted view of value into the ArgandByteView at address in arena. */
    view(arena: RawArena, address: number, value: Utf8): void;
    close(): void;
}
/** A native callback registration and the storage its results borrow. */
export declare class Registration {
    readonly callbacks?: RawCallbacks | undefined;
    readonly bytes?: LastingBytes | undefined;
    readonly parts: readonly Registration[];
    readonly storage?: RawArena | undefined;
    readonly release?: (() => void) | undefined;
    constructor(callbacks?: RawCallbacks | undefined, bytes?: LastingBytes | undefined, parts?: readonly Registration[], storage?: RawArena | undefined, release?: (() => void) | undefined);
    close(): void;
}
/** Copy the record behind pointer argument index, edit it, and write it back. */
export declare function editArgument(frame: RawCallbackFrame, index: number, type: string, edit: (copy: number) => void): void;
export declare function pointedRecord(frame: RawCallbackFrame, index: number): number;
export declare function writeFalse(frame: RawCallbackFrame, index: number): void;
export declare function failStatus(frame: RawCallbackFrame, code?: number): undefined;
/** Run a host callback; a thrown cause is recorded and the native call sees CALLBACK_FAILED. */
export declare function guarded(host: HookHost, phase: HookPhase, frame: RawCallbackFrame, work: () => void): undefined;
/** Register the hook's callbacks and fill an ArgandPaintHook record at address. */
export declare function paintHookRecord(host: HookHost, arena: RawArena, address: number, hook: PaintHook): Registration;
/** One glyph written through a tapped view. Positions are relative to the tap's origin. */
export interface SurfaceTapGlyph {
    readonly position: Point;
    readonly glyph: string;
    readonly columns: number;
    readonly style: Style;
    readonly owner: bigint;
}
export interface SurfaceTapFill {
    readonly bounds: Bounds;
    readonly color: Color;
    readonly owner: bigint;
}
export interface SurfaceTapBlend {
    readonly position: Point;
    readonly fill: boolean;
    readonly beneathGlyph: string;
    readonly beneath: Style;
    readonly glyph: string;
    readonly style: Style;
    readonly owner: bigint;
}
/** Offered every glyph and fill written through a view or any view derived from it. */
export interface SurfaceTap {
    glyph?(glyph: SurfaceTapGlyph): {
        readonly position?: Point;
        readonly glyph?: Utf8;
        readonly columns?: number;
        readonly style?: Style;
    } | false | undefined | void;
    fill?(fill: SurfaceTapFill): {
        readonly bounds?: Bounds;
        readonly color?: Color;
    } | false | undefined | void;
    /** Replace the stock compositing: decide what each cell keeps. */
    blend?(cell: SurfaceTapBlend): PaintBlendResult | undefined | void;
    /** A frame position the offered positions are relative to. */
    readonly origin?: Point;
}
/** Register a tap's callbacks and fill an ArgandSurfaceTap record at address. */
export declare function surfaceTapRecord(host: HookHost, arena: RawArena, address: number, tap: SurfaceTap): Registration;
/** One drawn cell as a shade reads and writes it. An empty glyph is background only. */
export interface ShadeCell {
    readonly glyph: string;
    readonly columns: number;
    readonly style: Style;
}
export interface ShadeSample {
    /** Region-local. */
    readonly position: Point;
    readonly size: Size;
    readonly now: bigint;
    readonly motion: Motion;
    /** The cell as drawn so far. */
    readonly below: ShadeCell;
    /** The same cell in its target. */
    readonly cell: Point;
}
/**
 * The one per-cell callback (ArgandCellShade): rewrite a cell from what is beneath it.
 * Return the new cell, a partial change, `false` to leave it, or nothing to keep below.
 */
export type CellShade = (sample: ShadeSample) => Partial<ShadeCell> | false | undefined | void;
export interface ShadeFunction {
    readonly function: number;
    readonly context: number;
    readonly registration: Registration;
}
/** Register a shade and return its native function and context. */
export declare function cellShade(host: HookHost, shade: CellShade, phase?: HookPhase): ShadeFunction;
/** One colour of a finished frame offered to a colour map. */
export interface FrameColor {
    readonly cell: Point;
    /** Otherwise the cell's background. */
    readonly foreground: boolean;
    readonly color: Color;
}
export type FrameColorMap = (color: FrameColor) => Color | undefined | void;
/** A frame lent to a callback: readable and writable until the callback returns. */
export interface LentFrame {
    readonly size: Size;
    cell(at: Point): {
        readonly glyph: string;
        readonly columns: number;
        readonly style: Style;
        readonly owner: bigint;
        /** The address the glyph leads to, "" for none. */
        readonly link: string;
        /** How the glyph's letters look, Letters together. */
        readonly letters: number;
    };
    /** What is written from here on leads to an address, until the next call; "" ends it. */
    link(address: Utf8): void;
    /** What is written from here on has these Letters, until the next call; zero is plain again. */
    letters(letters: number): void;
    setGlyph(at: Point, glyph: Utf8, columns: number, style: Style, owner?: bigint): void;
    clearGlyph(at: Point): void;
    /** Rewrite every foreground and background through map; a thrown cause leaves the frame as it was. */
    mapColors(map: FrameColorMap): void;
}
/** Run argand_frame_map_colors on a frame with a host map; failures are collected for the caller. */
export declare function mapFrameColors(raw: RawAPI, arena: RawArena, frame: number, map: FrameColorMap, fail: (cause: unknown) => void): void;
/** A view of a native frame while live() holds. */
export declare function lendFrame(raw: RawAPI, frame: number, live: () => void, fail: (cause: unknown) => void): LentFrame;
/** A tree post-process: the callback receives the painted frame before it is published. */
export declare function postProcessCallbacks(host: HookHost, process: (frame: LentFrame, now: bigint, motion: Motion) => void): RawCallbacks;
