import type { Cell, Color, Point, Size, Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { type HostEvent } from "./native.js";
declare const cursors: readonly ["block", "underline", "bar"];
declare const mice: readonly ["none", "presses", "buttons", "drags", "moves"];
declare const events: readonly ["output", "scrolled", "selected"];
/** What the program's colors are. What is left out is stock: ink of 220, 220, 220, no ground, a cursor in the ink. */
export interface TerminalColorScheme {
    readonly foreground?: Color;
    /** Of a cell the program gave no ground. Left out: what lies under it shows. */
    readonly background?: Color;
    readonly cursor?: Color;
    /** The colors 0 to 255 by number, as many as are given. */
    readonly palette?: readonly Color[];
}
export interface TerminalOptions {
    /** 80 by 24 when omitted. */
    readonly size?: Size;
    /** How many lines are kept above the screen, 0 for none; 10,000 when omitted. */
    readonly scrollback?: number;
    readonly ambiguousWidth?: number;
    readonly emojiWidth?: number;
    readonly colors?: TerminalColorScheme;
    /** The program may not hand over text to copy. It is never told what the clipboard holds. */
    readonly ignoreCopies?: boolean;
}
export interface TerminalInfo {
    readonly size: Size;
    /** The screen begins at top, and what was scrolled out of it is kept from first on. A resize to other columns gives the
     * lines new, higher numbers. */
    readonly first: number;
    readonly top: number;
    /** On the screen. */
    readonly cursor: Point;
    readonly cursorVisible: boolean;
    readonly cursorBlinks: boolean;
    readonly cursorShape: typeof cursors[number];
    readonly cursorColor: Color;
    /** A program that uses the whole screen has the alternate one. */
    readonly alternate: boolean;
    /** The program is in the middle of a picture and asks to wait with showing it. */
    readonly updating: boolean;
    readonly bracketedPaste: boolean;
    readonly focusEvents: boolean;
    /** On the alternate screen the wheel is sent as arrow keys. */
    readonly wheelKeys: boolean;
    /** What of the mouse the program asked for. */
    readonly mouse: typeof mice[number];
    readonly title: string;
    /** The folder the program is in as it says so: an address such as file://host/path. */
    readonly directory: string;
    readonly bells: number;
    /** What the program last asked to copy, and how often it did. */
    readonly copied: string;
    readonly copies: number;
    /** Grows with every change. */
    readonly revision: number;
}
export interface TerminalLine {
    /** That of the terminal when the line last changed. */
    readonly revision: number;
    /** How many cells are in use, from the first on. */
    readonly columns: number;
    /** The next line goes on with this one. */
    readonly wraps: boolean;
}
/** From one cell up to and without another in reading order, or with block the columns between two on every line. The last
 * line belongs to it. */
export interface TerminalRange {
    readonly firstLine: number;
    readonly firstColumn: number;
    readonly lastLine: number;
    readonly lastColumn: number;
    readonly block?: boolean;
}
/** A terminal without a program: its bytes go in with write, cells come out, and what a person types comes out of output as
 * the bytes the program expects. It needs no tree; mountTerminal shows it in one. */
export interface Terminal {
    readonly info: TerminalInfo;
    /** What waits to be written to the program: what was typed, and answers to its questions. */
    readonly output: Uint8Array;
    /** What the program wrote, cut wherever it was cut. */
    write(bytes: Utf8): void;
    /** Give the screen another size. Tell the program's pseudoterminal yourself. */
    resize(size: Size): void;
    /** Other colors, also for what is on the screen. What the program set itself is forgotten. */
    setColors(colors: TerminalColorScheme): void;
    /** As new, in the size and the colors it has. The lines above the screen go too. */
    reset(): void;
    /** How a line that is kept or on the screen is. */
    line(line: number): TerminalLine;
    /** A cell as it is to be drawn, its colors resolved. One without a glyph is empty. The cursor is not in it. */
    cell(line: number, column: number): Cell;
    /** The text in a range, wrapped lines as one. */
    text(range: TerminalRange): string;
    /** Put an event into output as the bytes the program expects now, a pointer on the screen's cells. Whether the program has
     * a use for it. Give a key its text: without one a key that types a character is not used, and its text comes by itself. */
    event(event: HostEvent): boolean;
    /** The program's terminal has the focus now, or lost it. Whether the program asked to be told. */
    focus(gained: boolean): boolean;
    /** The first count bytes of output were written and go. */
    sent(count: number): void;
    /** Let go of the screen. A view that shows it is empty then. */
    close(): void;
}
export interface Terminals {
    createTerminal(options?: TerminalOptions): Terminal;
}
/** How a terminal is shown. */
export interface TerminalViewOptions {
    readonly terminal: Terminal;
    /** By layout. Left out: the size of a fixed terminal, else 80 by 24. */
    readonly preferred?: Size;
    /** The terminal keeps its size, and what has no room is cut off. Otherwise it gets the size of the view: compare the size in
     * its info after a publication and tell the pseudoterminal. */
    readonly fixed?: boolean;
    /** Nothing a person does reaches the program. */
    readonly readOnly?: boolean;
    /** Tab goes on to the next element in place of the program. */
    readonly tabLeaves?: boolean;
    /** The cursor never blinks. */
    readonly steady?: boolean;
    /** Left out: a blue ground, and the ink that is there. */
    readonly selected?: Style;
}
export interface TerminalShown {
    readonly size: Size;
    /** The first line shown. */
    readonly line: number;
    /** It shows the screen, and stays with it. */
    readonly follows: boolean;
    readonly selection?: TerminalRange;
}
export declare const TerminalIntent = 1314193419;
export interface TerminalEvent {
    readonly kind: typeof events[number];
    /** When scrolled, the first line shown now; undefined when it follows the screen. */
    readonly line?: number;
    /** The bytes that wait for the program, or that are selected. */
    readonly count: number;
}
/** The range as a call wants it. */
export declare function terminalRange(arena: RawArena, range: TerminalRange): number;
/** A line, or the end for none. */
export declare function terminalLineSlot(arena: RawArena, line: number | undefined): number;
/** Fill an ArgandTerminalViewOptions record; it lives as long as the arena. */
export declare function terminalViewOptions(arena: RawArena, options: TerminalViewOptions): number;
export declare function readTerminalShown(arena: RawArena, tree: number, node: number): TerminalShown;
export declare function terminalEvent(arena: RawArena, intent: number): TerminalEvent;
export declare function terminalBindings(raw: RawAPI, failure: (code: number) => Error): Terminals;
export {};
