import type { Color, OffscreenFrame, Point, SampledCell, Size, Vec3 } from "./index.js";
import type { RawAPI } from "./raw.js";
import { samplingModes } from "./native.js";
type Sampling = typeof samplingModes[number];
export interface LayerTag {
    /** Zero draws but never owns a cell. Owners compete by priority, then depth. */
    readonly owner?: number;
    readonly role?: "fill" | "detail" | "blade";
    readonly priority?: number;
    readonly sampling?: Sampling;
}
export interface LayerFragment {
    readonly sample: Point;
    /** View distance; nearer is smaller. */
    readonly depth: number;
    readonly color: Color;
    readonly alpha: number;
    readonly tag?: LayerTag;
}
export interface LayerInk {
    readonly color: Color;
    readonly alpha: number;
    readonly tag?: LayerTag;
}
/** A pinhole or orthographic view onto the sample grid. */
export interface LayerCamera {
    readonly position: Vec3;
    readonly right: Vec3;
    readonly up: Vec3;
    readonly forward: Vec3;
    /** Sample coordinates of the view axis. */
    readonly center: {
        readonly x: number;
        readonly y: number;
    };
    readonly focal?: number;
    readonly scale?: number;
    readonly nearPlane?: number;
    readonly farPlane?: number;
    readonly orthographic?: boolean;
}
export interface LayerRasterOptions {
    readonly cells: Size;
    readonly layers?: number;
    readonly keptLayers?: number;
    readonly depthScale?: number;
    readonly mergeDepth?: number;
    readonly sampling?: Sampling;
}
export interface LayerRaster {
    /** Two by four samples per cell. */
    readonly samples: Size;
    clear(background: Color): void;
    background(sample: Point, color: Color): void;
    fragment(fragment: LayerFragment): void;
    /** The nearest stored fragment at a sample, quantized by depthScale. */
    nearest(sample: Point): {
        readonly depth: number;
        readonly tag: Required<LayerTag>;
    } | undefined;
    triangle(camera: LayerCamera, points: readonly [Vec3, Vec3, Vec3], ink: LayerInk): void;
    line(camera: LayerCamera, first: Vec3, last: Vec3, ink: LayerInk): void;
    /** A disc of world radius size. */
    point(camera: LayerCamera, point: Vec3, size: number, ink: LayerInk): void;
    cell(at: Point): SampledCell;
    /** Resolve the grid into a new owned frame. */
    frame(): OffscreenFrame;
    close(): void;
}
export interface LayerRasters {
    createLayerRaster(options: LayerRasterOptions): LayerRaster;
}
type Failure = (code: number) => Error;
export declare function layerRasterBindings(raw: RawAPI, failure: Failure, createFrame: (handle: number) => OffscreenFrame): LayerRasters;
export {};
