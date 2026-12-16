import type { Color, Point, Size, Style } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { withMixScope, writeMixRules, type MixRules, type MixScope } from "./charts.js";
import { nativeSize, packedColor, pointerSlot, readRGBA, setNativeField, writeCellStyle,
  writeNativeSize } from "./native.js";

/* Cell layers (<argand/cell_layer.h>) and the shared mix and flatten
 * rules (<argand/mix.h>). */

/** One resolved cell: a single scalar (a space for none) over opaque colors. */
export interface LayerCell {
  readonly glyph: string;
  readonly foreground: Color;
  readonly background: Color;
}

export interface CellCompositeOptions {
  readonly origin?: { readonly x: number; readonly y: number };
  readonly pivot?: Point;
  readonly foregroundWeight?: number;
  readonly backgroundWeight?: number;
  /** A source color that contributes nothing; black when omitted. */
  readonly key?: Color;
  readonly rules?: MixRules;
}

/** A grid of resolved terminal cells for painting after sample resolution. Positions outside are ignored. */
export interface CellLayer {
  readonly size: Size;
  fill(cell: LayerCell): void;
  get(at: Point): LayerCell;
  set(at: Point, cell: LayerCell): void;
  /** Stamp a glyph: the background becomes the flattened cell and the ink mixes from it toward color. */
  glyph(at: Point, glyph: string, color: Color, alpha: number, rules?: MixRules): void;
  tint(at: Point, color: Color, alpha: number, flatten?: boolean, rules?: MixRules): void;
  /** Light one braille dot at a sample of the 2 by 4 grid. */
  dot(sample: Point, color: Color, alpha: number, rules?: MixRules): void;
  /** A braille line between cell-unit points. */
  line(from: { readonly x: number; readonly y: number }, to: { readonly x: number; readonly y: number },
    color: Color, alpha: number, rules?: MixRules): void;
  /** Place a local layer onto this one. */
  composite(source: CellLayer, options?: CellCompositeOptions): void;
  close(): void;
}

export interface CellLayers {
  createCellLayer(size: Size): CellLayer;
  /** Mix base toward target by alpha under the rules (argand_rgba_mix). */
  mixRgba(base: Color, target: Color, alpha: number, rules?: MixRules): Color;
  /** The one color a glyph over its style flattens to (argand_glyph_flatten). */
  flattenGlyph(glyph: string, style: Style, rules?: MixRules): Color;
}

type Failure = (code: number) => Error;

function scalarOf(glyph: string, failure: Failure): number {
  const scalar = glyph === "" ? 32 : glyph.codePointAt(0)!;
  if ([...glyph].length > 1) throw failure(1);
  return scalar;
}

function cellSlot(arena: RawArena, cell: LayerCell, failure: Failure): number {
  const type = "ArgandLayerCell", out = arena.value(type);
  setNativeField(arena, out, type, "scalar", scalarOf(cell.glyph, failure));
  setNativeField(arena, out, type, "foreground", packedColor(cell.foreground));
  setNativeField(arena, out, type, "background", packedColor(cell.background));
  return out;
}

function point(arena: RawArena, at: Point): number {
  const out = arena.value("ArgandCellPoint");
  setNativeField(arena, out, "ArgandCellPoint", "x", BigInt.asUintN(32, BigInt(at.x)));
  setNativeField(arena, out, "ArgandCellPoint", "y", BigInt.asUintN(32, BigInt(at.y)));
  return out;
}

