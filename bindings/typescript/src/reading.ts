import type { Bounds, Node } from "./index.js";
import type { RawArena } from "./raw.js";
import { nativeBounds, nativeField, pointerSlot, setNativeField } from "./native.js";
import { readText } from "./clipboard.js";

/* What the screen says, in the order a person reads it (<argand/reading.h>): for a screen reader, for a test that asks
 * for a button by its name, for a search, and for a program that has to describe what it shows. */

/** What something on the screen is, in the order of ArgandRole. */
export const roles = ["text", "group", "image", "link", "button", "checkbox", "list", "listItem", "radioGroup", "radio",
  "select", "tabList", "tab", "menuBar", "menu", "menuItem", "slider", "progress", "scrollbar", "textField", "table",
  "columnHeader", "row", "cell", "form", "dialog", "window", "alert", "status", "tooltip", "section", "terminal",
  "heading"] as const;
export type Role = typeof roles[number];

/** The states an item can be in, in the order of the bits of ArgandReadingState. */
export const readingStates = ["focused", "disabled", "selected", "checked", "expanded", "collapsed", "highlighted",
  "secret", "invalid", "busy", "behind", "ascending", "descending"] as const;
export type ReadingState = typeof readingStates[number];

/** One thing on the screen. */
export interface ReadingItem {
  /** The component it is a part of. The reading of a scene has none: the scene owns its nodes. */
  readonly node?: Node;
  readonly role: Role;
  readonly states: readonly ReadingState[];
  /** How many items it is in. */
  readonly level: number;
  /** What can be seen of it, in cells of the screen. */
  readonly bounds: Bounds;
  readonly name: string;
  readonly value: string;
  /** The third (3) of seven; 0 of 0 when nothing is counted. */
  readonly place: number;
  readonly places: number;
}

/** A copy of what the screen said. */
export interface Reading {
  readonly items: readonly ReadingItem[];
  /** The whole of it, a line for each item, the same for the same screen. */
  readonly text: string;
}

export interface ReadingOptions {
  /** Leave out what a dialog keeps the keys from. */
  readonly frontOnly?: boolean;
}

const decoder = new TextDecoder();

export function readTree(arena: RawArena, tree: number, options: ReadingOptions,
  node?: (address: number) => Node): Reading {
  const record = arena.value("ArgandReadingOptions"), out = arena.value("pointer");
  setNativeField(arena, record, "ArgandReadingOptions", "front_only", options.frontOnly ? 1 : 0);
  arena.result("argand_tree_read", tree, pointerSlot(arena, record), pointerSlot(arena, out));
  const held = pointerSlot(arena, arena.pointer(out));
  try {
    const type = "ArgandReadingItem", item = arena.value(type), index = arena.value("size_t"), word = arena.api.size("size_t");
    const count = Number(arena.unsigned(arena.call("argand_reading_count", held), word));
    const items = Array.from({ length: count }, (_, at): ReadingItem => {
      arena.setUnsigned(index, word, BigInt(at));
      arena.result("argand_reading_item", held, index, pointerSlot(arena, item));
      const place = (name: string) => item + arena.api.field(type, name).offset;
      const state = nativeField(arena, item, type, "state");
      return { ...(node ? { node: node(place("node")) } : {}), role: roles[nativeField(arena, item, type, "role")],
        states: readingStates.filter((_, bit) => state & 1 << bit), level: nativeField(arena, item, type, "level"),
        bounds: nativeBounds(arena, place("bounds")), name: readText(arena, place("name")), value: readText(arena, place("value")),
        place: nativeField(arena, item, type, "place"), places: nativeField(arena, item, type, "places") };
    });
    const required = arena.value("size_t"), none = arena.value("size_t");
    arena.call("argand_reading_text", held, pointerSlot(arena, 0), none, pointerSlot(arena, required));
    const length = Number(arena.unsigned(required, word));
    if (!length) return { items, text: "" };
    const text = arena.allocate(length);
    arena.result("argand_reading_text", held, pointerSlot(arena, text), required, pointerSlot(arena, 0));
    return { items, text: decoder.decode(arena.read(text, length)) };
  } finally {
    arena.call("argand_reading_destroy", held);
  }
}
