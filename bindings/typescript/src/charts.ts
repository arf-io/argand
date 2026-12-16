import type { Color, Motion, Point } from "./index.js";
import type { RawAPI, RawArena, RawCallbackFrame, RawCallbacks } from "./raw.js";
import { guarded, motionOf, readByteView, Registration, type HookHost } from "./hooks.js";
import { nativeField, packedColor, readRGBA, setNativeField, toU32, toU64 } from "./native.js";
import { writeGlyph, type Glyph } from "./skin.js";

/* Sampler averaging, line and cell rules (<argand/canvas.h>), the mix
 * rules of <argand/mix.h>, and the callback-bearing chart and digits
 * options of <argand/plot.h>. */

export const sampleAverages = ["linear", "srgb", "srgbFloor", "oklab", "oklch", "hsl", "last", "newest"] as const;
/** How the samples behind one cell color combine. "linear" is the stock rule. */
export type SampleAverage = typeof sampleAverages[number];
export const lineRules = ["rounded", "bresenham", "cutBresenham"] as const;
export type LineRule = typeof lineRules[number];
export const cellRules = ["mean", "block"] as const;
/** What cell sampling writes for a covered tile. */
export type CellRule = typeof cellRules[number];
export const mixRoundings = ["stock", "nearest", "weighted", "truncatePermille", "linearLight", "ratioNearest",
  "ratioFloor"] as const;
export type MixRounding = typeof mixRoundings[number];
export const flattens = ["stock", "coverage", "halfBlocks", "background"] as const;
export type Flatten = typeof flattens[number];

/** One channel mix and glyph flatten rule set. Omitted members are the carrying record's stock. */
export interface MixRules {
  readonly rounding?: MixRounding;
  readonly flatten?: Flatten;
  /** Coverage units per whole, for the ratio rules. */
  readonly scale?: number;
  /** Replaces flatten: the share of the cell a glyph's ink covers, whether it tints and whether it is decorative. */
  classify?(glyph: string): { readonly coverage: number; readonly tint?: boolean; readonly decorative?: boolean };
  /** Replaces rounding: from moved toward to by coverage, already divided by the scale. */
  mix?(from: Color, to: Color, coverage: number): Color;
}

/** Where callback-bearing mix rules keep their callbacks and report thrown causes. */
export interface MixScope {
  readonly raw: RawAPI;
  keep(callbacks: RawCallbacks): void;
  fail(cause: unknown): void;
}

/** What a chart's samples are drawn over. */
export interface PlotGround {
  readonly kind?: "fill" | "beneath";
  /** Mix each covered sample's ink over its ground at this alpha; zero selects one. */
  readonly inkAlpha?: number;
  readonly mix?: MixRules;
}

export interface PlotInkAt {
  readonly index: number;
  readonly point: Point;
  readonly progress: number;
  readonly now: bigint;
  readonly motion: Motion;
}

/** Ink for each datum, asked once per datum per paint. Return a color to replace the datum's ink. */
export interface PlotInk {
  color(at: PlotInkAt, ink: Color): Color | undefined | void;
  readonly repaintUs?: bigint;
}

export interface DigitsSegment {
  /** Character slot from the left. */
  readonly slot: number;
  /** Top, upper right, lower right, bottom, lower left, upper left, middle; 7 is a decimal point. */
  readonly segment: number;
  readonly now: bigint;
  readonly motion: Motion;
}

/** Ink for the segments and blocks faces. Return a color to replace the foreground. */
export interface DigitsInk {
  color(segment: DigitsSegment, ink: Color): Color | undefined | void;
  readonly repaintUs?: bigint;
}

/** A caller's character face: each face cell is a glyph colored by one segment's ink. */
export interface DigitsCellFace {
  readonly columns: number;
  readonly rows: number;
  readonly gap?: number;
  /** The cell at (x, y) of a character, or undefined to leave it untouched. */
  cell(character: string, x: number, y: number): { readonly glyph: Glyph; readonly segment: number } | undefined | void;
}

function code<const T extends readonly string[]>(arena: RawArena, names: T, value: T[number] | undefined): number {
  if (value === undefined) return 0;
  const index = names.indexOf(value);
  if (index < 0) throw arena.error(1);
  return index;
}

export function averageCode(arena: RawArena, average?: SampleAverage): number {
  return code(arena, sampleAverages, average);
}

export function lineRuleCode(arena: RawArena, rule?: LineRule): number {
  return code(arena, lineRules, rule);
}