function rgba(arena: RawArena, color: Color): number {
  const out = arena.value("ArgandRgba");
  arena.setUnsigned(out, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
  return out;
}

function real(arena: RawArena, value: number): number {
  const out = arena.value("double");
  arena.setFloat64(out, value);
  return out;
}

/* The scope of the cell layer call in progress, for transient mix rule callbacks. */
let mixScope: MixScope | undefined;

function rulesSlot(arena: RawArena, rules?: MixRules): number {
  const out = arena.value("ArgandMixRules");
  writeMixRules(arena, out, rules, mixScope);
  return out;
}

function scoped<T>(raw: RawAPI, call: () => T): T {
  const outer = mixScope;
  try {
    return withMixScope(raw, scope => {
      mixScope = scope;
      return call();
    });
  } finally {
    mixScope = outer;
  }
}

export function cellLayerBindings(raw: RawAPI, failure: Failure): CellLayers {
  const handles = new WeakMap<CellLayer, () => number>();
  function createCellLayer(size: Size): CellLayer {
    let handle = raw.withArena(arena => {
      const cells = arena.value("ArgandCellSize"), out = arena.value("pointer");
      writeNativeSize(arena, cells, size);
      arena.result("argand_cell_layer_create", pointerSlot(arena, 0), cells, pointerSlot(arena, out));
      return arena.pointer(out);
    });
    const live = () => {
      if (!handle) throw failure(5);
      return handle;
    };
    const use = <T>(call: (arena: RawArena, layer: number) => T): T =>
      scoped(raw, () => raw.withArena(arena => call(arena, pointerSlot(arena, live()))));
    const layer: CellLayer = Object.freeze<CellLayer>({
      get size() { return use((arena, native) => nativeSize(arena, arena.call("argand_cell_layer_size", native))); },
      fill: cell => use((arena, native) => arena.result("argand_cell_layer_fill", native, cellSlot(arena, cell, failure))),
      get: at => use((arena, native) => {
        const type = "ArgandLayerCell", out = arena.value(type);
        arena.result("argand_cell_layer_get", native, point(arena, at), pointerSlot(arena, out));
        const scalar = Number(arena.unsigned(out + arena.api.field(type, "scalar").offset, 4));
        return { glyph: String.fromCodePoint(scalar), foreground: readRGBA(arena, out + arena.api.field(type, "foreground").offset),
          background: readRGBA(arena, out + arena.api.field(type, "background").offset) };
      }),
      set: (at, cell) => use((arena, native) =>
        arena.result("argand_cell_layer_set", native, point(arena, at), cellSlot(arena, cell, failure))),
      glyph: (at, glyph, color, alpha, rules) => use((arena, native) => {
        const scalar = arena.value("uint32_t");
        arena.setUnsigned(scalar, 4, BigInt(scalarOf(glyph, failure)));
        arena.result("argand_cell_layer_glyph", native, point(arena, at), scalar, rgba(arena, color), real(arena, alpha),
          rulesSlot(arena, rules));
      }),
      tint: (at, color, alpha, flatten = false, rules) => use((arena, native) => {
        const flag = arena.value("_Bool");
        arena.setUnsigned(flag, arena.api.size("_Bool"), flatten ? 1n : 0n);
        arena.result("argand_cell_layer_tint", native, point(arena, at), rgba(arena, color), real(arena, alpha), flag,
          rulesSlot(arena, rules));
      }),
      dot: (sample, color, alpha, rules) => use((arena, native) =>
        arena.result("argand_cell_layer_dot", native, point(arena, sample), rgba(arena, color), real(arena, alpha),
          rulesSlot(arena, rules))),
      line: (from, to, color, alpha, rules) => use((arena, native) =>
        arena.result("argand_cell_layer_line", native, real(arena, from.x), real(arena, from.y), real(arena, to.x),
          real(arena, to.y), rgba(arena, color), real(arena, alpha), rulesSlot(arena, rules))),
      composite: (source, options = {}) => use((arena, native) => {
        const other = handles.get(source);
        if (!other) throw failure(1);
        const type = "ArgandCellCompositeOptions", settings = arena.call("argand_cell_composite_options_default");
        const at = (name: string) => settings + arena.api.field(type, name).offset;
        if (options.origin) {
          arena.setFloat64(at("origin_x"), options.origin.x);
          arena.setFloat64(at("origin_y"), options.origin.y);
        }
        if (options.pivot) {
          setNativeField(arena, at("pivot"), "ArgandCellPoint", "x", BigInt.asUintN(32, BigInt(options.pivot.x)));
          setNativeField(arena, at("pivot"), "ArgandCellPoint", "y", BigInt.asUintN(32, BigInt(options.pivot.y)));
        }
        if (options.foregroundWeight !== undefined) arena.setFloat64(at("foreground_weight"), options.foregroundWeight);
        if (options.backgroundWeight !== undefined) arena.setFloat64(at("background_weight"), options.backgroundWeight);
        if (options.key) setNativeField(arena, settings, type, "key", packedColor(options.key));
        writeMixRules(arena, at("rules"), options.rules, mixScope);
        arena.result("argand_cell_layer_composite", native, pointerSlot(arena, other()), pointerSlot(arena, settings));
      }),
      close() {
        if (!handle) return;
        const native = handle;
        handle = 0;
        raw.withArena(arena => arena.call("argand_cell_layer_destroy", pointerSlot(arena, native)));
      },
    });
    handles.set(layer, live);
    return layer;
  }
  return {
    createCellLayer,
    mixRgba: (base, target, alpha, rules) => scoped(raw, () => raw.withArena(arena => readRGBA(arena,
      arena.call("argand_rgba_mix", rgba(arena, base), rgba(arena, target), real(arena, alpha),
        pointerSlot(arena, rulesSlot(arena, rules)))))),
    flattenGlyph: (glyph, style, rules) => scoped(raw, () => raw.withArena(arena => {
      const cell = arena.value("ArgandCellStyle");
      writeCellStyle(arena, cell, style);
      return readRGBA(arena, arena.call("argand_glyph_flatten", arena.byteView(glyph), cell, pointerSlot(arena, rulesSlot(arena, rules))));
    })),
  };
}
