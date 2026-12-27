import type { CellGlyphs, Color, ColorInterpolation, ColorSpace, CompositeOptions, GamutPolicy, Gradient, Point, SampledCell,
  Size, Style, Utf8, WidthPolicy } from "./index.js";
import type { RawArena } from "./raw.js";
import { nativeField, packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64, valueArray, writeCellPoint, writeNativeSize,
  writePaintColor } from "./native.js";

/* Gradients in characters (<argand/gradient_fill.h>, <argand/gradient_view.h>), what the terminal shows
 * (<argand/color.h>), and the color records they are written with. */

export const gradientShapes = ["linear", "radial", "conic", "diamond"] as const;
export type GradientShape = typeof gradientShapes[number];

/** "foreground" colors only the characters that stand; "both" also the ground, and "cell" chooses the character of a
 * cell, so that the gradient is finer than one and mixes the colors of a palette. */
export const gradientTargets = ["background", "foreground", "both", "cell"] as const;
export type GradientTarget = typeof gradientTargets[number];

/** "subcell" mixes the pictures inside the cells and draws the result with the characters of `glyphs`. A single color, a
 * canvas and a mesh have no such picture, and refuse it. */
export const compositeMethods = ["channels", "subcell"] as const;
export type CompositeMethod = typeof compositeMethods[number];

export const colorDepths = ["truecolor", "palette", "mono"] as const;
export type ColorDepth = typeof colorDepths[number];

/** What a terminal shows. Nothing said is a terminal of true color. */
export interface TerminalColors {
  readonly depth?: ColorDepth;
  /** At most 256. None, with the depth "palette", are xterm's. */
  readonly palette?: readonly Color[];
  /** What lies beneath a translucent color. */
  readonly matte?: Color;
  /** It shows no UTF-8. */
  readonly ascii?: boolean;
  readonly width?: WidthPolicy;
  /** "halfBlocks" and "braille", where it has none of those. */
  readonly lacks?: readonly CellGlyphs[];
}

export interface CellFitOptions {
  /** None are the finest that the terminal shows. */
  readonly glyphs?: readonly CellGlyphs[];
  readonly terminal?: TerminalColors;
  /** Where the cell is, so that the dots which mix two colors do not line up with those of its neighbors. */
  readonly cell?: Point;
  /** What the samples are averaged and compared in: `oklab` without one, or `oklch`, `linearSrgb` or `srgb`. */
  readonly space?: ColorSpace;
  /** What becomes of a mean in OKLab that lies outside sRGB. Without it, it is clipped. */
  readonly gamut?: GamutPolicy;
}

/** A gradient over a rectangle of cells. */
export interface GradientFill {
  readonly gradient: Gradient;
  readonly shape?: GradientShape;
  /** In cells from the upper left, x and y. Without them it runs from the left edge to the right, or from the center to
   * the middle of the right edge. */
  readonly from?: readonly [number, number];
  readonly to?: readonly [number, number];
  /** Without it, or without its `space` or `gamut`, the colors mix in OKLab, or in OKLCH where `hue` names a direction,
   * and come into the gamut by their chroma. The gradient's own does not count. */
  readonly interpolation?: ColorInterpolation;
  readonly target?: GradientTarget;
  /** "cell": none are the glyph style of the tree, or the finest. */
  readonly glyphs?: readonly CellGlyphs[];
  /** How it lies over what is there. */
  readonly composite?: CompositeOptions;
  /** "both": another gradient for the ground. */
  readonly background?: Gradient;
  /** "both": how far the ground is ahead of the letters. */
  readonly offset?: number;
  /** The height of a cell over its width; without it what the host told, or 2. */
  readonly aspect?: number;
  /** A surface's fill: of what is written. Zero leaves each cell the owner it has. */
  readonly owner?: bigint;
  /** "cell": without it what the tree was told. */
  readonly terminal?: TerminalColors;
}

/** A label whose letters take a gradient, along the text as it is laid out. */
export interface GradientText {
  readonly text: Utf8;
  readonly style?: Style;
  readonly link?: Utf8;
  readonly letters?: number;
  /** The target is "foreground", or not said. */
  readonly ink: GradientFill;
  /** The ground of the whole component, with the target "background" or "cell". */
  readonly under?: GradientFill;
}

const glyphBits: Readonly<Record<CellGlyphs, number>> = { quadrants: 1, sextants: 2, octants: 4, eighths: 8, wedges: 16, finest: 27,
  shapes: 32, shades: 64, shapesSextants: 128, glow: 256, halfBlocks: 512, braille: 1024 };

/** The native bits of the sets. A name that is none is a bit that the SDK refuses. */
export function cellGlyphs(sets: readonly CellGlyphs[] = []): number {
  return sets.reduce((all, set) => all | (Object.hasOwn(glyphBits, set) ? glyphBits[set] : 0x40000000), 0);
}

function nameCode<Name extends string>(names: readonly Name[], name: Name | undefined): number {
  const index = name === undefined ? 0 : names.indexOf(name);
  return index < 0 ? names.length : index;
}