export function cellRuleCode(arena: RawArena, rule?: CellRule): number {
  return code(arena, cellRules, rule);
}

export function writeMixRules(arena: RawArena, address: number, rules?: MixRules, scope?: MixScope): void {
  if (!rules) return;
  const type = "ArgandMixRules";
  setNativeField(arena, address, type, "rounding", code(arena, mixRoundings, rules.rounding));
  setNativeField(arena, address, type, "flatten", code(arena, flattens, rules.flatten));
  setNativeField(arena, address, type, "scale", toU32(rules.scale ?? 0));
  const { classify, mix } = rules;
  if (!classify && !mix) return;
  if (!scope) throw new TypeError("Mix rule callbacks are not available for this record");
  const handlers: Record<string, (frame: RawCallbackFrame) => undefined> = {};
  if (classify) handlers.ArgandGlyphInkFn = frame => {
    const local = frame.arena, out = local.value("ArgandGlyphInk");
    try {
      const ink = classify.call(rules, readByteView(local, frame.argument(0)));
      local.setFloat64(out + local.api.field("ArgandGlyphInk", "coverage").offset, ink.coverage);
      setNativeField(local, out, "ArgandGlyphInk", "tint", ink.tint ? 1 : 0);
      setNativeField(local, out, "ArgandGlyphInk", "decorative", ink.decorative ? 1 : 0);
    } catch (cause) {
      scope.fail(cause);
    }
    return frame.returnValue(out);
  };
  if (mix) handlers.ArgandMixFn = frame => {
    const local = frame.arena, out = local.value("ArgandRgba");
    try {
      const color = mix.call(rules, readRGBA(local, frame.argument(0)), readRGBA(local, frame.argument(1)),
        local.float64(frame.argument(2)));
      local.setUnsigned(out, 4, BigInt(packedColor(color)));
    } catch (cause) {
      scope.fail(cause);
    }
    return frame.returnValue(out);
  };
  const callbacks = scope.raw.callbacks(handlers);
  scope.keep(callbacks);
  if (classify) setNativeField(arena, address, type, "classify", callbacks.function("ArgandGlyphInkFn"));
  if (mix) setNativeField(arena, address, type, "mix", callbacks.function("ArgandMixFn"));
  setNativeField(arena, address, type, "user", callbacks.context);
}

/** Run call with a scope for transient mix rule callbacks; a thrown cause is rethrown after the call. */
export function withMixScope<T>(raw: RawAPI, call: (scope: MixScope) => T): T {
  const made: RawCallbacks[] = [], causes: unknown[] = [];
  try {
    const value = call({ raw, keep: callbacks => made.push(callbacks), fail: cause => causes.push(cause) });
    if (causes.length) throw causes[0];
    return value;
  } finally {
    for (const callbacks of made) callbacks.close();
  }
}

export function writeGround(arena: RawArena, address: number, ground?: PlotGround, scope?: MixScope): void {
  if (!ground) return;
  const type = "ArgandPlotGround";
  setNativeField(arena, address, type, "kind", code(arena, ["fill", "beneath"] as const, ground.kind));
  arena.setFloat64(address + arena.api.field(type, "ink_alpha").offset, ground.inkAlpha ?? 0);
  const mix = address + arena.api.field(type, "mix").offset;
  writeMixRules(arena, mix + arena.api.field("ArgandMixOptions", "rules").offset, ground.mix, scope);
}

