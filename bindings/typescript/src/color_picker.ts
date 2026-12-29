import type { Color, ColorSpace, GamutPolicy, Intent, PaintColor } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import type { NamedPalette } from "./assets.js";
import { glyphStyles, pagePaletteRecord, type GlyphStyle, type PagePalette } from "./palettes.js";
import { enumSlot, nativeField, packedColor, paintColorSlot, pointerSlot, readCString, readPaintColor, readRGBA, rgbaSlot,
  setNativeField, setRealField, sizeSlot, toU32, valueArray } from "./native.js";
import { cString } from "./skin.js";

/* The color picker (<argand/color_picker.h>) and colors in words
 * (<argand/color.h>). */

/** The kind of a color picker's intent. */
export const ColorPickerIntent = 0x4e430002;

const forms = ["sheet", "wheel", "column", "strip", "fieldOnly", "wheelOnly", "trackOnly", "swatchesOnly"] as const;
/** All of it in two columns, the same with a hue wheel, one column, a row for each channel, or one piece alone. */
export type ColorPickerForm = typeof forms[number];

const parts = ["spaces", "compare", "field", "tracks", "alpha", "entry", "matches", "palettes", "hints"] as const;
export type ColorPickerPart = typeof parts[number];

const paletteSets = ["own", "pages", "shipped"] as const;
/** Your own, the page palettes, and those that ship with the SDK. */
export type PaletteSet = typeof paletteSets[number];

/** Every word the picker writes but the names of the spaces and their channels. */
export const colorPickerWords = ["title", "keep", "back", "now", "was", "notSet", "hex", "alpha", "solid", "outside",
  "nearest", "outsideNearest", "fewer", "palettes", "colorsOf", "take", "give", "given", "cannotGive", "complement",
  "split", "triad", "neighbors", "lighter", "darker", "text", "matches", "grey", "across", "up", "round", "outward",
  "badColor", "badNumber", "copied", "hint", "hintMatches", "hintPalettes", "hintSwatches"] as const;
export type ColorPickerWord = typeof colorPickerWords[number];

/** Nothing set is the whole picker in velvet. */
export interface ColorPickerOptions {
  readonly form?: ColorPickerForm;
  /** What a sheet, wheel or column has; missing is everything. */
  readonly parts?: readonly ColorPickerPart[];
  /** The spaces offered; missing is all seven. */
  readonly spaces?: readonly ColorSpace[];
  /** The channel of "trackOnly". */
  readonly channel?: number | "alpha";
  /** What the field, the wheel and the tracks are drawn with; missing is the finest. */
  readonly glyphs?: GlyphStyle;
  /** The colors of the picker itself. */
  readonly page?: PagePalette;
  /** The palettes offered, in this order: own, pages, shipped. Missing is all of them. */
  readonly paletteSets?: readonly PaletteSet[];
  readonly palettes?: readonly NamedPalette[];
  /** The palette of "swatchesOnly", by index of those offered. */
  readonly palette?: number;
  /** A palette shown can be given to the program. */
  readonly give?: boolean;
  /** The palette in use, by index of those offered, which is marked. */
  readonly given?: number;
  /** The sets that can be given; missing is all of them. */
  readonly giveSets?: readonly PaletteSet[];
  /** What a color outside sRGB is shown as: clipped, or with its chroma reduced. */
  readonly gamut?: GamutPolicy;
  /** It stands over a page: a frame, the title, and the two ways out. */
  readonly dialog?: boolean;
  /** The color has no alpha. */
  readonly opaque?: boolean;
  /** The screen shows fewer colors than the picker, which says so. */
  readonly fewColors?: boolean;
  /** What the color is for, beside the first word of a dialog. */
  readonly title?: string;
  /** Your own in place of the stock words. A word can have shorter forms after line breaks. */
  readonly words?: Readonly<Partial<Record<ColorPickerWord, string>>>;
}

const changes = { changed: 1, kept: 8, left: 16, copied: 32, given: 128 } as const;
export type ColorPickerChange = keyof typeof changes;

export interface ColorPickerEvent {
  readonly changes: readonly ColorPickerChange[];
  readonly color: PaintColor;
  /** With "given": the palette for the program, by index of those offered. */
  readonly palette?: number;
  /** With "copied": for the host's clipboard. */
  readonly text?: string;
}

/** A channel as a person sets it: what may be typed (minimum to maximum), what a control slides over (low to high), and
 * whether it goes round. */
export interface ColorChannel {
  readonly name: string;
  readonly minimum: number;
  readonly maximum: number;
  readonly low: number;
  readonly high: number;
  readonly turns: boolean;
}

/** How colors for telling things apart are made. On a ground each keeps the contrast (3 when left out), lighter or darker
 * than asked where it takes that. */
