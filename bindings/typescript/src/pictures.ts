import type { Bounds, Color, ImageView, OffscreenFrame, Point, Size } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { floatSlot, glyphStyles, nativeCellPoint, nativeField, nativeSize, packedColor, pointerSlot, readCString, readRGBA, setNativeField,
  timeSlot, toU32, toU64, writeCellPoint, writeNativeBounds, writeNativeSize, type GlyphStyle } from "./native.js";

/* Pictures from PNG, JPEG and GIF files (<argand/picture.h>, <argand/picture_view.h>). */

const formats = ["unknown", "pixels", "png", "jpeg", "gif", "frames"] as const;
/** The kind of file a picture was read from. "frames" is several still files played one after the other. */
export type PictureFormat = typeof formats[number];
const fits = ["contain", "cover", "stretch", "none"] as const;
/** "contain" shows all of it, "cover" fills the box and cuts what is over, "stretch" fills it out of shape, "none" is the
 * picture's own size, eight pixels to a column. */
export type PictureFit = typeof fits[number];
const plays = ["asFile", "forever", "once", "still"] as const;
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
export class PictureError extends Error {
  constructor(readonly code: number, readonly report: PictureReport, native: Error) {
    super(report.reason || native.message, { cause: native });
    this.name = "PictureError";
  }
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
  readonly crop?: { readonly x?: number; readonly y?: number; readonly width?: number; readonly height?: number };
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
  playAt(elapsedUs: bigint, play?: PicturePlay, speed?: number): { readonly frame: number; readonly remainingUs: bigint };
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
  decodePictureFrames(frames: readonly { readonly bytes: Uint8Array; readonly durationUs?: bigint }[], loops?: number,
    limits?: PictureLimits): Picture;
  pictureFromPixels(image: ImageView): Picture;
  sniffPicture(file: Uint8Array): PictureFormat;
  /** The cells of a picture at its own size or, with columns, the rows that keep its shape at that width. Without a cell
   * it is eight by sixteen pixels. */
  pictureCells(width: number, height: number, cell?: Size, columns?: number): Size;
}

type Failure = (code: number) => Error;
const live = new WeakMap<Picture, { readonly raw: RawAPI; readonly handle: () => number }>();

function named<T extends string>(names: readonly T[], value: T, failure: Failure): number {
  const at = names.indexOf(value);
  if (at < 0) throw failure(1);
  return at;
}

function writeLook(arena: RawArena, address: number, look: PictureLook, failure: Failure): void {
  const type = "ArgandPictureLook", real = (field: string, value: number) => arena.setFloat64(address + arena.api.field(type, field).offset, value);
  setNativeField(arena, address, type, "fit", named(fits, look.fit ?? "contain", failure));
  real("align_x", look.alignX ?? 0);
  real("align_y", look.alignY ?? 0);
  real("transparency", look.transparency ?? 0);
  setNativeField(arena, address, type, "nearest", look.nearest ? 1 : 0);
  const crop = address + arena.api.field(type, "crop").offset;
  for (const side of ["x", "y", "width", "height"] as const) arena.setFloat64(crop + arena.api.field("ArgandPictureCrop", side).offset, look.crop?.[side] ?? 0);
}

function readLook(arena: RawArena, address: number): PictureLook {
  const type = "ArgandPictureLook", crop = address + arena.api.field(type, "crop").offset;
  const real = (field: string) => arena.float64(address + arena.api.field(type, field).offset);
  const share = (field: string) => arena.float64(crop + arena.api.field("ArgandPictureCrop", field).offset);
  return { fit: fits[nativeField(arena, address, type, "fit")], alignX: real("align_x"), alignY: real("align_y"),
    crop: { x: share("x"), y: share("y"), width: share("width"), height: share("height") }, transparency: real("transparency"),
    nearest: nativeField(arena, address, type, "nearest") !== 0 };
}

function writePaint(arena: RawArena, address: number, paint: PicturePaint, failure: Failure): void {
  const type = "ArgandPicturePaint";
  setNativeField(arena, address, type, "frame", toU32(paint.frame ?? 0));
  setNativeField(arena, address, type, "sampling", named(glyphStyles, paint.sampling ?? "asDrawn", failure));
  setNativeField(arena, address, type, "characters", paint.characters ? 1 : 0);
  writeLook(arena, address + arena.api.field(type, "look").offset, paint.look ?? {}, failure);
}

/** The handle of a picture of this module that is not closed. */
export function pictureHandle(raw: RawAPI, picture: Picture, failure: Failure): number {
  const found = live.get(picture);
  if (!found || found.raw !== raw) throw failure(1);
  return found.handle();
}

export function picturePaint(arena: RawArena, paint: PicturePaint, failure: Failure): number {
  const address = arena.value("ArgandPicturePaint");
  writePaint(arena, address, paint, failure);
  return pointerSlot(arena, address);
}