function writeColorOutput(frame: RawCallbackFrame, index: number, color: Color | undefined | void): void {
  if (color === undefined) return;
  const arena = frame.arena, out = arena.value("ArgandRgba");
  arena.setUnsigned(out, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
  frame.writeOutput(index, out, arena.api.size("ArgandRgba"));
}

function synchronous<T>(value: T): T {
  if (value instanceof Promise) throw new TypeError("Chart callbacks must return synchronously");
  return value;
}

/** Fill an ArgandPlotInk record and register its callback. */
export function plotInkRecord(host: HookHost, arena: RawArena, address: number, ink: PlotInk): Registration {
  const callbacks = host.raw.callbacks({
    "ArgandPlotInk.color": frame => guarded(host, "plotInk", frame, () => {
      const local = frame.arena, at = local.pointer(frame.argument(0)), type = "ArgandPlotInkAt";
      const point = at + local.api.field(type, "point").offset;
      const { offset, size } = local.api.field(type, "now");
      const current = readRGBA(local, local.pointer(frame.argument(1)));
      writeColorOutput(frame, 1, synchronous(ink.color({ index: nativeField(local, at, type, "index"),
        point: { x: local.float64(point), y: local.float64(point + 8) },
        progress: local.float64(at + local.api.field(type, "progress").offset),
        now: local.unsigned(at + offset, size), motion: motionOf(nativeField(local, at, type, "motion")) }, current)));
    }),
  });
  const type = "ArgandPlotInk";
  setNativeField(arena, address, type, "color", callbacks.function("ArgandPlotInk.color"));
  setNativeField(arena, address, type, "user", callbacks.context);
  setNativeField(arena, address, type, "repaint_us", toU64(ink.repaintUs ?? 0n));
  return new Registration(callbacks);
}

/** Register a pie or donut angle rule and fill the options' turn fields. */
export function plotTurnRecord(host: HookHost, arena: RawArena, options: number,
  turn: (offset: Point) => number): Registration {
  const callbacks = host.raw.callbacks({
    "ArgandPlotOptions.turn": frame => guarded(host, "plotTurn", frame, () => {
      const local = frame.arena, offset = frame.argument(0);
      const value = synchronous(turn({ x: local.float64(offset), y: local.float64(offset + 8) }));
      if (typeof value !== "number") throw new TypeError("A turn rule returns a number");
      const out = local.value("double");
      local.setFloat64(out, value);
      frame.writeOutput(1, out, 8);
    }),
  });
  setNativeField(arena, options, "ArgandPlotOptions", "turn", callbacks.function("ArgandPlotOptions.turn"));
  setNativeField(arena, options, "ArgandPlotOptions", "turn_user", callbacks.context);
  return new Registration(callbacks);
}

/** Fill an ArgandDigitsInk record and register its callback. */
export function digitsInkRecord(host: HookHost, arena: RawArena, address: number, ink: DigitsInk): Registration {
  const callbacks = host.raw.callbacks({
    "ArgandDigitsInk.color": frame => guarded(host, "digitsInk", frame, () => {
      const local = frame.arena, segment = frame.argument(0), type = "ArgandDigitsSegment";
      const { offset, size } = local.api.field(type, "now");
      const current = readRGBA(local, local.pointer(frame.argument(1)));
      writeColorOutput(frame, 1, synchronous(ink.color({ slot: nativeField(local, segment, type, "slot"),
        segment: nativeField(local, segment, type, "segment"), now: local.unsigned(segment + offset, size),
        motion: motionOf(nativeField(local, segment, type, "motion")) }, current)));
    }),
  });
  const type = "ArgandDigitsInk";
  setNativeField(arena, address, type, "color", callbacks.function("ArgandDigitsInk.color"));
  setNativeField(arena, address, type, "user", callbacks.context);
  setNativeField(arena, address, type, "repaint_us", toU64(ink.repaintUs ?? 0n));
  return new Registration(callbacks);
}

/** Fill an ArgandDigitsCellFace record and register its callback. */
export function digitsCellFaceRecord(host: HookHost, arena: RawArena, address: number, face: DigitsCellFace): Registration {
  const callbacks = host.raw.callbacks({
    "ArgandDigitsCellFace.cell": frame => guarded(host, "digitsCell", frame, () => {
      const local = frame.arena;
      const character = String.fromCharCode(Number(local.unsigned(frame.argument(0), 1)));
      const x = Number(local.unsigned(frame.argument(1), 4)), y = Number(local.unsigned(frame.argument(2), 4));
      const cell = synchronous(face.cell(character, x, y));
      if (!cell) return;
      const out = local.value("ArgandDigitsCell");
      writeGlyph(local, out + local.api.field("ArgandDigitsCell", "glyph").offset, cell.glyph);
      setNativeField(local, out, "ArgandDigitsCell", "segment", toU32(cell.segment));
      frame.writeOutput(3, out, local.api.size("ArgandDigitsCell"));
    }),
  });
  const type = "ArgandDigitsCellFace";
  setNativeField(arena, address, type, "columns", toU32(face.columns));
  setNativeField(arena, address, type, "rows", toU32(face.rows));
  setNativeField(arena, address, type, "gap", toU32(face.gap ?? 0));
  setNativeField(arena, address, type, "cell", callbacks.function("ArgandDigitsCellFace.cell"));
  setNativeField(arena, address, type, "user", callbacks.context);
  return new Registration(callbacks);
}