export interface ColorsApartOptions {
  readonly ground?: Color;
  readonly contrast?: number;
  /** One for all, in OKLCH. 0.75 when left out. */
  readonly lightness?: number;
  /** One for all, 0.12 when left out; no more than every hue has at that lightness. */
  readonly chroma?: number;
  /** Degrees that all hues are turned by. */
  readonly turn?: number;
}

export interface ColorPickers {
  /** What a person types: "#rrggbb", "#rrggbbaa", "#rgb", or a space and its channels, "oklch 0.72 0.11 250" or
   * "hsl(200, 0.5, 0.6 / 0.8)". */
  parseColor(text: string): PaintColor;
  /** "oklch 0.72 0.11 250", with the alpha last when it is not 1. */
  formatColor(color: PaintColor): string;
  /** The space's name as scene documents have it: "oklch". */
  colorSpaceName(space: ColorSpace): string;
  parseColorSpace(name: string): ColorSpace;
  /** The channels of a space in their order. */
  colorChannels(space: ColorSpace): readonly ColorChannel[];
  /** How far apart two colors are in the light they give, 1 to 21: small text is read from 4.5, lines from 3. */
  colorContrast(a: Color, b: Color): number;
  /** That many colors for telling things apart, of one lightness and one chroma, and hues of which each halves the widest
   * gap left before it. More of them leave the first ones as they are. */
  colorsApart(count: number, options?: ColorsApartOptions): readonly Color[];
  /** The stock word, with its shorter forms after line breaks. */
  colorPickerWord(word: ColorPickerWord): string;
  decodeColorPickerIntent(intent: Intent): ColorPickerEvent;
}

function bits<T>(arena: RawArena, names: readonly T[], chosen: readonly T[] | undefined): number {
  return (chosen ?? []).reduce((value, name) => {
    const bit = names.indexOf(name);
    if (bit < 0) throw arena.error(1);
    return value | 1 << bit;
  }, 0);
}

/** Fill an ArgandColorPickerOptions record; its strings and palettes live as long as the arena. */
export function colorPickerOptions(arena: RawArena, picker: ColorPickerOptions): number {
  const type = "ArgandColorPickerOptions", out = arena.value(type);
  const set = (field: string, value: number) => setNativeField(arena, out, type, field, toU32(value));
  const point = (record: number, of: string, field: string, target: number) =>
    arena.setPointer(record + arena.api.field(of, field).offset, target);
  const chosen = <T>(names: readonly T[], name: T) => {
    const index = names.indexOf(name);
    if (index < 0) throw arena.error(1);
    return index;
  };
  set("form", chosen(forms, picker.form ?? "sheet"));
  set("parts", bits(arena, parts, picker.parts));
  set("spaces", (picker.spaces ?? []).reduce<number>((value, space) => {
    if (toU32(space) > 6) throw arena.error(1);
    return value | 1 << space;
  }, 0));
  set("channel", picker.channel === "alpha" ? 4 : picker.channel ?? 0);
  set("glyphs", chosen(glyphStyles, picker.glyphs ?? "asDrawn"));
  if (picker.page) point(out, type, "page", pagePaletteRecord(arena, picker.page));
  set("palette_sets", bits(arena, paletteSets, picker.paletteSets));
  const own = picker.palettes ?? [], entryType = "ArgandNamedPalette", entrySize = arena.api.size(entryType);
  const entries = valueArray(arena, entryType, own.length), colorSize = arena.api.size("ArgandRgba");
  own.forEach((palette, index) => {
    const entry = entries + index * entrySize;
    for (const name of ["id", "name"] as const) {
      const { offset, size } = arena.api.field(entryType, name);
      arena.write(entry + offset, arena.read(arena.byteView(palette[name]), size));
    }
    if (palette.background) setNativeField(arena, entry, entryType, "background", packedColor(palette.background));
    if (palette.ink) setNativeField(arena, entry, entryType, "ink", packedColor(palette.ink));
    const colors = valueArray(arena, "ArgandRgba", palette.colors.length);
    palette.colors.forEach((color, at) => arena.setUnsigned(colors + at * colorSize, colorSize, BigInt(packedColor(color))));
    const view = entry + arena.api.field(entryType, "colors").offset;
    point(view, "ArgandPaletteView", "colors", colors);
    setNativeField(arena, view, "ArgandPaletteView", "count", palette.colors.length);
  });
  point(out, type, "palettes", entries);
  set("palette_count", own.length);
  set("palette", picker.palette ?? 0);
  set("give", picker.give ? 1 : 0);
  set("given", picker.given === undefined ? 0 : picker.given + 1);
  set("give_sets", bits(arena, paletteSets, picker.giveSets));
  set("gamut", picker.gamut ?? 0);
  set("dialog", picker.dialog ? 1 : 0);
  set("opaque", picker.opaque ? 1 : 0);
  set("few_colors", picker.fewColors ? 1 : 0);
  if (picker.title) point(out, type, "title", arena.pointer(cString(arena, picker.title)));
  const words = Object.entries(picker.words ?? {}).filter(([, text]) => text !== undefined);
  if (words.length) {
    const size = arena.api.size("pointer"), list = arena.allocate(size * colorPickerWords.length);
    for (const [word, text] of words) {
      arena.setPointer(list + chosen<string>(colorPickerWords, word) * size, arena.pointer(cString(arena, text)));
    }
    point(out, type, "words", list);
  }
  return pointerSlot(arena, out);
}

