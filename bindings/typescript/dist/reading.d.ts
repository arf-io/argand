import type { Bounds, Node } from "./index.js";
import type { RawArena } from "./raw.js";
/** What something on the screen is, in the order of ArgandRole. */
export declare const roles: readonly ["text", "group", "image", "link", "button", "checkbox", "list", "listItem", "radioGroup", "radio", "select", "tabList", "tab", "menuBar", "menu", "menuItem", "slider", "progress", "scrollbar", "textField", "table", "columnHeader", "row", "cell", "form", "dialog", "window", "alert", "status", "tooltip", "section", "terminal", "heading"];
export type Role = typeof roles[number];
/** The states an item can be in, in the order of the bits of ArgandReadingState. */
export declare const readingStates: readonly ["focused", "disabled", "selected", "checked", "expanded", "collapsed", "highlighted", "secret", "invalid", "busy", "behind", "ascending", "descending"];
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
export declare function readTree(arena: RawArena, tree: number, options: ReadingOptions, node?: (address: number) => Node): Reading;
