import type { Color } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { readNamedPalette, type NamedPalette } from "./assets.js";
import { packedColor, pointerSlot, readCString, readRGBA, rgbaSlot, sizeSlot, valueArray } from "./native.js";

/* Palettes as whole pages (<argand/page_palette.h>), the palettes that ship
 * with the SDK, and color maps (<argand/color_map.h>). */

/** The part each color plays on a page: grounds from the darkest, hairlines, four weights of type, five accents, and
 * good, warn and bad. */
export const pageRoles = ["ink", "deep", "raised", "line", "faint", "dim", "text", "bright", "a", "b", "c", "d", "e",
  "good", "warn", "bad"] as const;
export type PageRole = typeof pageRoles[number];

/** Sixteen colors by role. The names are missing for one of your own. */
export interface PagePalette {
  readonly name?: string;
  readonly title?: string;
  readonly subtitle?: string;
  readonly roles: Readonly<Record<PageRole, Color>>;
}

/** By the number of their ARGAND_GLYPHS_ constant. */
export const glyphStyles = ["asDrawn", "cell", "halfBlock", "quadrant", "sextant", "octant", "wedge", "braille",
  "finest", "shapes", "glow", "shades", "shapesSextants"] as const;
export type GlyphStyle = typeof glyphStyles[number];

/** A map from colors to colors. A pair's own color goes exactly to its partner and every other follows the pairs around
 * it, so gradients and shaded pictures keep their shape. */
export interface ColorMap {
  /** The color a color becomes. */
  apply(color: Color): Color;
  /** Throws WRONG_PHASE while a tree shows through the map. */
  close(): void;
}

export interface Palettes {
  /** The SDK's own pages, velvet first. */
  pagePalettes(): PagePalette[];
  /** One of them by name: "tidal". */
  pagePalette(name: string): PagePalette;
  /** A page made of any list of colors. The ground and the ink are chosen from the list unless they are given; with
   * both given the list may be empty. */
  makePagePalette(colors: readonly Color[], ground?: Color, ink?: Color): PagePalette;
  /** The named palettes that come with the SDK. makePagePalette(p.colors, p.background, p.ink) makes a page of one. */
  shippedPalettes(): NamedPalette[];
  shippedPalette(id: string): NamedPalette;
  /** A map of 1 to 256 [from, to] pairs. */
  createColorMap(pairs: readonly (readonly [from: Color, to: Color])[]): ColorMap;
  /** Every role of one page palette to the same role of another. */
  createColorStory(from: PagePalette, to: PagePalette): ColorMap;
}

type Failure = (code: number) => Error;
interface LentMap {
  readonly address: number;
  /** Keep the map open until the function returned is called. */
  hold(): () => void;
}
const maps = new WeakMap<ColorMap, () => LentMap>();

export function colorMapHandle(map: ColorMap, failure: Failure): LentMap {
  const lend = maps.get(map);
  if (!lend) throw failure(1);
  return lend();
}

/** An owned ArgandPagePalette with the roles alone, which is what a picture is drawn with. */
export function pagePaletteRecord(arena: RawArena, palette: PagePalette): number {
  const type = "ArgandPagePalette", out = arena.value(type), size = arena.api.size("ArgandRgba");
  const roles = out + arena.api.field(type, "roles").offset;
  pageRoles.forEach((role, index) => {
    const color = palette.roles[role];
    if (!color) throw arena.error(1);
    arena.setUnsigned(roles + index * size, size, BigInt(packedColor(color)));
  });
  return out;
}

function readPagePalette(arena: RawArena, page: number): PagePalette {
  const type = "ArgandPagePalette", size = arena.api.size("ArgandRgba");
  const roles = page + arena.api.field(type, "roles").offset;
  const word = (name: "name" | "title" | "subtitle") => {
    const text = readCString(arena, arena.pointer(page + arena.api.field(type, name).offset));
    return text ? { [name]: text } : {};
  };
  return { ...word("name"), ...word("title"), ...word("subtitle"), roles: Object.fromEntries(pageRoles.map((role, index) =>
    [role, readRGBA(arena, roles + index * size)])) as Record<PageRole, Color> };
}