export function colorPickerBindings(raw: RawAPI): ColorPickers {
  return Object.freeze<ColorPickers>({
    parseColor: text => raw.withArena(arena => {
      const out = arena.value("ArgandColor");
      arena.result("argand_color_parse", arena.byteView(text), pointerSlot(arena, out));
      return readPaintColor(arena, out);
    }),
    formatColor: color => raw.withArena(arena => {
      const size = Number(arena.api.constant("ARGAND_COLOR_TEXT_BYTES")), out = arena.allocate(size);
      arena.result("argand_color_format", paintColorSlot(arena, color), pointerSlot(arena, out), sizeSlot(arena, size),
        pointerSlot(arena, 0));
      return readCString(arena, out);
    }),
    colorSpaceName: space => raw.withArena(arena => {
      const name = readCString(arena, arena.pointer(arena.call("argand_color_space_name", enumSlot(arena, "ArgandColorSpace", space))));
      if (!name) throw arena.error(1);
      return name;
    }),
    parseColorSpace: name => raw.withArena(arena => {
      const type = "ArgandColorSpace", out = arena.value(type);
      arena.result("argand_color_space_parse", cString(arena, name), pointerSlot(arena, out));
      return Number(arena.unsigned(out, arena.api.size(type))) as ColorSpace;
    }),
    colorChannels: space => raw.withArena(arena => {
      const type = "ArgandColorChannel", of = enumSlot(arena, "ArgandColorSpace", space), out = arena.value(type);
      const count = Number(arena.unsigned(arena.call("argand_color_channel_count", of), 4));
      return Array.from({ length: count }, (_, index): ColorChannel => {
        arena.result("argand_color_channel", of, enumSlot(arena, "uint32_t", index), pointerSlot(arena, out));
        const real = (field: string) => arena.float64(out + arena.api.field(type, field).offset);
        return { name: readCString(arena, arena.pointer(out + arena.api.field(type, "name").offset)), minimum: real("minimum"),
          maximum: real("maximum"), low: real("low"), high: real("high"), turns: nativeField(arena, out, type, "turns") !== 0 };
      });
    }),
    colorContrast: (a, b) => raw.withArena(arena =>
      arena.float64(arena.call("argand_color_contrast", rgbaSlot(arena, a), rgbaSlot(arena, b)))),
    colorsApart: (count, options = {}) => raw.withArena(arena => {
      const type = "ArgandColorsApart", record = arena.value(type), size = arena.api.size("ArgandRgba");
      if (options.ground) setNativeField(arena, record, type, "ground", packedColor(options.ground));
      for (const name of ["contrast", "lightness", "chroma", "turn"] as const) setRealField(arena, record, type, name, options[name] ?? 0);
      const out = valueArray(arena, "ArgandRgba", toU32(count));
      arena.result("argand_colors_apart", pointerSlot(arena, record), pointerSlot(arena, out), sizeSlot(arena, count));
      return Array.from({ length: count }, (_, index) => readRGBA(arena, out + index * size));
    }),
    colorPickerWord: word => raw.withArena(arena => {
      const index = colorPickerWords.indexOf(word);
      if (index < 0) throw arena.error(1);
      return readCString(arena, arena.pointer(arena.call("argand_color_picker_word", enumSlot(arena, "ArgandColorPickerWord", index))));
    }),
    decodeColorPickerIntent: intent => raw.withArena(arena => {
      const type = "ArgandIntentView", native = arena.value(type), eventType = "ArgandColorPickerEvent", out = arena.value(eventType);
      setNativeField(arena, native, type, "kind", toU32(intent.kind));
      const payload = arena.api.field(type, "payload");
      arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
      arena.result("argand_color_picker_event_decode", native, pointerSlot(arena, out));
      const said = nativeField(arena, out, eventType, "changes");
      return { changes: (Object.keys(changes) as ColorPickerChange[]).filter(change => said & changes[change]),
        color: readPaintColor(arena, out + arena.api.field(eventType, "color").offset),
        ...said & changes.given ? { palette: nativeField(arena, out, eventType, "palette") } : {},
        ...said & changes.copied ? { text: readCString(arena, out + arena.api.field(eventType, "text").offset) } : {} };
    }),
  });
}
