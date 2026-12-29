import type { Bounds, Color, Motion, Paint, Point, Size, Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena, RawCallbackFrame, RawCallbacks } from "./raw.js";
import { boolSlot, nativeBounds, nativeCellPoint, nativeField, nativeSize, packedColor, readCellStyle, readRGBA,
  setNativeField, toU32, toU64, writeCellPoint, writeCellStyle, writeNativeBounds } from "./native.js";

/* Paint hooks (<argand/paint.h>): TypeScript callbacks that restyle,
 * augment or replace what one mounted node draws. */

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

export type HookPhase = "paintHook" | "shade" | "digitsInk" | "digitsCell" | "plotInk" | "plotTurn"
  | "postProcess" | "surfaceTap" | "fragmentBlend" | "depositExpired" | "simulationView" | "caretStyle" | "promptInk" | "modalExecute" | "frameColorMap" | "mixRule" | "statusInk" | "sceneOp" | "sceneCallback" | "modelShade" | "segmentInk"
  | "shaderPainter" | "focusReveal";

export interface HookHost {
  readonly raw: RawAPI;
  fail(phase: HookPhase, cause: unknown): void;
  paint(context: number, borrow: () => void): Paint;
  isolate<T>(call: () => T): T;
}

const decoder = new TextDecoder();
const encoder = new TextEncoder();

export function motionOf(code: number): Motion {
  return code === 0 ? "full" : "reduced";
}

export function readByteView(arena: RawArena, address: number): string {
  const count = nativeField(arena, address, "ArgandByteView", "count");
  if (count === 0) return "";
  return decoder.decode(arena.read(nativeField(arena, address, "ArgandByteView", "data"), count));
}

/**
 * Interned UTF-8 that outlives the callback that produced it: C copies
 * replacement bytes after the callback returns.
 */
export class LastingBytes {
  readonly #arena: RawArena;
  readonly #bytes = new Map<string, number>();

  constructor(api: RawAPI) {
    this.#arena = api.openArena();
  }

  /** Write a counted view of value into the ArgandByteView at address in arena. */
  view(arena: RawArena, address: number, value: Utf8): void {
    const bytes = typeof value === "string" ? encoder.encode(value) : value;
    const key = typeof value === "string" ? value : `\u0000${Array.from(bytes).join(",")}`;
    let data = this.#bytes.get(key);
    if (data === undefined && bytes.length) {
      data = this.#arena.allocate(bytes.length);
      this.#arena.write(data, bytes);
      this.#bytes.set(key, data);
    }
    setNativeField(arena, address, "ArgandByteView", "data", data ?? 0);
    setNativeField(arena, address, "ArgandByteView", "count", bytes.length);
  }

  close(): void {
    this.#arena.close();
    this.#bytes.clear();
  }
}

/** A native callback registration and the storage its results borrow. */
export class Registration {
  constructor(readonly callbacks?: RawCallbacks, readonly bytes?: LastingBytes,
    readonly parts: readonly Registration[] = [], readonly storage?: RawArena, readonly release?: () => void) {}

  close(): void {
    this.callbacks?.close();
    this.bytes?.close();
    for (const part of this.parts) part.close();
    this.storage?.close();
    this.release?.();
  }
}

/** Copy the record behind pointer argument index, edit it, and write it back. */
export function editArgument(frame: RawCallbackFrame, index: number, type: string, edit: (copy: number) => void): void {
  const arena = frame.arena;
  const target = arena.pointer(frame.argument(index));
  const copy = arena.value(type);
  arena.write(copy, arena.read(target, arena.api.size(type)));
  edit(copy);
  frame.writeOutput(index, copy, arena.api.size(type));
}

export function pointedRecord(frame: RawCallbackFrame, index: number): number {
  return frame.arena.pointer(frame.argument(index));
}

export function writeFalse(frame: RawCallbackFrame, index: number): void {
  frame.writeOutput(index, boolSlot(frame.arena, false), frame.arena.api.size("_Bool"));
}

export function failStatus(frame: RawCallbackFrame, code = 9): undefined {
  const arena = frame.arena;
  const result = arena.value("ArgandResult");
  arena.setUnsigned(result, arena.api.size("ArgandResult"), BigInt(code));
  return frame.returnValue(result);
}

