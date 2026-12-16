import type { Color } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64 } from "./native.js";

/* Twinkle and stock twinkling cells (<argand/twinkle.h>): plain data in
 * the core library. */

type Failure = (code: number) => Error;

const shapes = ["none", "sine", "pulse", "envelope"] as const;
export type TwinkleShape = typeof shapes[number];

/** A light's brightness over time. Each light's period is periodUs plus its
 * variation's share of periodRangeUs. A zero peak is 1; "none", or a zero
 * period, is a steady light at 1. A pulse flares once a period, sharper with
 * the exponent (zero: 8); an envelope is lit for duty of the period (zero:
 * 0.5), rising for attack of the lit time (zero: 0.35). */
export interface Twinkle {
  readonly shape: TwinkleShape;
  readonly periodUs?: bigint;
  readonly periodRangeUs?: bigint;
  readonly floor?: number;
  readonly peak?: number;
  readonly exponent?: number;
  readonly duty?: number;
  readonly attack?: number;
}

/** Stock twinkling cells fixed to the screen. A cell holds a star with
 * probability density (zero: 0.03), chosen by a hash of seed and the cell.
 * The star draws one of glyphs (single scalars; empty: a middle dot, a
 * period, a plus and an asterisk) in one of palette (empty: color, or a pale
 * white when that is omitted or transparent), at alpha (zero: 1) times the
 * twinkle. */
export interface CellStars {
  readonly seed?: number;
  readonly density?: number;
  readonly glyphs?: string;
  readonly palette?: readonly Color[];
  readonly color?: Color;
  readonly alpha?: number;
  readonly twinkle?: Twinkle;
}

/** One sampled cell of a sky of cell stars. */
export interface CellStar {
  /** False for an empty cell or a star whose light is out. */
  readonly visible: boolean;
  readonly glyph: string;
  readonly color: Color;
  readonly alpha: number;
}

export interface TwinkleLevel {
  readonly level: number;
  /** How far the light is from floor (0) toward peak (1). */
  readonly rise: number;
}

export interface Twinkles {
  /** The brightness in [0, 1] at time of a light with phase and variation in [0, 1). Undefined, or an invalid
   * twinkle, is a steady light at 1. */
  twinkleLevel(twinkle: Twinkle | undefined, time: bigint, phase?: number, variation?: number): TwinkleLevel;
  twinkleValid(twinkle: Twinkle): boolean;
  cellStarsValid(stars: CellStars): boolean;
  /** The star of cell (x, y) at time: the pure function a backdrop cell layer and a prompt draw from. */
  sampleCellStars(stars: CellStars, time: bigint, x: number, y: number): CellStar;
}

const at = (arena: RawArena, address: number, type: string, name: string) => address + arena.api.field(type, name).offset;

export function writeTwinkle(arena: RawArena, address: number, twinkle: Twinkle | undefined, failure: Failure): void {
  if (!twinkle) return;
  const type = "ArgandTwinkle", shape = shapes.indexOf(twinkle.shape);
  if (shape < 0) throw failure(1);
  setNativeField(arena, address, type, "shape", shape);
  setNativeField(arena, address, type, "period_us", toU64(twinkle.periodUs ?? 0n));
  setNativeField(arena, address, type, "period_range_us", toU64(twinkle.periodRangeUs ?? 0n));
  for (const name of ["floor", "peak", "exponent", "duty", "attack"] as const) {
    arena.setFloat64(at(arena, address, type, name), twinkle[name] ?? 0);
  }
}

/** A Color array in arena; zero when empty. */
export function colorArray(arena: RawArena, colors: readonly Color[] | undefined): number {
  if (!colors?.length) return 0;
  const size = arena.api.size("ArgandRgba"), base = arena.allocate(size * colors.length);
  colors.forEach((color, index) => arena.setUnsigned(base + index * size, 4, BigInt(packedColor(color))));
  return base;
}