export function pictureView(raw: RawAPI, arena: RawArena, options: PictureViewOptions, failure: Failure): number {
  const type = "ArgandPictureViewOptions", address = arena.value(type);
  if (options.picture) setNativeField(arena, address, type, "picture", pictureHandle(raw, options.picture, failure));
  writePaint(arena, address + arena.api.field(type, "paint").offset, options.paint ?? {}, failure);
  if (options.background) setNativeField(arena, address, type, "background", packedColor(options.background));
  setNativeField(arena, address, type, "play", named(plays, options.play ?? "asFile", failure));
  arena.setFloat64(address + arena.api.field(type, "speed").offset, options.speed ?? 1);
  setNativeField(arena, address, type, "start_us", toU64(options.startUs ?? 0n));
  if (options.preferred) writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, options.preferred);
  return pointerSlot(arena, address);
}

function ownPicture(raw: RawAPI, address: number, failure: Failure, report?: PictureReport): Picture {
  let native = address;
  const handle = () => {
    if (!native) throw failure(5);
    return native;
  };
  const picture: Picture = Object.freeze<Picture>({
    report,
    get info() {
      return raw.withArena(arena => {
        const type = "ArgandPictureInfo", out = arena.call("argand_picture_info", pointerSlot(arena, handle()));
        const big = (name: string) => arena.unsigned(out + arena.api.field(type, name).offset, 8);
        return { id: big("id"), format: formats[nativeField(arena, out, type, "format")], width: nativeField(arena, out, type, "width"),
          height: nativeField(arena, out, type, "height"), frames: nativeField(arena, out, type, "frames"),
          loops: nativeField(arena, out, type, "loops"), durationUs: big("duration_us"), transparent: nativeField(arena, out, type, "transparent") !== 0 };
      });
    },
    playAt(elapsedUs, play = "asFile", speed = 1) {
      return raw.withArena(arena => {
        const way = arena.value("ArgandPicturePlay"), frame = arena.value("uint32_t"), remaining = arena.value("ArgandTimeUs");
        arena.setUnsigned(way, arena.api.size("ArgandPicturePlay"), BigInt(named(plays, play, failure)));
        arena.result("argand_picture_play", pointerSlot(arena, handle()), way, floatSlot(arena, speed), timeSlot(arena, elapsedUs),
          pointerSlot(arena, frame), pointerSlot(arena, remaining));
        return { frame: Number(arena.unsigned(frame, 4)), remainingUs: arena.unsigned(remaining, 8) };
      });
    },
    pixels(frame = 0) {
      return raw.withArena(arena => {
        const type = "ArgandImageView", out = arena.value(type), at = arena.value("uint32_t");
        arena.setUnsigned(at, 4, BigInt(toU32(frame)));
        arena.result("argand_picture_pixels", pointerSlot(arena, handle()), at, pointerSlot(arena, out));
        const { columns, rows } = nativeSize(arena, out + arena.api.field(type, "size").offset);
        const pixels = nativeField(arena, out, type, "pixels"), stride = nativeField(arena, out, type, "stride");
        const copy = new Uint8ClampedArray(columns * rows * 4);
        for (let row = 0; row < rows; row++) copy.set(arena.read(pixels + row * stride * 4, columns * 4), row * columns * 4);
        return copy;
      });
    },
    draw({ frame = 0, look = {}, box, cell, area = { origin: { x: 0, y: 0 }, size: { columns: box.columns * cell.columns, rows: box.rows * cell.rows } } }) {
      const width = toU32(area.size.columns), count = width * toU32(area.size.rows);
      if (count > 1 << 28) throw failure(2);
      return raw.withArena(arena => {
        const type = "ArgandPictureDraw", record = arena.value(type), at = (name: string) => record + arena.api.field(type, name).offset;
        const size = (value: number) => {
          const slot = arena.value("size_t");
          arena.setUnsigned(slot, arena.api.size("size_t"), BigInt(value));
          return slot;
        };
        setNativeField(arena, record, type, "frame", toU32(frame));
        writeLook(arena, at("look"), look, failure);
        writeNativeSize(arena, at("box"), box);
        writeNativeSize(arena, at("cell"), cell);
        writeNativeBounds(arena, at("area"), area);
        const out = count ? arena.allocate(count * 4) : 0;
        arena.result("argand_picture_draw", pointerSlot(arena, handle()), pointerSlot(arena, record), pointerSlot(arena, out), size(width), size(count));
        const copy = new Uint8ClampedArray(count * 4);
        if (count) copy.set(arena.read(out, count * 4));
        return copy;
      });
    },
    close() {
      if (!native) return;
      const last = native;
      native = 0;
      raw.withArena(arena => arena.call("argand_picture_release", pointerSlot(arena, last)));
    },
  });
  live.set(picture, { raw, handle });
  return picture;
}

/** The picture that a cell of a frame shows. The frame's address is in the slot. */
export function readPicture(raw: RawAPI, arena: RawArena, frame: number, at: Point, failure: Failure): PicturePlace | undefined {
  const type = "ArgandPicturePlace", out = arena.value(type), point = arena.value("ArgandCellPoint");
  const field = (name: string) => out + arena.api.field(type, name).offset;
  writeCellPoint(arena, point, at);
  if (!arena.unsigned(arena.call("argand_frame_picture", frame, point, pointerSlot(arena, out)), arena.api.size("_Bool"))) return undefined;
  const picture = arena.pointer(arena.call("argand_picture_retain", pointerSlot(arena, nativeField(arena, out, type, "picture"))));
  return { picture: ownPicture(raw, picture, failure), frame: nativeField(arena, out, type, "frame"), look: readLook(arena, field("look")),
    box: nativeSize(arena, field("box")), cell: nativeSize(arena, field("cell")), tile: nativeCellPoint(arena, field("tile")),
    ground: readRGBA(arena, field("ground")) };
}