/** Run a host callback; a thrown cause is recorded and the native call sees CALLBACK_FAILED. */
export function guarded(host: HookHost, phase: HookPhase, frame: RawCallbackFrame, work: () => void): undefined {
  try {
    host.isolate(work);
    return undefined;
  } catch (cause) {
    host.fail(phase, cause);
    return failStatus(frame);
  }
}

function timeField(arena: RawArena, address: number, type: string, name: string): bigint {
  const { offset, size } = arena.api.field(type, name);
  return arena.unsigned(address + offset, size);
}

function field(arena: RawArena, address: number, type: string, name: string): number {
  return address + arena.api.field(type, name).offset;
}

function readPaintCell(arena: RawArena, cell: number): PaintCell {
  const type = "ArgandPaintCell";
  return { lead: nativeCellPoint(arena, field(arena, cell, type, "lead")),
    glyph: readByteView(arena, field(arena, cell, type, "glyph")),
    columns: nativeField(arena, cell, type, "columns"),
    style: readCellStyle(arena, field(arena, cell, type, "style")),
    assigned: nativeSize(arena, field(arena, cell, type, "assigned")),
    now: timeField(arena, cell, type, "now"), motion: motionOf(nativeField(arena, cell, type, "motion")),
    sequence: nativeField(arena, cell, type, "sequence") };
}

function readPaintFill(arena: RawArena, fill: number): PaintFillCell {
  const type = "ArgandPaintFill";
  return { bounds: nativeBounds(arena, field(arena, fill, type, "bounds")),
    color: readRGBA(arena, field(arena, fill, type, "color")),
    assigned: nativeSize(arena, field(arena, fill, type, "assigned")),
    now: timeField(arena, fill, type, "now"), motion: motionOf(nativeField(arena, fill, type, "motion")) };
}

function readPaintBlend(arena: RawArena, cell: number): PaintBlendCell {
  const type = "ArgandPaintBlend";
  return { lead: nativeCellPoint(arena, field(arena, cell, type, "lead")),
    fill: nativeField(arena, cell, type, "fill") !== 0,
    beneathGlyph: readByteView(arena, field(arena, cell, type, "beneath_glyph")),
    beneath: readCellStyle(arena, field(arena, cell, type, "beneath")),
    glyph: readByteView(arena, field(arena, cell, type, "glyph")),
    style: readCellStyle(arena, field(arena, cell, type, "style")),
    assigned: nativeSize(arena, field(arena, cell, type, "assigned")),
    now: timeField(arena, cell, type, "now"), motion: motionOf(nativeField(arena, cell, type, "motion")) };
}

function checkSynchronous(value: unknown): void {
  if (value instanceof Promise || (typeof value === "object" && value !== null && "then" in value)) {
    throw new TypeError("Paint hook callbacks must return synchronously");
  }
}

