import type { Color, OffscreenFrame, Size, Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type CameraPose, type FlightPlan } from "./math.js";
import { type CellStars, type Twinkle } from "./twinkle.js";
type Failure = (code: number) => Error;
/** How backdrop layers are seen. Zero or omitted values are stock: a 60 degree horizontal field of view and
 * depths 0.1 to 1000. With a flight the camera moves by itself: every render samples the plan at
 * time - flightStartUs into the camera, and exposureUs earlier into the previous pose for trails, so a mounted
 * backdrop flies with no per-frame work; camera and previous are then not used. */
export interface BackdropView {
    readonly size: Size;
    readonly time?: bigint;
    readonly background?: Color;
    readonly camera?: CameraPose;
    readonly previous?: CameraPose;
    readonly fovDegrees?: number;
    readonly nearDepth?: number;
    readonly farDepth?: number;
    readonly flight?: FlightPlan;
    readonly flightStartUs?: bigint;
    readonly exposureUs?: bigint;
}
/** The stock star look as data. A star takes palette[floor(hue * length)] when a palette is given, else color
 * (omitted: a pale white); its alpha fades toward the layer's radius, scaled by its luminance, by alpha (zero: 1)
 * and by the twinkle, and as the twinkle rises the color moves toward peak. glyph (omitted: U+00B7) is for glyph
 * layers; a nonzero trailAlpha draws a trail when the view or the star has a previous position. */
export interface StarStyle {
    readonly color?: Color;
    readonly palette?: readonly Color[];
    readonly peak?: Color;
    readonly glyph?: string;
    readonly alpha?: number;
    readonly trailAlpha?: number;
    readonly twinkle?: Twinkle;
    /** Glyph layers: up to three glyphs for stars whose light reaches 0.45, 0.62 and 0.8, in place of glyph (an
     * omitted entry keeps the glyph below it), so near bright stars read as larger ones. */
    readonly glyphs?: readonly (string | undefined)[];
    /** The trail's alpha is trailAlpha times the star's light, so near stars streak and far ones barely do. */
    readonly trailByLight?: boolean;
}
/** Stars carried along velocity (world units a second) by the view's time and wrapped into the cube of
 * half-size wrap (zero: the layer's radius) around the camera; with trailUs each star reports where it was that
 * much earlier. */
export interface StarDrift {
    readonly velocity?: Vec3;
    readonly wrap?: number;
    readonly trailUs?: bigint;
}
/** A stock starfield with no callbacks. Zero values are stock: a cell size of 10, a radius of 100, one star per
 * cell. The layer's mix rules and dot tag are stock. */
export interface StarLayer {
    readonly kind: "stars";
    readonly source?: "lattice" | "list";
    readonly cellSize?: number;
    readonly radius?: number;
    readonly perCell?: number;
    readonly maxExtent?: number;
    readonly cull?: "sphere" | "cube";
    readonly mirrorZ?: boolean;
    readonly count?: number;
    readonly output?: "glyphs" | "dots";
    readonly trailLimit?: number;
    readonly style?: StarStyle;
    readonly drift?: StarDrift;
}
/** A cell layer drawing stock twinkling cells fixed to the screen. */
export interface CellStarsLayer {
    readonly kind: "cells";
    readonly stars?: CellStars;
}
export type BackdropLayer = StarLayer | CellStarsLayer;
/** Layers seen through a view. A zero repaintUs repaints a mounted backdrop 30 times a second when the view
 * flies or a layer twinkles or drifts, and otherwise only when the tree repaints it. */
export interface BackdropOptions {
    readonly layers: readonly BackdropLayer[];
    readonly view: BackdropView;
    readonly repaintUs?: bigint;
}
export interface Backdrops {
    /** Render the layers in order into a new owned frame of the view's size. */
    renderBackdrop(options: BackdropOptions): OffscreenFrame;
    /** Whether a render changes with time by itself: the view flies, a stock layer twinkles or a starfield drifts. */
    backdropAnimates(options: BackdropOptions): boolean;
}
/** An ArgandBackdropOptions record with every array it points at in arena, which must outlive every native read. */
export declare function writeBackdropOptions(arena: RawArena, options: BackdropOptions, failure: Failure): number;
export declare function backdropBindings(raw: RawAPI, failure: Failure, createFrame: (size: Size) => OffscreenFrame, frameHandle: (frame: OffscreenFrame, use: (handle: number) => void) => void): Backdrops;
export {};
