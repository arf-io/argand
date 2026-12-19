import type { Bounds, Color, ColorSpace, PaintColor, Point, Size, Style, Tint, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";

/* Low-level record helpers shared by the typed wrappers. */

/** The glyph styles by the number of their ARGAND_GLYPHS_ constant. "asDrawn" leaves each picture its own sampling; any
 * other takes the place of all of them. A part takes the styles it draws: a canvas "cell" to "hybrid", a backdrop's grid
 * "samples", "halfBlock", "halfColumns", "cell" and "dither", a tree "asDrawn" to "shapesSextants". */
export const glyphStyles = ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille", "finest", "shapes", "glow",
  "shades", "shapesSextants", "hybrid", "halfColumns", "samples", "dither"] as const;
export type GlyphStyle = typeof glyphStyles[number];

export function toU32(value: number): number {
  if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) {
    throw new RangeError("Expected an unsigned 32-bit integer");
  }
  return value;
}

export function toI32(value: number): number {
  if (!Number.isInteger(value) || value < -0x80000000 || value > 0x7fffffff) {
    throw new RangeError("Expected a signed 32-bit integer");
  }
  return value;
}

export function toI64(value: bigint): bigint {
  if (typeof value !== "bigint" || BigInt.asIntN(64, value) !== value) {
    throw new RangeError("Expected a signed 64-bit bigint");
  }
  return value;
}

export function toU64(value: bigint): bigint {
  if (typeof value !== "bigint" || value < 0n || value > 0xffffffffffffffffn) {
    throw new RangeError("Expected an unsigned 64-bit bigint");
  }
  return value;
}

export function packedColor(color: Color): number {
  return color.reduce((value, channel, index) => {
    if (toU32(channel) > 255) throw new RangeError("Expected a color channel from zero to 255");
    return value | (channel << (index * 8));
  }, 0) >>> 0;
}

export function pointerSlot(arena: RawArena, target: number): number {
  const address = arena.value("pointer");
  arena.setPointer(address, target);
  return address;
}

export function boolSlot(arena: RawArena, value: boolean): number {
  const address = arena.value("_Bool");
  arena.setUnsigned(address, arena.api.size("_Bool"), value ? 1n : 0n);
  return address;
}

export function sizeSlot(arena: RawArena, count: number): number {
  const address = arena.value("size_t");
  arena.setUnsigned(address, arena.api.size("size_t"), BigInt(toU32(count)));
  return address;
}

export function enumSlot(arena: RawArena, type: string, value: number): number {
  const address = arena.value(type);
  arena.setUnsigned(address, arena.api.size(type), BigInt(toU32(value)));
  return address;
}

export function floatSlot(arena: RawArena, value: number): number {
  const address = arena.value("double");
  arena.setFloat64(address, value);
  return address;
}

export function timeSlot(arena: RawArena, value: bigint): number {
  const address = arena.value("uint64_t");
  arena.setUnsigned(address, arena.api.size("uint64_t"), toU64(value));
  return address;
}

const decoder = new TextDecoder();

/** Copy a null-terminated string of the library's; null is "". */
export function readCString(arena: RawArena, address: number): string {
  const bytes: number[] = [];
  if (address) for (let at = address, byte; (byte = Number(arena.unsigned(at, 1))); at++) bytes.push(byte);
  return decoder.decode(Uint8Array.from(bytes));
}

export function setNativeField(arena: RawArena, address: number, type: string, field: string, value: number | bigint): void {
  const { offset, size } = arena.api.field(type, field);
  arena.setUnsigned(address + offset, size, BigInt(value));
}

export function nativeField(arena: RawArena, address: number, type: string, field: string, signed = false): number {
  const { offset, size } = arena.api.field(type, field);
  const bits = arena.unsigned(address + offset, size);
  return Number(signed ? BigInt.asIntN(8 * size, bits) : bits);
}