/** Register the hook's callbacks and fill an ArgandPaintHook record at address. */
export function paintHookRecord(host: HookHost, arena: RawArena, address: number, hook: PaintHook): Registration {
  const bytes = new LastingBytes(host.raw);
  const handlers: Record<string, (frame: RawCallbackFrame) => undefined> = {};
  if (hook.glyph) handlers["ArgandPaintHook.glyph"] = frame => guarded(host, "paintHook", frame, () => {
    const change = hook.glyph!(readPaintCell(frame.arena, pointedRecord(frame, 0)));
    checkSynchronous(change);
    if (change === false) return writeFalse(frame, 1);
    if (!change) return;
    editArgument(frame, 0, "ArgandPaintCell", copy => {
      const local = frame.arena, type = "ArgandPaintCell";
      if (change.lead) writeCellPoint(local, field(local, copy, type, "lead"), change.lead);
      if (change.glyph !== undefined) bytes.view(local, field(local, copy, type, "glyph"), change.glyph);
      if (change.columns !== undefined) setNativeField(local, copy, type, "columns", toU32(change.columns));
      if (change.style) writeCellStyle(local, field(local, copy, type, "style"), change.style);
    });
  });
  if (hook.fill) handlers["ArgandPaintHook.fill"] = frame => guarded(host, "paintHook", frame, () => {
    const change = hook.fill!(readPaintFill(frame.arena, pointedRecord(frame, 0)));
    checkSynchronous(change);
    if (change === false) return writeFalse(frame, 1);
    if (!change) return;
    editArgument(frame, 0, "ArgandPaintFill", copy => {
      const local = frame.arena, type = "ArgandPaintFill";
      if (change.bounds) writeNativeBounds(local, field(local, copy, type, "bounds"), change.bounds);
      if (change.color) setNativeField(local, copy, type, "color", packedColor(change.color));
    });
  });
  for (const side of ["before", "after"] as const) {
    const draw = hook[side];
    if (!draw) continue;
    handlers[`ArgandPaintHook.${side}`] = frame => guarded(host, "paintHook", frame, () => {
      const local = frame.arena;
      const context = local.pointer(frame.argument(0));
      const assigned = nativeSize(local, frame.argument(1));
      let active = true;
      const borrow = () => { if (!active) throw local.error(5); };
      try {
        checkSynchronous(draw.call(hook, host.paint(context, borrow), assigned));
      } finally {
        active = false;
      }
    });
  }
  if (hook.blend) handlers["ArgandPaintHook.blend"] = frame => guarded(host, "paintHook", frame, () => {
    const result = hook.blend!(readPaintBlend(frame.arena, pointedRecord(frame, 0)));
    checkSynchronous(result);
    if (!result) return;
    editArgument(frame, 0, "ArgandPaintBlend", copy => {
      const local = frame.arena, type = "ArgandPaintBlend";
      if (result.glyph !== undefined) bytes.view(local, field(local, copy, type, "glyph"), result.glyph);
      if (result.style) writeCellStyle(local, field(local, copy, type, "style"), result.style);
    });
  });
  const type = "ArgandPaintHook";
  setNativeField(arena, address, type, "replace", hook.replace ? 1 : 0);
  setNativeField(arena, address, type, "repaint_us", toU64(hook.repaintUs ?? 0n));
  if (!Object.keys(handlers).length) {
    bytes.close();
    return new Registration();
  }
  const callbacks = host.raw.callbacks(handlers);
  for (const name of Object.keys(handlers)) {
    setNativeField(arena, address, type, name.slice("ArgandPaintHook.".length), callbacks.function(name));
  }
  setNativeField(arena, address, type, "user", callbacks.context);
  return new Registration(callbacks, bytes);
}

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
  glyph?(glyph: SurfaceTapGlyph): { readonly position?: Point; readonly glyph?: Utf8; readonly columns?: number;
    readonly style?: Style } | false | undefined | void;
  fill?(fill: SurfaceTapFill): { readonly bounds?: Bounds; readonly color?: Color } | false | undefined | void;
  /** Replace the stock compositing: decide what each cell keeps. */
  blend?(cell: SurfaceTapBlend): PaintBlendResult | undefined | void;
  /** A frame position the offered positions are relative to. */
  readonly origin?: Point;
}

