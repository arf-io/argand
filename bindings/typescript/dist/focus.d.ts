import type { Bounds, Color, Node, Point, RawTree, Size, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { Registration, type HookHost } from "./hooks.js";
/** What a stop is. */
export declare const StopKind: Readonly<{
    /** A click there does something. */
    readonly click: 0;
    /** No stop: it lies over what was said before it, and takes clicks from it. */
    readonly cover: 1;
    /** No stop: from here on a dialog is drawn. What was said before is out of reach. */
    readonly alone: 2;
    /** No stop: the one the program's own keys have chosen, from which Tab goes on. */
    readonly chosen: 3;
    /** A click there presses a key: a hint such as "n next" that can be pressed. keyHintStop makes one. */
    readonly key: 4;
}>;
export type StopKind = typeof StopKind[keyof typeof StopKind];
/** What a node does with Tab. */
export declare const TabUse: Readonly<{
    /** The component is asked first, as with every key, unless it has stops and nothing is being typed into it. */
    readonly automatic: 0;
    /** The component is asked first always: an editor in which Tab writes. */
    readonly kept: 1;
    /** The component never gets Tab: an editor that Tab leaves. */
    readonly taken: 2;
    /** The component shows a tree of its own, and is asked when Tab comes to it. */
    readonly inner: 3;
    /** Tab passes it by. A click still gives it the focus. */
    readonly passed: 4;
}>;
export type TabUse = typeof TabUse[keyof typeof TabUse];
/** How the stop that has the focus is marked. */
export declare const FocusMark: Readonly<{
    /** Calm: one or two rows are filled, more get a thin line round them. */
    readonly automatic: 0;
    readonly fill: 1;
    /** Strong: a filled edge, one cell wide. */
    readonly edge: 2;
    /** The program draws its own, from Tree.focusStop. */
    readonly none: 3;
}>;
export type FocusMark = typeof FocusMark[keyof typeof FocusMark];
/** A thing to click that a component draws. Tab goes by section, then by row, then by column; Enter and Space do what a
 * click there does. */
export interface FocusStop {
    /** In the node's own cells. */
    readonly bounds: Bounds;
    /** What it is, for the program. Two of the same id and data in one section are one stop, in two parts. */
    readonly id?: number;
    readonly data?: number;
    /** Lower ones come first, whatever their rows. */
    readonly section?: number;
    readonly kind?: StopKind;
}
/** Tab is about to go out of a section of a node, or into the node. */
export interface FocusReveal {
    /** The section it leaves, or revealBefore or revealAfter. */
    readonly from: number;
    /** Shift+Tab. */
    readonly reverse: boolean;
    /** Only a question whether Tab would leave: change nothing. */
    readonly asking: boolean;
}
export declare const revealBefore: number;
export declare const revealAfter: number;
/** Begin to bring the section next to `from` into view and return it, when there is one that is not shown; the focus
 * waits until it has a stop. undefined: the tree goes on with what is shown. */
export type FocusRevealer = (reveal: FocusReveal) => number | undefined;
export interface FocusOptions {
    readonly mark?: FocusMark;
    /** Alpha zero, or none: amber, or blue on light, or another that stands out. */
    readonly color?: Color;
    /** After the last stop, and before the first, Tab is not used, for what is around the tree to take. */
    readonly leaves?: boolean;
    /** A color the program would like, such as its palette's: taken where it stands out. Unused with a color. */
    readonly accent?: Color;
    /** The thin line is drawn with + - and |. */
    readonly ascii?: boolean;
}
export interface FocusedStop {
    readonly node: Node;
    readonly stop: Required<FocusStop>;
}
export declare function stopSlot(arena: RawArena, stop: FocusStop): number;
export declare function focusedStop(scope: RawTree): FocusedStop | undefined;
/** What a press at a cell is on. A node that says no stops takes every press on it, and has none here. */
export interface PressedStop {
    readonly node: Node;
    readonly stop?: Required<FocusStop>;
}
export declare function stopAt(scope: RawTree, at: Point): PressedStop | undefined;
/** A key that a line of hints names, "n next": text.slice(begin, end) says so with what the key does. */
export interface KeyHint {
    readonly begin: number;
    readonly end: number;
    readonly code: number;
    readonly modifiers: number;
    /** So many keys after it belong to it too: 8 for "1-9", and each press of the hint is the next one. */
    readonly more: number;
}
export declare function keyHints(raw: RawAPI, text: Utf8): readonly KeyHint[];
export declare function keyHintStop(raw: RawAPI, hint: KeyHint, bounds: Bounds, section?: number): FocusStop;
/** What a finger needs, in pixels. */
export declare const fingerPixels = 44;
export declare function fingerCells(raw: RawAPI, cell: {
    readonly width: number;
    readonly height: number;
}, pixels?: number): Size;
/** The key that a hint pressed, as an input for dispatch. */
export interface PressedKey {
    readonly kind: 0;
    readonly key: {
        readonly code: number;
        readonly modifiers: number;
        readonly state: number;
    };
    readonly text: string;
}
/** from: a tree, or with another function what that takes. */
export declare function takePressedKey(arena: RawArena, from: number, by?: string): PressedKey | undefined;
export declare function setFingerSize(arena: RawArena, tree: number, cells: Size): void;
export declare function setFocusOptions(scope: RawTree, options: FocusOptions): void;
export declare function focusOptions(scope: RawTree): Required<FocusOptions>;
export declare function focusRevealer(host: HookHost, reveal: FocusRevealer): Registration;
export declare function focusMark(raw: RawAPI, name: string): FocusMark;
export declare const tabSlot: (arena: RawArena, use: TabUse) => number;
