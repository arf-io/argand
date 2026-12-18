import type { RawArena } from "./raw.js";
import { pointerSlot, setNativeField, nativeField, sizeSlot, timeSlot, toI32, toU64 } from "./native.js";

/* Glyph skins (<argand/skin.h>) and control marks (<argand/controls.h>). */

/** One single-column grapheme cluster. An empty string selects the stock glyph. */
export type Glyph = string;

export const glyphRampKinds = ["solid", "eighthsRight", "eighthsUp", "brailleRight", "brailleUp", "shade",
  "squares", "line", "ascii"] as const;
export type GlyphRampKind = typeof glyphRampKinds[number];
/** A stock ramp by name, or two or more coverage steps from untouched to full. A progress bar copies them. */
export type GlyphRamp = GlyphRampKind | readonly Glyph[];

/** Glyphs repeated along a run of cells; a nonzero step makes them travel under full motion. A rule, a wait
 * mark and a caret copy the glyphs. */
export interface GlyphPattern {
  /** Any number of glyphs, or a string holding one glyph per scalar; none selects the stock glyph. */
  readonly glyphs: readonly Glyph[] | string;
  readonly offset?: number;
  readonly stepUs?: bigint;
  readonly backward?: boolean;
}

export const borderStyles = ["square", "rounded", "double", "heavy", "ascii"] as const;
export type BorderStyle = typeof borderStyles[number];
export interface BorderGlyphSet {
  readonly horizontal?: Glyph;
  readonly vertical?: Glyph;
  readonly topLeft?: Glyph;
  readonly topRight?: Glyph;
  readonly bottomLeft?: Glyph;
  readonly bottomRight?: Glyph;
}
/** A preset name, or single strokes; an omitted stroke falls back to the stock one. */
export type BorderGlyphs = BorderStyle | BorderGlyphSet;

/** Decorations drawn beside control labels: each a run of one-column scalars, possibly empty. */
export interface ControlMarks {
  readonly buttonOpen?: string;
  readonly buttonClose?: string;
  readonly itemOff?: string;
  readonly itemOn?: string;
  readonly checkboxOff?: string;
  readonly checkboxOn?: string;
  readonly radioOff?: string;
  readonly radioOn?: string;
  readonly listOff?: string;
  readonly listOn?: string;
  readonly choiceDisabled?: string;
  readonly selectClosed?: string;
  readonly selectOpen?: string;
}

const borderFields = { horizontal: "horizontal", vertical: "vertical", topLeft: "top_left", topRight: "top_right",
  bottomLeft: "bottom_left", bottomRight: "bottom_right" } as const;
const markFields = { buttonOpen: "button_open", buttonClose: "button_close", itemOff: "item_off", itemOn: "item_on",
  checkboxOff: "checkbox_off", checkboxOn: "checkbox_on", radioOff: "radio_off", radioOn: "radio_on",
  listOff: "list_off", listOn: "list_on", choiceDisabled: "choice_disabled", selectClosed: "select_closed",
  selectOpen: "select_open" } as const;
const rampConstants: Record<GlyphRampKind, string> = { solid: "ARGAND_RAMP_SOLID", eighthsRight: "ARGAND_RAMP_EIGHTHS_RIGHT",
  eighthsUp: "ARGAND_RAMP_EIGHTHS_UP", brailleRight: "ARGAND_RAMP_BRAILLE_RIGHT", brailleUp: "ARGAND_RAMP_BRAILLE_UP",
  shade: "ARGAND_RAMP_SHADE", squares: "ARGAND_RAMP_SQUARES", line: "ARGAND_RAMP_LINE", ascii: "ARGAND_RAMP_ASCII" };
const borderConstants: Record<BorderStyle, string> = { square: "ARGAND_BORDER_SQUARE", rounded: "ARGAND_BORDER_ROUNDED",
  double: "ARGAND_BORDER_DOUBLE", heavy: "ARGAND_BORDER_HEAVY", ascii: "ARGAND_BORDER_ASCII" };

const decoder = new TextDecoder();

function constantSlot(arena: RawArena, type: string, name: string): number {
  const value = arena.api.constant(name);
  if (value === undefined) throw arena.error(7);
  const slot = arena.value(type);
  arena.setUnsigned(slot, arena.api.size(type), value);
  return slot;
}