/** Register a tap's callbacks and fill an ArgandSurfaceTap record at address. */
export function surfaceTapRecord(host: HookHost, arena: RawArena, address: number, tap: SurfaceTap): Registration {
  const bytes = new LastingBytes(host.raw);
  const handlers: Record<string, (frame: RawCallbackFrame) => undefined> = {};
  const owner = (local: RawArena, at: number, type: string) => timeField(local, at, type, "owner");
  if (tap.glyph) handlers["ArgandSurfaceTap.glyph"] = frame => guarded(host, "surfaceTap", frame, () => {
    const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandPlacedGlyph";
    const change = tap.glyph!({ position: nativeCellPoint(local, field(local, at, type, "position")),
      glyph: readByteView(local, field(local, at, type, "glyph")), columns: nativeField(local, at, type, "columns"),
      style: readCellStyle(local, field(local, at, type, "style")), owner: owner(local, at, type) });
    checkSynchronous(change);
    if (change === false) return writeFalse(frame, 1);
    if (!change) return;
    editArgument(frame, 0, type, copy => {
      if (change.position) writeCellPoint(local, field(local, copy, type, "position"), change.position);
      if (change.glyph !== undefined) bytes.view(local, field(local, copy, type, "glyph"), change.glyph);
      if (change.columns !== undefined) setNativeField(local, copy, type, "columns", toU32(change.columns));
      if (change.style) writeCellStyle(local, field(local, copy, type, "style"), change.style);
    });
  });
  if (tap.fill) handlers["ArgandSurfaceTap.fill"] = frame => guarded(host, "surfaceTap", frame, () => {
    const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandSurfaceFill";
    const change = tap.fill!({ bounds: nativeBounds(local, field(local, at, type, "bounds")),
      color: readRGBA(local, field(local, at, type, "color")), owner: owner(local, at, type) });
    checkSynchronous(change);
    if (change === false) return writeFalse(frame, 1);
    if (!change) return;
    editArgument(frame, 0, type, copy => {
      if (change.bounds) writeNativeBounds(local, field(local, copy, type, "bounds"), change.bounds);
      if (change.color) setNativeField(local, copy, type, "color", packedColor(change.color));
    });
  });
  if (tap.blend) handlers["ArgandSurfaceTap.blend"] = frame => guarded(host, "surfaceTap", frame, () => {
    const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandSurfaceBlend";
    const result = tap.blend!({ position: nativeCellPoint(local, field(local, at, type, "position")),
      fill: nativeField(local, at, type, "fill") !== 0,
      beneathGlyph: readByteView(local, field(local, at, type, "beneath_glyph")),
      beneath: readCellStyle(local, field(local, at, type, "beneath")),
      glyph: readByteView(local, field(local, at, type, "glyph")),
      style: readCellStyle(local, field(local, at, type, "style")), owner: owner(local, at, type) });
    checkSynchronous(result);
    if (!result) return;
    editArgument(frame, 0, type, copy => {
      if (result.glyph !== undefined) bytes.view(local, field(local, copy, type, "glyph"), result.glyph);
      if (result.style) writeCellStyle(local, field(local, copy, type, "style"), result.style);
    });
  });
  const type = "ArgandSurfaceTap";
  if (tap.origin) writeCellPoint(arena, field(arena, address, type, "origin"), tap.origin);
  if (!Object.keys(handlers).length) {
    bytes.close();
    return new Registration();
  }
  const callbacks = host.raw.callbacks(handlers);
  for (const name of Object.keys(handlers)) {
    setNativeField(arena, address, type, name.slice("ArgandSurfaceTap.".length), callbacks.function(name));
  }
  setNativeField(arena, address, type, "user", callbacks.context);
  return new Registration(callbacks, bytes);
}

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
export function cellShade(host: HookHost, shade: CellShade, phase: HookPhase = "shade"): ShadeFunction {
  if (typeof shade !== "function") throw new TypeError("A shade must be a function");
  const bytes = new LastingBytes(host.raw);
  const callbacks = host.raw.callbacks({
    ArgandCellShade: frame => guarded(host, phase, frame, () => {
      const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandShadeSample";
      const below = field(local, at, type, "below");
      const readCell = (cell: number): ShadeCell => ({ glyph: readByteView(local, field(local, cell, "ArgandShadeCell", "glyph")),
        columns: nativeField(local, cell, "ArgandShadeCell", "columns"),
        style: readCellStyle(local, field(local, cell, "ArgandShadeCell", "style")) });
      const change = shade({ position: nativeCellPoint(local, field(local, at, type, "position")),
        size: nativeSize(local, field(local, at, type, "size")), now: timeField(local, at, type, "now"),
        motion: motionOf(nativeField(local, at, type, "motion")), below: readCell(below),
        cell: nativeCellPoint(local, field(local, at, type, "cell")) });
      checkSynchronous(change);
      if (change === false) return writeFalse(frame, 2);
      if (!change) return;
      editArgument(frame, 1, "ArgandShadeCell", copy => {
        if (change.glyph !== undefined) bytes.view(local, field(local, copy, "ArgandShadeCell", "glyph"), change.glyph);
        if (change.columns !== undefined) setNativeField(local, copy, "ArgandShadeCell", "columns", toU32(change.columns));
        if (change.style) writeCellStyle(local, field(local, copy, "ArgandShadeCell", "style"), change.style);
      });
    }),
  });
  return { function: callbacks.function("ArgandCellShade"), context: callbacks.context,
    registration: new Registration(callbacks, bytes) };
}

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
  cell(at: Point): { readonly glyph: string; readonly columns: number; readonly style: Style; readonly owner: bigint;
    /** The address the glyph leads to, "" for none. */
    readonly link: string;
    /** How the glyph's letters look, Letters together. */
    readonly letters: number };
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
export function mapFrameColors(raw: RawAPI, arena: RawArena, frame: number, map: FrameColorMap,
  fail: (cause: unknown) => void): void {
  const callbacks = raw.callbacks({
    ArgandFrameColorMap: callback => {
      const local = callback.arena, at = local.pointer(callback.argument(0)), type = "ArgandFrameColor";
      try {
        const color = map({ cell: nativeCellPoint(local, field(local, at, type, "cell")),
          foreground: nativeField(local, at, type, "foreground") !== 0, color: readRGBA(local, field(local, at, type, "color")) });
        if (color instanceof Promise) throw new TypeError("A colour map must return synchronously");
        if (!color) return undefined;
        const out = local.value("ArgandRgba");
        local.setUnsigned(out, 4, BigInt(packedColor(color)));
        callback.writeOutput(1, out, 4);
        return undefined;
      } catch (cause) {
        fail(cause);
        const status = local.value("ArgandResult");
        local.setUnsigned(status, local.api.size("ArgandResult"), 9n);
        return callback.returnValue(status);
      }
    },
  });
  try {
    const slot = arena.value("pointer"), fn = arena.value("pointer"), user = arena.value("pointer");
    arena.setPointer(slot, frame);
    arena.setPointer(fn, callbacks.function("ArgandFrameColorMap"));
    arena.setPointer(user, callbacks.context);
    arena.result("argand_frame_map_colors", slot, fn, user);
  } finally {
    callbacks.close();
  }
}

