import type { Color, CompositeOptions, Style, Utf8 } from "./index.js";
import type { RawArena } from "./raw.js";
import { writeComposite } from "./gradients.js";
import { packedColor, pointerSlot, setNativeField, toU32, writeCellStyle } from "./native.js";

/* Glass (<argand/glass.h>) and cells that are laid over cells (<argand/cell_blend.h>). */

/** A pane over what is on the screen. */
export interface Glass {
  /** The color of the glass, with the alpha it has. */
  readonly tint?: Color;
  /** How far what lies beneath is blurred, in columns, up to 64. Letters in it are no longer to be read. */
  readonly frost?: number;
  /** How far what lies beneath is moved, in columns and rows, in parts of a cell too. */
  readonly refraction?: readonly [number, number];
  /** Without it the tint is mixed inside the cells ("subcell"), in OKLab, and comes into the gamut by its chroma.
   * The method "channels" keeps each character as it is. */
  readonly composite?: CompositeOptions;
}

/** A cell to lay over another. Without a glyph it is a ground alone. */
export interface BlendedCell {
  readonly glyph?: Utf8;
  /** One, or two for a wide character. Without it, one where there is a glyph. */
  readonly columns?: number;
  readonly style: Style;
}

export function writeGlass(arena: RawArena, address: number, glass: Glass): void {
  const type = "ArgandGlass";
  if (glass.tint) setNativeField(arena, address, type, "tint", packedColor(glass.tint));
  arena.setFloat64(address + arena.api.field(type, "frost").offset, glass.frost ?? 0);
  const moved = address + arena.api.field(type, "refraction").offset;
  arena.setFloat64(moved + arena.api.field("ArgandPoint", "x").offset, glass.refraction?.[0] ?? 0);
  arena.setFloat64(moved + arena.api.field("ArgandPoint", "y").offset, glass.refraction?.[1] ?? 0);
  if (!glass.composite) return;
  writeComposite(arena, address + arena.api.field(type, "composite").offset, glass.composite);
  setNativeField(arena, address, type, "as_given", 1);
}

export function glassPointer(arena: RawArena, glass: Glass): number {
  const address = arena.value("ArgandGlass");
  writeGlass(arena, address, glass);
  return pointerSlot(arena, address);
}

/** The options of a glass panel, from a slot that points to those of its panel. */
export function glassPanelPointer(arena: RawArena, panel: number, glass: Glass): number {
  const type = "ArgandGlassPanelOptions";
  const address = arena.value(type);
  arena.write(address + arena.api.field(type, "panel").offset, arena.read(arena.pointer(panel), arena.api.size("ArgandPanelOptions")));
  writeGlass(arena, address + arena.api.field(type, "glass").offset, glass);
  return pointerSlot(arena, address);
}

export function blendedCells(arena: RawArena, cells: readonly BlendedCell[]): number {
  const type = "ArgandShadeCell";
  const size = arena.api.size(type);
  const array = cells.length ? arena.allocate(cells.length * size) : 0;
  cells.forEach((cell, index) => {
    const address = array + index * size;
    if (cell.glyph !== undefined && cell.glyph.length) {
      const text = arena.byteView(cell.glyph);
      arena.write(address + arena.api.field(type, "glyph").offset, arena.read(text, arena.api.size("ArgandByteView")));
    }
    setNativeField(arena, address, type, "columns", toU32(cell.columns ?? (cell.glyph?.length ? 1 : 0)));
    writeCellStyle(arena, address + arena.api.field(type, "style").offset, cell.style);
  });
  return pointerSlot(arena, array);
}
