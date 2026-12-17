import type { Color, Point, Size, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { writeMixRules, type MixRules } from "./charts.js";
import { readByteView } from "./hooks.js";
import { nativeField, nativeSize, pointerSlot, readRGBA, setNativeField, toU32 } from "./native.js";

/* Assets: ANSI cell art (<argand/cell_art.h>) and named palettes
 * (<argand/palette.h>). */

export interface ArtCell {
  /** One scalar, or "" for a transparent cell that leaves what is beneath. */
  readonly glyph: string;
  readonly foreground: Color;
  readonly background: Color;
}

/** An owned grid of retained cells. Close it when finished; mounts copy its cells. */
export interface CellArt {
  readonly size: Size;
  cell(at: Point): ArtCell;
  close(): void;
}

export interface AnsiArtOptions {
  readonly maxColumns?: number;
  readonly maxRows?: number;
  readonly maxCells?: bigint;
}

/** How mounted art is drawn: opacity one replaces the cells beneath. */
export interface CellArtOptions {
  readonly opacity?: number;
  readonly mix?: MixRules;
}

export interface NamedPalette {
  readonly id: string;
  readonly name: string;
  readonly group: string;
  readonly note: string;
  readonly background?: Color;
  readonly ink?: Color;
  readonly colors: readonly Color[];
}

export interface Assets {
  /** Decode UTF-8 ANSI art with SGR color into owned cell art. */
  decodeAnsiArt(text: Utf8, options?: AnsiArtOptions): CellArt;
  /** Decode palettes.json-format JSON into copied palettes. */
  decodePalettes(json: Utf8): NamedPalette[];
  /** "#rrggbb" or "#rgb", opaque. */
  parseHexColor(text: string): Color;
  /** Entry 0..255 of the xterm palette. */
  xtermColor(index: number): Color;
}

type Failure = (code: number) => Error;
const arts = new WeakMap<CellArt, () => number>();

/** Fill an ArgandCellArtOptions record for a live art. */
export function cellArtOptions(arena: RawArena, art: CellArt, options: CellArtOptions, failure: Failure): number {
  const handle = arts.get(art);
  if (!handle) throw failure(1);
  const type = "ArgandCellArtOptions", out = arena.value(type);
  const view = arena.call("argand_cell_art_view", pointerSlot(arena, handle()));
  arena.write(out + arena.api.field(type, "art").offset, arena.read(view, arena.api.size("ArgandCellArtView")));
  arena.setFloat64(out + arena.api.field(type, "opacity").offset, options.opacity ?? 1);
  writeMixRules(arena, out + arena.api.field(type, "mix").offset, options.mix);
  return pointerSlot(arena, out);
}

/** Copy an ArgandNamedPalette. */
export function readNamedPalette(arena: RawArena, entry: number): NamedPalette {
  const type = "ArgandNamedPalette";
  const text = (name: string) => readByteView(arena, entry + arena.api.field(type, name).offset);
  const optional = (name: string) => {
    const value = readRGBA(arena, entry + arena.api.field(type, name).offset);
    return value[3] ? { [name]: value } : {};
  };
  const view = entry + arena.api.field(type, "colors").offset;
  const colors = arena.pointer(view + arena.api.field("ArgandPaletteView", "colors").offset);
  const count = nativeField(arena, view, "ArgandPaletteView", "count");
  return { id: text("id"), name: text("name"), group: text("group"), note: text("note"),
    ...optional("background"), ...optional("ink"),
    colors: Array.from({ length: count }, (_, i) => readRGBA(arena, colors + i * arena.api.size("ArgandRgba"))) };
}

export function assetBindings(raw: RawAPI, failure: Failure): Assets {
  function ownArt(address: number): CellArt {
    let handle = address;
    const live = () => {
      if (!handle) throw failure(5);
      return handle;
    };
    const art: CellArt = Object.freeze<CellArt>({
      get size() {
        return raw.withArena(arena => {
          const view = arena.call("argand_cell_art_view", pointerSlot(arena, live()));
          return nativeSize(arena, view + arena.api.field("ArgandCellArtView", "size").offset);
        });
      },
      cell(at) {
        return raw.withArena(arena => {
          const view = arena.call("argand_cell_art_view", pointerSlot(arena, live()));
          const size = nativeSize(arena, view + arena.api.field("ArgandCellArtView", "size").offset);
          if (!Number.isInteger(at.x) || !Number.isInteger(at.y) || at.x < 0 || at.y < 0 || at.x >= size.columns
            || at.y >= size.rows) throw failure(2);
          const type = "ArgandDrawnCell", stride = arena.api.size(type);
          const cell = arena.pointer(view + arena.api.field("ArgandCellArtView", "cells").offset) + (at.y * size.columns + at.x) * stride;
          const scalar = Number(arena.unsigned(cell + arena.api.field(type, "scalar").offset, 4));
          return { glyph: scalar ? String.fromCodePoint(scalar) : "",
            foreground: readRGBA(arena, cell + arena.api.field(type, "foreground").offset),
            background: readRGBA(arena, cell + arena.api.field(type, "background").offset) };
        });
      },
      close() {
        if (!handle) return;
        const native = handle;
        handle = 0;
        raw.withArena(arena => arena.call("argand_cell_art_destroy", pointerSlot(arena, native)));
      },
    });
    arts.set(art, live);
    return art;
  }
  const color = (call: (arena: RawArena, out: number) => void) => raw.withArena(arena => {
    const out = arena.value("ArgandRgba");
    call(arena, out);
    return readRGBA(arena, out);
  });
  return Object.freeze({
    decodeAnsiArt(text: Utf8, options: AnsiArtOptions = {}) {
      return raw.withArena(arena => {
        const type = "ArgandAnsiArtOptions", settings = arena.value(type), out = arena.value("pointer");
        setNativeField(arena, settings, type, "max_columns", toU32(options.maxColumns ?? 0));
        setNativeField(arena, settings, type, "max_rows", toU32(options.maxRows ?? 0));
        setNativeField(arena, settings, type, "max_cells", options.maxCells ?? 0n);
        arena.result("argand_cell_art_decode_ansi", arena.byteView(text), pointerSlot(arena, settings), pointerSlot(arena, 0),
          pointerSlot(arena, out));
        return ownArt(arena.pointer(out));
      });
    },
    decodePalettes(json: Utf8) {
      return raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_palette_set_decode_json", arena.byteView(json), pointerSlot(arena, 0), pointerSlot(arena, 0),
          pointerSlot(arena, out));
        const set = pointerSlot(arena, arena.pointer(out));
        try {
          const count = Number(arena.unsigned(arena.call("argand_palette_set_count", set), arena.api.size("size_t")));
          return Array.from({ length: count }, (_, index): NamedPalette => {
            const type = "ArgandNamedPalette", entry = arena.value(type), slot = arena.value("size_t");
            arena.setUnsigned(slot, arena.api.size("size_t"), BigInt(index));
            arena.result("argand_palette_set_entry", set, slot, pointerSlot(arena, entry));
            return readNamedPalette(arena, entry);
          });
        } finally {
          arena.call("argand_palette_set_destroy", set);
        }
      });
    },
    parseHexColor: (text: string) => color((arena, out) => arena.result("argand_color_parse_hex", arena.byteView(text), pointerSlot(arena, out))),
    xtermColor: (index: number) => color((arena, out) => {
      const slot = arena.value("uint32_t");
      arena.setUnsigned(slot, 4, BigInt(toU32(index)));
      arena.result("argand_palette_xterm", slot, pointerSlot(arena, out));
    }),
  });
}
