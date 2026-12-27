import type { Bounds, Color, ImageView, OffscreenFrame, Point, Size } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type GlyphStyle } from "./native.js";
declare const formats: readonly ["unknown", "pixels", "png", "jpeg", "gif", "frames"];
/** The kind of file a picture was read from. "frames" is several still files played one after the other. */
export type PictureFormat = typeof formats[number];
declare const fits: readonly ["contain", "cover", "stretch", "none"];
/** "contain" shows all of it, "cover" fills the box and cuts what is over, "stretch" fills it out of shape, "none" is the
 * picture's own size, eight pixels to a column. */
export type PictureFit = typeof fits[number];
declare const plays: readonly ["asFile", "forever", "once", "still"];
/** How a moving picture plays; "still" shows the frame that paint names. */
export type PicturePlay = typeof plays[number];
/** What a file may ask for. Zero, or absent, is stock: 16,384 pixels on a side, 40,000,000 in a frame, 10,000 frames,
 * 1,000,000,000 pixels drawn by all frames and 64 MiB of decoded frames kept. */
export interface PictureLimits {
    readonly side?: number;
    readonly frames?: number;
    readonly pixels?: bigint;
    readonly allPixels?: bigint;
    readonly cacheBytes?: number;
}
/** What a file says it is. After a success reason is empty, or says what is missing from a damaged file that still shows. */
export interface PictureReport {
    readonly format: PictureFormat;
    readonly width: number;
    readonly height: number;
    readonly frames: number;
    readonly reason: string;
}
/** A file that was refused. The message is the reason in one sentence, and report how far it was read. */
export declare class PictureError extends Error {
    readonly code: number;
    readonly report: PictureReport;
    constructor(code: number, report: PictureReport, native: Error);
}
export interface PictureInfo {
    readonly id: bigint;
    readonly format: PictureFormat;
    readonly width: number;
    readonly height: number;
    readonly frames: number;
    /** Zero plays for ever. */
    readonly loops: number;
    readonly durationUs: bigint;
    readonly transparent: boolean;
}
/** How a picture sits in its box: whole, in the middle, opaque and smooth where nothing is said. */
export interface PictureLook {
    readonly fit?: PictureFit;
    /** From -1, left or top, to 1. */
    readonly alignX?: number;
    readonly alignY?: number;
    /** The part shown, in shares of the picture's size. A width or height of zero reaches the far edge. */
    readonly crop?: {
        readonly x?: number;
        readonly y?: number;
        readonly width?: number;
        readonly height?: number;
    };
    /** 0 opaque to 1 clear. */
    readonly transparency?: number;
    /** Whole pixels when enlarged, for pixel art. */
    readonly nearest?: boolean;
}
export interface PicturePaint {
    readonly frame?: number;
    readonly look?: PictureLook;
    /** "asDrawn" is quadrants. The tree's own glyph style comes first. */
    readonly sampling?: GlyphStyle;
    /** Keep it characters also where the terminal has pixels. */
    readonly characters?: boolean;
}
export interface PictureViewOptions {
    /** Nothing but the background is drawn without one. The tree holds the picture, so it may be closed. */
    readonly picture?: Picture;
    readonly paint?: PicturePaint;
    readonly background?: Color;
    readonly play?: PicturePlay;
    /** 1 where nothing is said. */
    readonly speed?: number;
    readonly startUs?: bigint;
    /** The picture's own size where nothing is said. With one side zero the other keeps its shape. */
    readonly preferred?: Size;
}
export interface PictureDraw {
    readonly frame?: number;
    readonly look?: PictureLook;
    /** The box in cells, and the pixels of a cell. */
    readonly box: Size;
    readonly cell: Size;
    /** The part to draw, in pixels from the box's top left; all of it where nothing is said. */
    readonly area?: Bounds;
}
/** A still or moving picture. Close it when finished; what shows it keeps it. */
export interface Picture {
    readonly info: PictureInfo;
    /** What was said of its file; undefined for one made of pixels. */
    readonly report: PictureReport | undefined;
    /** The frame shown this long after the start, and how long until the next; zero when none follows. */
    playAt(elapsedUs: bigint, play?: PicturePlay, speed?: number): {
        readonly frame: number;
        readonly remainingUs: bigint;
    };
    /** The straight RGBA bytes of a frame, row by row, as an ImageData of a page takes them. */
    pixels(frame?: number): Uint8ClampedArray<ArrayBuffer>;
    /** The straight RGBA bytes of a box of cells. Where the picture does not reach they are clear. */
    draw(draw: PictureDraw): Uint8ClampedArray<ArrayBuffer>;
    close(): void;
}
/** The part of a picture that a cell shows: picture.draw(place) draws the whole box, and tile times cell is where this
 * cell lies in it. The caller owns the picture and closes it. */
export interface PicturePlace {
    readonly picture: Picture;
    readonly frame: number;
    readonly look: PictureLook;
    readonly box: Size;
    readonly cell: Size;
    readonly tile: Point;
    /** What is seen through it, clear where it is opaque. */
    readonly ground: Color;
}
export interface Pictures {
    /** Read a PNG, JPEG or GIF file. One that is none, or over a limit, is a PictureError. */
    decodePicture(file: Uint8Array, limits?: PictureLimits): Picture;
    /** A moving picture of still files of one size. A duration of zero is 100 ms, and zero loops play it for ever. */
    decodePictureFrames(frames: readonly {
        readonly bytes: Uint8Array;
        readonly durationUs?: bigint;
    }[], loops?: number, limits?: PictureLimits): Picture;
    pictureFromPixels(image: ImageView): Picture;
    sniffPicture(file: Uint8Array): PictureFormat;
    /** The cells of a picture at its own size or, with columns, the rows that keep its shape at that width. Without a cell
     * it is eight by sixteen pixels. */
    pictureCells(width: number, height: number, cell?: Size, columns?: number): Size;
}
type Failure = (code: number) => Error;
/** The handle of a picture of this module that is not closed. */
export declare function pictureHandle(raw: RawAPI, picture: Picture, failure: Failure): number;
export declare function picturePaint(arena: RawArena, paint: PicturePaint, failure: Failure): number;
export declare function pictureView(raw: RawAPI, arena: RawArena, options: PictureViewOptions, failure: Failure): number;
/** The picture that a cell of a frame shows. The frame's address is in the slot. */
export declare function readPicture(raw: RawAPI, arena: RawArena, frame: number, at: Point, failure: Failure): PicturePlace | undefined;
/** A copy of the frame whose address is in the slot, links and pictures with it. */
export declare function copyFrame(arena: RawArena, frame: number, own: (handle: number) => OffscreenFrame): OffscreenFrame;
export declare function treeCellPixels(arena: RawArena, tree: number): Size;
export declare function setTreeCellPixels(arena: RawArena, tree: number, cell: Size): void;
export declare function pictureBindings(raw: RawAPI, failure: Failure, image: (arena: RawArena, image: ImageView) => number): Pictures;
export {};