/** A view of a native frame while live() holds. */
export function lendFrame(raw: RawAPI, frame: number, live: () => void, fail: (cause: unknown) => void): LentFrame {
  const use = <T>(call: (arena: RawArena, slot: number) => T): T => {
    live();
    return raw.withArena(arena => {
      const slot = arena.value("pointer");
      arena.setPointer(slot, frame);
      return call(arena, slot);
    });
  };
  const point = (arena: RawArena, at: Point) => {
    const out = arena.value("ArgandCellPoint");
    writeCellPoint(arena, out, at);
    return out;
  };
  return {
    get size() { return use((arena, slot) => nativeSize(arena, arena.call("argand_frame_size", slot))); },
    cell: at => use((arena, slot) => {
      const type = "ArgandCellView", out = arena.value(type), outSlot = arena.value("pointer");
      arena.setPointer(outSlot, out);
      arena.result("argand_frame_cell", slot, point(arena, at), outSlot);
      return { glyph: readByteView(arena, field(arena, out, type, "glyph")), columns: nativeField(arena, out, type, "glyph_columns"),
        style: readCellStyle(arena, field(arena, out, type, "style")), owner: timeField(arena, out, type, "owner"),
        link: readByteView(arena, field(arena, out, type, "link")), letters: nativeField(arena, out, type, "letters") };
    }),
    link: address => use((arena, slot) => arena.result("argand_frame_link", slot, arena.byteView(address))),
    letters: letters => use((arena, slot) => {
      const marks = arena.value("uint32_t");
      arena.setUnsigned(marks, 4, BigInt(toU32(letters)));
      arena.result("argand_frame_letters", slot, marks);
    }),
    setGlyph: (at, glyph, columns, style, owner = 0n) => use((arena, slot) => {
      const cells = arena.value("uint8_t"), styled = arena.value("ArgandCellStyle"), ownerSlot = arena.value("ArgandOwnerToken");
      arena.setUnsigned(cells, 1, BigInt(toU32(columns)));
      writeCellStyle(arena, styled, style);
      arena.setUnsigned(ownerSlot, 8, toU64(owner));
      arena.result("argand_frame_set_glyph", slot, point(arena, at), arena.byteView(glyph), cells, styled, ownerSlot);
    }),
    clearGlyph: at => use((arena, slot) => arena.result("argand_frame_clear_glyph", slot, point(arena, at))),
    mapColors: map => use(arena => mapFrameColors(raw, arena, frame, map, fail)),
  };
}

/** A tree post-process: the callback receives the painted frame before it is published. */
export function postProcessCallbacks(host: HookHost,
  process: (frame: LentFrame, now: bigint, motion: Motion) => void): RawCallbacks {
  return host.raw.callbacks({
    ArgandFramePostProcess: frame => guarded(host, "postProcess", frame, () => {
      const local = frame.arena;
      let active = true;
      const lent = lendFrame(host.raw, local.pointer(frame.argument(0)), () => { if (!active) throw local.error(5); },
        cause => host.fail("postProcess", cause));
      try {
        process(lent, local.unsigned(frame.argument(1), 8), motionOf(Number(local.unsigned(frame.argument(2), 4))));
      } finally {
        active = false;
      }
    }),
  });
}
