import type { Color, OffscreenFrame, Size, Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { packedColor, pointerSlot, setNativeField, toU32, toU64, writeNativeSize } from "./native.js";
import { posePointer, writeFlightPlan, type CameraPose, type FlightPlan } from "./math.js";
import { field, writeVector } from "./spatial.js";
import { colorArray, writeCellStars, writeTwinkle, type CellStars, type Twinkle } from "./twinkle.js";

/* Data-only backdrops (<argand/backdrop.h>, spatial module): stock
 * starfields and twinkling cells under a view that can fly a plan. */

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

function choice(names: readonly string[], value: string | undefined, failure: Failure): number {
  if (value === undefined) return 0;
  const index = names.indexOf(value);
  if (index < 0) throw failure(1);
  return index;
}

function writeView(arena: RawArena, address: number, view: BackdropView, failure: Failure): void {
  const type = "ArgandBackdropView";
  writeNativeSize(arena, field(arena, address, type, "size"), view.size);
  setNativeField(arena, address, type, "time", toU64(view.time ?? 0n));
  setNativeField(arena, address, type, "background", packedColor(view.background ?? [0, 0, 0, 255]));
  const pose = (name: string, value: CameraPose) =>
    arena.write(field(arena, address, type, name), arena.read(posePointer(arena, value), arena.api.size("ArgandCameraPose")));
  if (view.camera) pose("camera", view.camera);
  if (view.previous) {
    pose("previous", view.previous);
    setNativeField(arena, address, type, "has_previous", 1);
  }
  arena.setFloat64(field(arena, address, type, "fov_degrees"), view.fovDegrees ?? 0);
  arena.setFloat64(field(arena, address, type, "near_depth"), view.nearDepth ?? 0);
  arena.setFloat64(field(arena, address, type, "far_depth"), view.farDepth ?? 0);
  if (view.flight) setNativeField(arena, address, type, "flight", writeFlightPlan(arena, view.flight, failure));
  setNativeField(arena, address, type, "flight_start_us", toU64(view.flightStartUs ?? 0n));
  setNativeField(arena, address, type, "exposure_us", toU64(view.exposureUs ?? 0n));
}

function writeStars(arena: RawArena, address: number, layer: StarLayer, failure: Failure): void {
  const type = "ArgandStarfield";
  setNativeField(arena, address, type, "source", choice(["lattice", "list"], layer.source, failure));
  arena.setFloat64(field(arena, address, type, "cell_size"), layer.cellSize ?? 0);
  arena.setFloat64(field(arena, address, type, "radius"), layer.radius ?? 0);
  setNativeField(arena, address, type, "per_cell", toU32(layer.perCell ?? 0));
  setNativeField(arena, address, type, "max_extent", toU32(layer.maxExtent ?? 0));
  setNativeField(arena, address, type, "cull", choice(["sphere", "cube"], layer.cull, failure));
  setNativeField(arena, address, type, "mirror_z", layer.mirrorZ ? 1 : 0);
  setNativeField(arena, address, type, "count", toU32(layer.count ?? 0));
  setNativeField(arena, address, type, "output", choice(["glyphs", "dots"], layer.output, failure));
  arena.setFloat64(field(arena, address, type, "trail_limit"), layer.trailLimit ?? 0);
  const style = layer.style ?? {}, styleType = "ArgandStarStyle", record = field(arena, address, type, "style");
  setNativeField(arena, record, styleType, "color", packedColor(style.color ?? [0, 0, 0, 0]));
  setNativeField(arena, record, styleType, "palette", colorArray(arena, style.palette));
  setNativeField(arena, record, styleType, "palette_count", style.palette?.length ?? 0);
  setNativeField(arena, record, styleType, "peak", packedColor(style.peak ?? [0, 0, 0, 0]));
  if (style.glyph !== undefined && [...style.glyph].length !== 1) throw failure(1);
  setNativeField(arena, record, styleType, "glyph", style.glyph?.codePointAt(0) ?? 0);
  arena.setFloat64(field(arena, record, styleType, "alpha"), style.alpha ?? 0);
  arena.setFloat64(field(arena, record, styleType, "trail_alpha"), style.trailAlpha ?? 0);
  writeTwinkle(arena, field(arena, record, styleType, "twinkle"), style.twinkle, failure);
  const graded = style.glyphs ?? [];
  if (graded.length > 3 || graded.some(glyph => glyph !== undefined && [...glyph].length !== 1)) throw failure(1);
  graded.forEach((glyph, index) =>
    arena.setUnsigned(field(arena, record, styleType, "glyphs") + 4 * index, 4, BigInt(glyph?.codePointAt(0) ?? 0)));
  setNativeField(arena, record, styleType, "trail_by_light", style.trailByLight ? 1 : 0);
  const drift = layer.drift ?? {}, driftType = "ArgandStarDrift", motion = field(arena, address, type, "drift");
  if (drift.velocity) writeVector(arena, field(arena, motion, driftType, "velocity"), drift.velocity);
  arena.setFloat64(field(arena, motion, driftType, "wrap"), drift.wrap ?? 0);
  setNativeField(arena, motion, driftType, "trail_us", toU64(drift.trailUs ?? 0n));
}

/** An ArgandBackdropOptions record with every array it points at in arena, which must outlive every native read. */
export function writeBackdropOptions(arena: RawArena, options: BackdropOptions, failure: Failure): number {
  const type = "ArgandBackdropOptions", layerType = "ArgandBackdropLayer", out = arena.value(type);
  const size = arena.api.size(layerType), layers = options.layers;
  const base = layers.length ? arena.allocate(size * layers.length) : 0;
  layers.forEach((layer, index) => {
    const record = base + index * size;
    if (layer.kind === "stars") {
      setNativeField(arena, record, layerType, "kind", Number(arena.api.constant("ARGAND_BACKDROP_LAYER_STARS")));
      writeStars(arena, field(arena, record, layerType, "stars"), layer, failure);
    } else if (layer.kind === "cells") {
      setNativeField(arena, record, layerType, "kind", Number(arena.api.constant("ARGAND_BACKDROP_LAYER_CELLS")));
      writeCellStars(arena, field(arena, field(arena, record, layerType, "cells"), "ArgandBackdropCells", "stars"),
        layer.stars ?? {}, failure);
    } else throw failure(1);
  });
  setNativeField(arena, out, type, "layers", base);
  setNativeField(arena, out, type, "count", layers.length);
  writeView(arena, field(arena, out, type, "view"), options.view, failure);
  setNativeField(arena, out, type, "repaint_us", toU64(options.repaintUs ?? 0n));
  return out;
}

export function backdropBindings(raw: RawAPI, failure: Failure, createFrame: (size: Size) => OffscreenFrame,
  frameHandle: (frame: OffscreenFrame, use: (handle: number) => void) => void): Backdrops {
  const spatial = () => {
    if (!raw.signature("argand_backdrop_render")) throw failure(7);
  };
  return Object.freeze({
    renderBackdrop(options: BackdropOptions): OffscreenFrame {
      spatial();
      const frame = createFrame(options.view.size);
      try {
        raw.withArena(arena => {
          const record = writeBackdropOptions(arena, options, failure), type = "ArgandBackdropOptions";
          frameHandle(frame, handle => arena.result("argand_backdrop_render", pointerSlot(arena, arena.pointer(field(arena, record, type, "layers"))),
            sizeOf(arena, options.layers.length), pointerSlot(arena, field(arena, record, type, "view")), pointerSlot(arena, handle)));
        });
        return frame;
      } catch (cause) {
        frame.close();
        throw cause;
      }
    },
    backdropAnimates(options: BackdropOptions): boolean {
      spatial();
      return raw.withArena(arena => {
        const record = writeBackdropOptions(arena, options, failure), type = "ArgandBackdropOptions";
        const result = arena.call("argand_backdrop_animates", pointerSlot(arena, arena.pointer(field(arena, record, type, "layers"))),
          sizeOf(arena, options.layers.length), pointerSlot(arena, field(arena, record, type, "view")));
        return arena.unsigned(result, arena.api.size("_Bool")) !== 0n;
      });
    },
  });
}

function sizeOf(arena: RawArena, count: number): number {
  const address = arena.value("size_t");
  arena.setUnsigned(address, arena.api.size("size_t"), BigInt(count));
  return address;
}