export function nativeBounds(arena: RawArena, address: number): Bounds {
  const point = address + arena.api.field("ArgandCellRect", "origin").offset;
  const size = address + arena.api.field("ArgandCellRect", "size").offset;
  return {
    origin: nativeCellPoint(arena, point),
    size: nativeSize(arena, size),
  };
}

export function nativeCellPoint(arena: RawArena, address: number): Point {
  return { x: nativeField(arena, address, "ArgandCellPoint", "x", true),
    y: nativeField(arena, address, "ArgandCellPoint", "y", true) };
}

export function writeCellPoint(arena: RawArena, address: number, point: Point): void {
  setNativeField(arena, address, "ArgandCellPoint", "x", toI32(point.x));
  setNativeField(arena, address, "ArgandCellPoint", "y", toI32(point.y));
}

export function cellPointSlot(arena: RawArena, point: Point): number {
  const out = arena.value("ArgandCellPoint");
  writeCellPoint(arena, out, point);
  return out;
}

export function nativeSize(arena: RawArena, address: number): Size {
  return { columns: nativeField(arena, address, "ArgandCellSize", "columns"),
    rows: nativeField(arena, address, "ArgandCellSize", "rows") };
}

export function writeNativeSize(arena: RawArena, address: number, size: Size): void {
  setNativeField(arena, address, "ArgandCellSize", "columns", toU32(size.columns));
  setNativeField(arena, address, "ArgandCellSize", "rows", toU32(size.rows));
}

export function writeNativeBounds(arena: RawArena, address: number, bounds: Bounds): void {
  const point = address + arena.api.field("ArgandCellRect", "origin").offset;
  writeCellPoint(arena, point, bounds.origin);
  writeNativeSize(arena, address + arena.api.field("ArgandCellRect", "size").offset, bounds.size);
}

export function copyNativeValue(arena: RawArena, type: string, destination: number, source: number): void {
  arena.write(destination, arena.read(source, arena.api.size(type)));
}

export function valueArray(arena: RawArena, type: string, count: number): number {
  return count === 0 ? 0 : arena.allocate(arena.api.size(type) * count);
}

export function colorAt(data: DataView, address: number): Color {
  return [data.getUint8(address), data.getUint8(address + 1), data.getUint8(address + 2), data.getUint8(address + 3)];
}

export function writeCellStyle(arena: RawArena, address: number, style: Style): void {
  setNativeField(arena, address, "ArgandCellStyle", "foreground", packedColor(style.foreground));
  setNativeField(arena, address, "ArgandCellStyle", "background", packedColor(style.background));
}

export function readCellStyle(arena: RawArena, address: number): Style {
  const color = (field: "foreground" | "background"): Color => {
    const layout = arena.api.field("ArgandCellStyle", field);
    const rgba = arena.read(address + layout.offset, layout.size);
    return [rgba[0], rgba[1], rgba[2], rgba[3]];
  };
  return { foreground: color("foreground"), background: color("background") };
}