/** Inline UTF-8 (ArgandGlyph or ArgandMark) at address. */
function readInline(arena: RawArena, address: number, type: "ArgandGlyph" | "ArgandMark"): string {
  const length = nativeField(arena, address, type, "length");
  return decoder.decode(arena.read(address + arena.api.field(type, "utf8").offset, length));
}

function writeInline(arena: RawArena, address: number, type: "ArgandGlyph" | "ArgandMark", text: string): void {
  if (typeof text !== "string") throw arena.error(1);
  const made = type === "ArgandGlyph" ? arena.call("argand_glyph_utf8", arena.byteView(text))
    : arena.call("argand_mark_text", cString(arena, text));
  if (text.length && !nativeField(arena, made, type, "length")) throw arena.error(1);
  arena.write(address, arena.read(made, arena.api.size(type)));
}

export function cString(arena: RawArena, text: string): number {
  const bytes = new TextEncoder().encode(text);
  if (bytes.includes(0)) throw new RangeError("C strings cannot contain NUL");
  const data = arena.allocate(bytes.length + 1);
  arena.write(data, bytes);
  const slot = arena.value("pointer");
  arena.setPointer(slot, data);
  return slot;
}

export function writeGlyph(arena: RawArena, address: number, glyph: Glyph | undefined): void {
  if (glyph !== undefined && glyph !== "") writeInline(arena, address, "ArgandGlyph", glyph);
}

export function readGlyph(arena: RawArena, address: number): Glyph {
  return readInline(arena, address, "ArgandGlyph");
}

/** A validated glyph; throws INVALID_ARGUMENT for anything argand_glyph_utf8 refuses. */
export function glyph(arena: RawArena, text: string): Glyph {
  const out = arena.value("ArgandGlyph");
  writeInline(arena, out, "ArgandGlyph", text);
  return readGlyph(arena, out);
}

export function writeRamp(arena: RawArena, address: number, ramp: GlyphRamp | undefined): void {
  if (ramp === undefined) return;
  const type = "ArgandGlyphRamp";
  if (typeof ramp === "string") {
    if (!Object.hasOwn(rampConstants, ramp)) throw arena.error(1);
    const made = arena.call("argand_glyph_ramp", constantSlot(arena, "ArgandGlyphRampKind", rampConstants[ramp]));
    arena.write(address, arena.read(made, arena.api.size(type)));
    return;
  }
  if (!Array.isArray(ramp) || ramp.length > 0xffffffff) throw arena.error(1);
  // The steps live in the arena, which outlives the call that copies them.
  const size = arena.api.size("ArgandGlyph"), steps = ramp.length ? arena.allocate(size * ramp.length) : 0;
  ramp.forEach((step, index) => writeInline(arena, steps + index * size, "ArgandGlyph", step));
  setNativeField(arena, address, type, "steps", steps);
  setNativeField(arena, address, type, "count", ramp.length);
}

export function readRamp(arena: RawArena, address: number): Glyph[] {
  const type = "ArgandGlyphRamp", count = nativeField(arena, address, type, "count");
  const steps = arena.pointer(address + arena.api.field(type, "steps").offset), size = arena.api.size("ArgandGlyph");
  return Array.from({ length: count }, (_, index) => readGlyph(arena, steps + index * size));
}

export function glyphRamp(arena: RawArena, kind: GlyphRampKind): Glyph[] {
  const out = arena.value("ArgandGlyphRamp");
  writeRamp(arena, out, kind);
  return readRamp(arena, out);
}

export function writePattern(arena: RawArena, address: number, pattern: GlyphPattern | undefined): void {
  if (pattern === undefined) return;
  const type = "ArgandGlyphPattern";
  const glyphs = typeof pattern.glyphs === "string" ? [...pattern.glyphs] : pattern.glyphs;
  if (!Array.isArray(glyphs) || glyphs.length > 0xffffffff) throw arena.error(1);
  // The glyphs live in the arena, which outlives the call that copies them.
  const size = arena.api.size("ArgandGlyph"), cells = glyphs.length ? arena.allocate(size * glyphs.length) : 0;
  glyphs.forEach((step, index) => writeInline(arena, cells + index * size, "ArgandGlyph", step));
  setNativeField(arena, address, type, "glyphs", cells);
  setNativeField(arena, address, type, "count", glyphs.length);
  setNativeField(arena, address, type, "offset", BigInt.asUintN(32, BigInt(toI32(pattern.offset ?? 0))));
  setNativeField(arena, address, type, "step_us", toU64(pattern.stepUs ?? 0n));
  setNativeField(arena, address, type, "backward", pattern.backward ? 1 : 0);
}