function listed<T>(arena: RawArena, count: string, get: string, type: string, read: (record: number) => T): T[] {
  const total = Number(arena.unsigned(arena.call(count), arena.api.size("size_t")));
  return Array.from({ length: total }, (_, index) => {
    const out = arena.value(type);
    arena.result(get, sizeSlot(arena, index), pointerSlot(arena, out));
    return read(out);
  });
}

export function paletteBindings(raw: RawAPI, failure: Failure): Palettes {
  function own(address: number): ColorMap {
    let handle = address, shown = 0;
    const live = () => {
      if (!handle) throw failure(5);
      return handle;
    };
    const map: ColorMap = Object.freeze<ColorMap>({
      apply: color => raw.withArena(arena => readRGBA(arena,
        arena.call("argand_color_map_apply", pointerSlot(arena, live()), rgbaSlot(arena, color)))),
      close() {
        if (!handle) return;
        if (shown) throw failure(6);
        const native = handle;
        handle = 0;
        raw.withArena(arena => arena.call("argand_color_map_destroy", pointerSlot(arena, native)));
      },
    });
    maps.set(map, () => ({ address: live(), hold() {
      shown++;
      return () => { shown--; };
    } }));
    return map;
  }
  const made = (create: (arena: RawArena, out: number) => void) => raw.withArena(arena => {
    const out = arena.value("pointer");
    create(arena, pointerSlot(arena, out));
    return own(arena.pointer(out));
  });
  const pages = () => raw.withArena(arena =>
    listed(arena, "argand_page_palette_count", "argand_page_palette_get", "ArgandPagePalette", page => readPagePalette(arena, page)));
  return Object.freeze<Palettes>({
    pagePalettes: pages,
    pagePalette(name) {
      const found = pages().find(page => page.name === name);
      if (!found) throw failure(1);
      return found;
    },
    makePagePalette: (colors, ground, ink) => raw.withArena(arena => {
      const type = "ArgandPaletteView", view = arena.value(type), size = arena.api.size("ArgandRgba");
      const list = valueArray(arena, "ArgandRgba", colors.length), out = arena.value("ArgandPagePalette");
      colors.forEach((color, index) => arena.setUnsigned(list + index * size, size, BigInt(packedColor(color))));
      arena.setPointer(view + arena.api.field(type, "colors").offset, list);
      arena.write(view + arena.api.field(type, "count").offset,
        arena.read(sizeSlot(arena, colors.length), arena.api.size("size_t")));
      arena.result("argand_page_palette_make", view, rgbaSlot(arena, ground ?? [0, 0, 0, 0]), rgbaSlot(arena, ink ?? [0, 0, 0, 0]),
        pointerSlot(arena, out));
      return readPagePalette(arena, out);
    }),
    shippedPalettes: () => raw.withArena(arena => listed(arena, "argand_shipped_palette_count", "argand_shipped_palette_get",
      "ArgandNamedPalette", entry => readNamedPalette(arena, entry))),
    shippedPalette: id => raw.withArena(arena => {
      const index = arena.value("size_t"), entry = arena.value("ArgandNamedPalette");
      arena.result("argand_shipped_palette_find", arena.byteView(id), pointerSlot(arena, index));
      arena.result("argand_shipped_palette_get", index, pointerSlot(arena, entry));
      return readNamedPalette(arena, entry);
    }),
    createColorMap: pairs => made((arena, out) => {
      const type = "ArgandColorPair", size = arena.api.size(type), list = valueArray(arena, type, pairs.length);
      pairs.forEach(([from, to], index) => {
        for (const [field, color] of [["from", from], ["to", to]] as const) {
          const { offset, size: bytes } = arena.api.field(type, field);
          arena.setUnsigned(list + index * size + offset, bytes, BigInt(packedColor(color)));
        }
      });
      arena.result("argand_color_map_create", pointerSlot(arena, 0), pointerSlot(arena, list), sizeSlot(arena, pairs.length), out);
    }),
    createColorStory: (from, to) => made((arena, out) => arena.result("argand_color_map_story", pointerSlot(arena, 0),
      pointerSlot(arena, pagePaletteRecord(arena, from)), pointerSlot(arena, pagePaletteRecord(arena, to)), out)),
  });
}