/** Fill an ArgandCellStars record; its glyph and palette arrays live in arena, which must outlive every native read. */
export function writeCellStars(arena: RawArena, address: number, stars: CellStars, failure: Failure): void {
  const type = "ArgandCellStars";
  const scalars = [...(stars.glyphs ?? "")].map(glyph => glyph.codePointAt(0)!);
  const glyphs = scalars.length ? arena.allocate(4 * scalars.length) : 0;
  scalars.forEach((scalar, index) => arena.setUnsigned(glyphs + 4 * index, 4, BigInt(scalar)));
  setNativeField(arena, address, type, "seed", toU32(stars.seed ?? 0));
  arena.setFloat64(at(arena, address, type, "density"), stars.density ?? 0);
  setNativeField(arena, address, type, "glyphs", glyphs);
  setNativeField(arena, address, type, "glyph_count", scalars.length);
  setNativeField(arena, address, type, "palette", colorArray(arena, stars.palette));
  setNativeField(arena, address, type, "palette_count", stars.palette?.length ?? 0);
  setNativeField(arena, address, type, "color", packedColor(stars.color ?? [0, 0, 0, 0]));
  arena.setFloat64(at(arena, address, type, "alpha"), stars.alpha ?? 0);
  writeTwinkle(arena, at(arena, address, type, "twinkle"), stars.twinkle, failure);
}

function int32Slot(arena: RawArena, value: number): number {
  if (!Number.isInteger(value) || value < -0x80000000 || value > 0x7fffffff) throw new RangeError("Expected a signed 32-bit integer");
  const address = arena.value("uint32_t"); // the bits of an int32_t argument
  arena.setUnsigned(address, 4, BigInt.asUintN(32, BigInt(value)));
  return address;
}

function real(arena: RawArena, value: number): number {
  const address = arena.value("double");
  arena.setFloat64(address, value);
  return address;
}

export function twinkleBindings(raw: RawAPI, failure: Failure): Twinkles {
  const bool = (arena: RawArena, address: number) => arena.unsigned(address, arena.api.size("_Bool")) !== 0n;
  const twinklePointer = (arena: RawArena, twinkle: Twinkle) => {
    const record = arena.value("ArgandTwinkle");
    writeTwinkle(arena, record, twinkle, failure);
    return pointerSlot(arena, record);
  };
  const starsPointer = (arena: RawArena, stars: CellStars) => {
    const record = arena.value("ArgandCellStars");
    writeCellStars(arena, record, stars, failure);
    return pointerSlot(arena, record);
  };
  return Object.freeze({
    twinkleLevel: (twinkle: Twinkle | undefined, time: bigint, phase = 0, variation = 0) => raw.withArena(arena => {
      const rise = arena.value("double"), time64 = arena.value("uint64_t");
      arena.setUnsigned(time64, 8, toU64(time));
      const level = arena.float64(arena.call("argand_twinkle_level", twinkle ? twinklePointer(arena, twinkle) : pointerSlot(arena, 0),
        time64, real(arena, phase), real(arena, variation), pointerSlot(arena, rise)));
      return { level, rise: arena.float64(rise) };
    }),
    twinkleValid: (twinkle: Twinkle) => raw.withArena(arena => bool(arena, arena.call("argand_twinkle_valid", twinklePointer(arena, twinkle)))),
    cellStarsValid: (stars: CellStars) => raw.withArena(arena =>
      bool(arena, arena.call("argand_cell_stars_valid", starsPointer(arena, stars)))),
    sampleCellStars: (stars: CellStars, time: bigint, x: number, y: number) => raw.withArena(arena => {
      const visible = arena.value("_Bool"), scalar = arena.value("uint32_t"), color = arena.value("ArgandRgba");
      const alpha = arena.value("double"), time64 = arena.value("uint64_t");
      arena.setUnsigned(time64, 8, toU64(time));
      arena.result("argand_cell_stars_sample", starsPointer(arena, stars), time64, int32Slot(arena, x), int32Slot(arena, y),
        pointerSlot(arena, visible), pointerSlot(arena, scalar), pointerSlot(arena, color), pointerSlot(arena, alpha));
      const code = Number(arena.unsigned(scalar, 4));
      return { visible: bool(arena, visible), glyph: code ? String.fromCodePoint(code) : "", color: readRGBA(arena, color),
        alpha: arena.float64(alpha) };
    }),
  });
}