export function readPattern(arena: RawArena, address: number): GlyphPattern {
  const type = "ArgandGlyphPattern", count = nativeField(arena, address, type, "count");
  const cells = arena.pointer(address + arena.api.field(type, "glyphs").offset), size = arena.api.size("ArgandGlyph");
  const { offset, size: wide } = arena.api.field(type, "step_us");
  return { glyphs: Array.from({ length: count }, (_, index) => readGlyph(arena, cells + index * size)),
    offset: nativeField(arena, address, type, "offset", true), stepUs: arena.unsigned(address + offset, wide),
    backward: nativeField(arena, address, type, "backward") !== 0 };
}

/** The C pattern constructor: one glyph per scalar of text. */
export function glyphPattern(arena: RawArena, text: string, stepUs: bigint): GlyphPattern {
  // One glyph per scalar: the text's length in bytes is always enough.
  const bytes = new TextEncoder().encode(text).length, size = arena.api.size("ArgandGlyph");
  const cells = bytes ? arena.allocate(size * bytes) : 0, made = arena.value("ArgandGlyphPattern");
  arena.result("argand_glyph_pattern", cString(arena, text), timeSlot(arena, stepUs), pointerSlot(arena, cells),
    sizeSlot(arena, bytes), pointerSlot(arena, made));
  if (text.length && !nativeField(arena, made, "ArgandGlyphPattern", "count")) throw arena.error(1);
  return readPattern(arena, made);
}

export function writeBorder(arena: RawArena, address: number, border: BorderGlyphs | undefined): void {
  if (border === undefined) return;
  const type = "ArgandBorderGlyphs";
  if (typeof border === "string") {
    if (!Object.hasOwn(borderConstants, border)) throw arena.error(1);
    const made = arena.call("argand_border_glyphs", constantSlot(arena, "ArgandBorderStyle", borderConstants[border]));
    arena.write(address, arena.read(made, arena.api.size(type)));
    return;
  }
  for (const [key, field] of Object.entries(borderFields) as [keyof BorderGlyphSet, string][]) {
    writeGlyph(arena, address + arena.api.field(type, field).offset, border[key]);
  }
}

export function borderGlyphs(arena: RawArena, style: BorderStyle): Required<BorderGlyphSet> {
  const type = "ArgandBorderGlyphs", out = arena.value(type);
  writeBorder(arena, out, style);
  return Object.fromEntries(Object.entries(borderFields).map(([key, field]) =>
    [key, readGlyph(arena, out + arena.api.field(type, field).offset)])) as unknown as Required<BorderGlyphSet>;
}

/** Marks start from the stock ASCII set; a given key replaces one mark and "" draws none. */
export function writeMarks(arena: RawArena, address: number, marks: ControlMarks): void {
  const type = "ArgandControlMarks";
  arena.write(address, arena.read(arena.call("argand_control_marks_default"), arena.api.size(type)));
  for (const [key, field] of Object.entries(markFields) as [keyof ControlMarks, string][]) {
    const text = marks[key];
    if (text === undefined) continue;
    const target = address + arena.api.field(type, field).offset;
    if (text === "") arena.write(target, new Uint8Array(arena.api.size("ArgandMark")));
    else writeInline(arena, target, "ArgandMark", text);
  }
}

export function defaultControlMarks(arena: RawArena): Required<ControlMarks> {
  const type = "ArgandControlMarks", out = arena.call("argand_control_marks_default");
  return Object.fromEntries(Object.entries(markFields).map(([key, field]) =>
    [key, readInline(arena, out + arena.api.field(type, field).offset, "ArgandMark")])) as unknown as Required<ControlMarks>;
}