export function writeColorInterpolation(arena: RawArena, address: number, value: ColorInterpolation = {}): void {
  const type = "ArgandColorInterpolation";
  setNativeField(arena, address, type, "space", toU32(value.space ?? 0));
  setNativeField(arena, address, type, "gamut", toU32(value.gamut ?? 0));
  setNativeField(arena, address, type, "hue", toU32(value.hue ?? 0));
  setNativeField(arena, address, type, "alpha", toU32(value.alpha ?? 0));
}

export function writeComposite(arena: RawArena, address: number, options: CompositeOptions): void {
  const type = "ArgandCompositeOptions";
  setNativeField(arena, address, type, "blend", toU32(options.blend ?? 0));
  setNativeField(arena, address, type, "operation", toU32(options.operation ?? 0));
  setNativeField(arena, address, type, "space", toU32(options.space ?? 1 /* linear sRGB */));
  setNativeField(arena, address, type, "gamut", toU32(options.gamut ?? 0));
  setNativeField(arena, address, type, "hue", toU32(options.hue ?? 0));
  setNativeField(arena, address, type, "seed", toU64(options.seed ?? 0n));
  setNativeField(arena, address, type, "sample_index", toU64(options.sampleIndex ?? 0n));
  setNativeField(arena, address, type, "method", nameCode(compositeMethods, options.method));
  setNativeField(arena, address, type, "glyphs", cellGlyphs(options.glyphs));
}

export function compositePointer(arena: RawArena, options: CompositeOptions | undefined): number {
  if (!options) return pointerSlot(arena, 0);
  const address = arena.value("ArgandCompositeOptions");
  writeComposite(arena, address, options);
  return pointerSlot(arena, address);
}

export function writeGradient(arena: RawArena, address: number, gradient: Gradient): void {
  const type = "ArgandGradient";
  const stopType = "ArgandGradientStop";
  const stops = gradient.stops;
  const count = toU32(stops.length);
  const size = arena.api.size(stopType);
  const array = count ? arena.allocate(count * size) : 0;
  for (let index = 0; index < count; index++) {
    const stop = stops[index];
    const at = array + index * size;
    arena.setFloat64(at + arena.api.field(stopType, "position").offset, stop.position);
    writePaintColor(arena, at + arena.api.field(stopType, "color").offset, stop.color);
    setNativeField(arena, at, stopType, "from_here", toU32(stop.easing ?? 0));
  }
  setNativeField(arena, address, type, "stops", array);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "address", toU32(gradient.address ?? 0));
  writeColorInterpolation(arena, address + arena.api.field(type, "interpolation").offset, gradient.interpolation);
}

export function writePalette(arena: RawArena, address: number, palette: readonly Color[]): void {
  const type = "ArgandPaletteView";
  const count = toU32(palette.length);
  const size = arena.api.size("ArgandRgba");
  const array = count ? arena.allocate(count * size) : 0;
  for (let index = 0; index < count; index++) {
    arena.setUnsigned(array + index * size, size, BigInt(packedColor(palette[index])));
  }
  setNativeField(arena, address, type, "colors", array);
  setNativeField(arena, address, type, "count", count);
}

function writeTerminal(arena: RawArena, address: number, colors: TerminalColors): void {
  const type = "ArgandTerminalColors";
  const width = address + arena.api.field(type, "width").offset;
  setNativeField(arena, address, type, "depth", nameCode(colorDepths, colors.depth));
  writePalette(arena, address + arena.api.field(type, "palette").offset, colors.palette ?? []);
  setNativeField(arena, address, type, "matte", packedColor(colors.matte ?? [0, 0, 0, 0]));
  setNativeField(arena, address, type, "ascii", colors.ascii ? 1 : 0);
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", toU32(colors.width?.ambiguous ?? 0));
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", toU32(colors.width?.emoji ?? 0));
  setNativeField(arena, address, type, "lacks", cellGlyphs(colors.lacks));
}

export function setTreeTerminalColors(arena: RawArena, tree: number, colors: TerminalColors): void {
  const address = arena.value("ArgandTerminalColors");
  writeTerminal(arena, address, colors);
  arena.result("argand_tree_set_terminal_colors", tree, pointerSlot(arena, address));
}

export function treeTerminalColors(arena: RawArena, tree: number): Required<TerminalColors> {
  const type = "ArgandTerminalColors", view = "ArgandPaletteView", out = arena.value(type);
  arena.result("argand_tree_terminal_colors", tree, pointerSlot(arena, out));
  const palette = out + arena.api.field(type, "palette").offset, width = out + arena.api.field(type, "width").offset;
  const first = nativeField(arena, palette, view, "colors"), lacks = nativeField(arena, out, type, "lacks");
  return {
    depth: colorDepths[nativeField(arena, out, type, "depth")],
    palette: Array.from({ length: nativeField(arena, palette, view, "count") },
      (_, index) => readRGBA(arena, first + index * arena.api.size("ArgandRgba"))),
    matte: readRGBA(arena, out + arena.api.field(type, "matte").offset),
    ascii: nativeField(arena, out, type, "ascii") !== 0,
    width: { ambiguous: nativeField(arena, width, "ArgandWidthPolicy", "ambiguous") as 0 | 1 | 2,
      emoji: nativeField(arena, width, "ArgandWidthPolicy", "emoji") as 0 | 1 | 2 },
    lacks: (["halfBlocks", "braille"] as const).filter(set => lacks & glyphBits[set]),
  };
}