export function rgbaSlot(arena: RawArena, color: Color): number {
  const out = arena.value("ArgandRgba");
  arena.setUnsigned(out, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
  return out;
}

export function readRGBA(arena: RawArena, address: number): Color {
  return colorAt(new DataView(arena.read(address, arena.api.size("ArgandRgba")).buffer), 0);
}

export function writePaintColor(arena: RawArena, address: number, color: PaintColor): void {
  const type = "ArgandColor";
  const channels = address + arena.api.field(type, "channel").offset;
  const step = arena.api.size("double");
  const [a, b, c, d = 0] = color.channels;
  for (const [index, channel] of [a, b, c, d].entries()) {
    arena.setFloat64(channels + index * step, channel);
  }
  setNativeField(arena, address, type, "space", toU32(color.space));
  arena.setFloat64(address + arena.api.field(type, "alpha").offset, color.alpha);
}

export function readPaintColor(arena: RawArena, address: number): PaintColor {
  const type = "ArgandColor";
  const channels = address + arena.api.field(type, "channel").offset;
  const step = arena.api.size("double");
  return {
    space: nativeField(arena, address, type, "space") as ColorSpace,
    channels: [arena.float64(channels), arena.float64(channels + step),
      arena.float64(channels + 2 * step), arena.float64(channels + 3 * step)],
    alpha: arena.float64(address + arena.api.field(type, "alpha").offset),
  };
}

export function paintColorSlot(arena: RawArena, color: PaintColor): number {
  const address = arena.value("ArgandColor");
  writePaintColor(arena, address, color);
  return address;
}

/** A normalized key, text, paste or pointer event, as hosts deliver it to scenes, prompts and modal editors. */
export type HostEvent =
  | { readonly kind: "key"; readonly code: number; readonly modifiers?: number; readonly state?: number; readonly text?: Utf8 }
  | { readonly kind: "text" | "paste"; readonly text: Utf8 }
  | { readonly kind: "pointerDown" | "pointerMove" | "pointerUp"; readonly pointer: bigint; readonly at?: Point;
      readonly button?: number; readonly pressed?: number; readonly modifiers?: number }
  | { readonly kind: "wheel"; readonly at: Point; readonly dx: number; readonly dy: number; readonly modifiers?: number };

/** Write an ArgandEvent at address; returns the key's associated text. */
export function writeEvent(arena: RawArena, event: number, at: bigint, input: HostEvent): Utf8 {
  const type = "ArgandEvent";
  const kinds = { key: 0, text: 1, paste: 2, pointerDown: 3, pointerMove: 4, pointerUp: 5, wheel: 6 } as const;
  if (!Object.hasOwn(kinds, input.kind)) throw arena.error(1);
  setNativeField(arena, event, type, "kind", kinds[input.kind]);
  setNativeField(arena, event, type, "at", toU64(at));
  if (input.kind === "key") {
    const key = event + arena.api.field(type, "data.key").offset;
    setNativeField(arena, key, "ArgandKeyInput", "key", toU32(input.code));
    setNativeField(arena, key, "ArgandKeyInput", "modifiers", toU32(input.modifiers ?? 0));
    setNativeField(arena, key, "ArgandKeyInput", "state", toU32(input.state ?? 0));
    return input.text ?? "";
  }
  if (input.kind === "wheel") {
    const wheel = event + arena.api.field(type, "data.wheel").offset, wheelType = "ArgandWheelInput";
    writeCellPoint(arena, wheel + arena.api.field(wheelType, "position").offset, input.at);
    setNativeField(arena, wheel, wheelType, "dx", toI32(input.dx) >>> 0);
    setNativeField(arena, wheel, wheelType, "dy", toI32(input.dy) >>> 0);
    setNativeField(arena, wheel, wheelType, "modifiers", toU32(input.modifiers ?? 0));
    return "";
  }
  if ("pointer" in input) {
    const pointer = event + arena.api.field(type, "data.pointer").offset, pointerType = "ArgandPointerInput";
    setNativeField(arena, pointer, pointerType, "id", toU64(input.pointer));
    setNativeField(arena, pointer, pointerType, "button", toU32(input.button ?? 0));
    setNativeField(arena, pointer, pointerType, "pressed", toU32(input.pressed ?? 0));
    setNativeField(arena, pointer, pointerType, "modifiers", toU32(input.modifiers ?? 0));
    if (input.at) {
      setNativeField(arena, pointer, pointerType, "has_position", 1);
      writeCellPoint(arena, pointer + arena.api.field(pointerType, "position").offset, input.at);
    }
    return "";
  }
  arena.write(event + arena.api.field(type, "data.text").offset,
    arena.read(arena.byteView((input as { readonly text: Utf8 }).text), arena.api.size("ArgandByteView")));
  return "";
}

/** A color mixed in at alpha (ArgandTint). */
export function writeTint(arena: RawArena, address: number, tint: Tint | undefined): void {
  if (!tint) return;
  setNativeField(arena, address, "ArgandTint", "color", packedColor(tint.color));
  arena.setFloat64(address + arena.api.field("ArgandTint", "alpha").offset, tint.alpha);
}