/** A copy of the frame whose address is in the slot, links and pictures with it. */
export function copyFrame(arena: RawArena, frame: number, own: (handle: number) => OffscreenFrame): OffscreenFrame {
  const out = arena.value("pointer");
  arena.result("argand_frame_copy", pointerSlot(arena, 0), frame, pointerSlot(arena, out));
  return own(arena.pointer(out));
}

export function treeCellPixels(arena: RawArena, tree: number): Size {
  return nativeSize(arena, arena.call("argand_tree_cell_pixels", tree));
}

export function setTreeCellPixels(arena: RawArena, tree: number, cell: Size): void {
  const size = arena.value("ArgandCellSize");
  writeNativeSize(arena, size, cell);
  arena.result("argand_tree_set_cell_pixels", tree, size);
}

export function pictureBindings(raw: RawAPI, failure: Failure, image: (arena: RawArena, image: ImageView) => number): Pictures {
  function read(limits: PictureLimits, call: (arena: RawArena, limits: number, allocator: number, out: number, report: number) => void): Picture {
    return raw.withArena(arena => {
      const type = "ArgandPictureLimits", bounds = arena.value(type), out = arena.value("pointer");
      setNativeField(arena, bounds, type, "side", toU32(limits.side ?? 0));
      setNativeField(arena, bounds, type, "frames", toU32(limits.frames ?? 0));
      setNativeField(arena, bounds, type, "pixels", toU64(limits.pixels ?? 0n));
      setNativeField(arena, bounds, type, "all_pixels", toU64(limits.allPixels ?? 0n));
      setNativeField(arena, bounds, type, "cache_bytes", toU32(limits.cacheBytes ?? 0));
      const record = "ArgandPictureReport", said = arena.value(record);
      const report = (): PictureReport => ({ format: formats[nativeField(arena, said, record, "format")], width: nativeField(arena, said, record, "width"),
        height: nativeField(arena, said, record, "height"), frames: nativeField(arena, said, record, "frames"),
        reason: readCString(arena, said + arena.api.field(record, "reason").offset) });
      try {
        call(arena, pointerSlot(arena, bounds), pointerSlot(arena, 0), pointerSlot(arena, out), pointerSlot(arena, said));
      } catch (cause) {
        const code = (cause as { code?: number }).code;
        if (!(cause instanceof Error) || typeof code !== "number") throw cause;
        throw new PictureError(code, report(), cause);
      }
      return ownPicture(raw, arena.pointer(out), failure, report());
    });
  }
  return Object.freeze<Pictures>({
    decodePicture(file, limits = {}) {
      return read(limits, (arena, bounds, allocator, out, report) =>
        arena.result("argand_picture_decode", arena.byteView(file), bounds, allocator, out, report));
    },
    decodePictureFrames(frames, loops = 0, limits = {}) {
      return read(limits, (arena, bounds, allocator, out, report) => {
        const type = "ArgandPictureFrame", step = arena.api.size(type), list = frames.length ? arena.allocate(frames.length * step) : 0;
        frames.forEach(({ bytes, durationUs = 0n }, index) => {
          const at = list + index * step;
          arena.write(at + arena.api.field(type, "bytes").offset, arena.read(arena.byteView(bytes), arena.api.size("ArgandByteView")));
          setNativeField(arena, at, type, "duration_us", toU64(durationUs));
        });
        const count = arena.value("size_t"), times = arena.value("uint32_t");
        arena.setUnsigned(count, arena.api.size("size_t"), BigInt(frames.length));
        arena.setUnsigned(times, 4, BigInt(toU32(loops)));
        arena.result("argand_picture_decode_frames", pointerSlot(arena, list), count, times, bounds, allocator, out, report);
      });
    },
    pictureFromPixels(pixels) {
      return raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_picture_from_pixels", image(arena, pixels), pointerSlot(arena, 0), pointerSlot(arena, out));
        return ownPicture(raw, arena.pointer(out), failure);
      });
    },
    sniffPicture(file) {
      return raw.withArena(arena => formats[Number(arena.unsigned(arena.call("argand_picture_sniff", arena.byteView(file)),
        arena.api.size("ArgandPictureFormat")))]);
    },
    pictureCells(width, height, cell = { columns: 0, rows: 0 }, columns = 0) {
      return raw.withArena(arena => {
        const number = (value: number) => {
          const slot = arena.value("uint32_t");
          arena.setUnsigned(slot, 4, BigInt(toU32(value)));
          return slot;
        };
        const size = arena.value("ArgandCellSize");
        writeNativeSize(arena, size, cell);
        return nativeSize(arena, arena.call("argand_picture_cells", number(width), number(height), size, number(columns)));
      });
    },
  });
}