/** The samples of argand_cell_fit and argand_cell_fit_for, the grid, and the options of the latter. */
export function cellSamples(arena: RawArena, samples: readonly Color[]): number {
  const stride = arena.api.size("ArgandRgba"), input = valueArray(arena, "ArgandRgba", samples.length);
  samples.forEach((color, index) => arena.setUnsigned(input + index * stride, stride, BigInt(packedColor(color))));
  return pointerSlot(arena, input);
}

export function fitCellFor(arena: RawArena, samples: readonly Color[], grid: Size, options: CellFitOptions,
  read: (address: number) => SampledCell): SampledCell {
  const type = "ArgandCellFitOptions", record = arena.value(type), size = arena.value("ArgandCellSize"),
    out = arena.value("ArgandSampledCell");
  writeNativeSize(arena, size, grid);
  setNativeField(arena, record, type, "glyphs", cellGlyphs(options.glyphs));
  writeTerminal(arena, record + arena.api.field(type, "terminal").offset, options.terminal ?? {});
  writeCellPoint(arena, record + arena.api.field(type, "cell").offset, options.cell ?? { x: 0, y: 0 });
  if (options.space !== undefined) {
    setNativeField(arena, record, type, "set", 1);        /* ARGAND_CELL_FIT_SET_SPACE. */
    setNativeField(arena, record, type, "space", options.space);
  }
  setNativeField(arena, record, type, "gamut", options.gamut ?? 0);
  arena.result("argand_cell_fit_for", cellSamples(arena, samples), size, pointerSlot(arena, record), pointerSlot(arena, out));
  return read(out);
}

function writeFill(arena: RawArena, address: number, fill: GradientFill): void {
  const type = "ArgandGradientFill", at = (field: string) => address + arena.api.field(type, field).offset;
  const pointed = (native: string, write: (target: number) => void) => {
    const target = arena.value(native);
    write(target);
    return target;
  };
  writeGradient(arena, at("gradient"), fill.gradient);
  setNativeField(arena, address, type, "shape", nameCode(gradientShapes, fill.shape));
  for (const [name, [x, y]] of [["from", fill.from ?? [0, 0]], ["to", fill.to ?? [0, 0]]] as const) {
    arena.setFloat64(at(name) + arena.api.field("ArgandPoint", "x").offset, x);
    arena.setFloat64(at(name) + arena.api.field("ArgandPoint", "y").offset, y);
  }
  /* ARGAND_COLOR_DEFAULT and ARGAND_GAMUT_DEFAULT: a zero would be sRGB and clip. */
  if (fill.interpolation) {
    const { space = 7, gamut = 3, hue, alpha } = fill.interpolation;
    writeColorInterpolation(arena, at("interpolation"), { space, gamut, hue, alpha });
  }
  setNativeField(arena, address, type, "target", nameCode(gradientTargets, fill.target));
  setNativeField(arena, address, type, "glyphs", cellGlyphs(fill.glyphs));
  if (fill.composite) writeComposite(arena, at("composite"), fill.composite);
  const background = fill.background, terminal = fill.terminal;
  if (background) {
    setNativeField(arena, address, type, "background", pointed("ArgandGradient", target => writeGradient(arena, target, background)));
  }
  arena.setFloat64(at("offset"), fill.offset ?? 0);
  arena.setFloat64(at("aspect"), fill.aspect ?? 0);
  /* ARGAND_GRADIENT_SET_INTERPOLATION and ARGAND_GRADIENT_SET_COMPOSITE. */
  setNativeField(arena, address, type, "set", (fill.interpolation ? 1 : 0) | (fill.composite ? 2 : 0));
  setNativeField(arena, address, type, "owner", toU64(fill.owner ?? 0n));
  if (terminal) {
    setNativeField(arena, address, type, "terminal",
      pointed("ArgandTerminalColors", target => writeTerminal(arena, target, terminal)));
  }
}

export function gradientFill(arena: RawArena, fill: GradientFill): number {
  const address = arena.value("ArgandGradientFill");
  writeFill(arena, address, fill);
  return pointerSlot(arena, address);
}

/** `label` writes the text's own record where it is told. */
export function gradientText(arena: RawArena, text: GradientText, label: (address: number) => void): number {
  const type = "ArgandGradientTextOptions", address = arena.value(type);
  label(address + arena.api.field(type, "label").offset);
  writeFill(arena, address + arena.api.field(type, "ink").offset, text.ink);
  if (text.under) setNativeField(arena, address, type, "under", arena.pointer(gradientFill(arena, text.under)));
  return pointerSlot(arena, address);
}
