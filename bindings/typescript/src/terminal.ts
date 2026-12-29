import type { Cell, Color, Point, Size, Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { enumSlot, nativeCellPoint, nativeField, nativeSize, packedColor, pointerSlot, readCellStyle, readRGBA,
  setNativeField, sizeSlot, timeSlot, toU32, valueArray, writeCellStyle, writeEvent, writeNativeSize, type HostEvent } from "./native.js";

/* The screen of a program that runs in a pseudoterminal, and a view of it (<argand/terminal.h>, <argand/terminal_view.h>).
 * Neither starts a program or opens anything. Lines are counted from the first the program ever wrote. */

const cursors = ["block", "underline", "bar"] as const;
const mice = ["none", "presses", "buttons", "drags", "moves"] as const;
const events = ["output", "scrolled", "selected"] as const;
const none32 = 0xffffffff, end = 0xffffffffffffffffn;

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

export const TerminalIntent = 0x4e55000b;

export interface TerminalEvent {
  readonly kind: typeof events[number];
  /** When scrolled, the first line shown now; undefined when it follows the screen. */
  readonly line?: number;
  /** The bytes that wait for the program, or that are selected. */
  readonly count: number;
}

const terminals = new WeakMap<Terminal, (raw: RawAPI) => number>();
const decoder = new TextDecoder("utf-8", { ignoreBOM: true });

function wide(value: number): bigint {
  if (!Number.isSafeInteger(value) || value < 0) throw new RangeError("Expected the number of a line");
  return BigInt(value);
}

function truth(arena: RawArena, address: number, type: string, name: string): boolean {
  return nativeField(arena, address, type, name) !== 0;
}

function view(arena: RawArena, address: number): Uint8Array {
  const count = nativeField(arena, address, "ArgandByteView", "count");
  return count ? arena.read(nativeField(arena, address, "ArgandByteView", "data"), count) : new Uint8Array();
}

function text(arena: RawArena, address: number, type: string, name: string): string {
  return decoder.decode(view(arena, address + arena.api.field(type, name).offset));
}

function writeColors(arena: RawArena, address: number, colors: TerminalColorScheme): void {
  const type = "ArgandTerminalColorScheme", palette = colors.palette ?? [], entries = valueArray(arena, "ArgandRgba", palette.length);
  for (const name of ["foreground", "background", "cursor"] as const) {
    const given = colors[name];
    if (given) setNativeField(arena, address, type, name, packedColor(given));
  }
  palette.forEach((color, index) => arena.setUnsigned(entries + 4 * index, 4, BigInt(packedColor(color))));
  setNativeField(arena, address, type, "palette", entries);
  setNativeField(arena, address, type, "palette_count", palette.length);
}

/** The range as a call wants it. */
export function terminalRange(arena: RawArena, range: TerminalRange): number {
  const type = "ArgandTerminalRange", out = arena.value(type);
  setNativeField(arena, out, type, "first_line", wide(range.firstLine));
  setNativeField(arena, out, type, "last_line", wide(range.lastLine));
  setNativeField(arena, out, type, "first_column", toU32(range.firstColumn));
  setNativeField(arena, out, type, "last_column", toU32(range.lastColumn));
  setNativeField(arena, out, type, "block", range.block ? 1 : 0);
  return pointerSlot(arena, out);
}

/** A line, or the end for none. */
export function terminalLineSlot(arena: RawArena, line: number | undefined): number {
  return timeSlot(arena, line === undefined ? end : wide(line));
}

/** Fill an ArgandTerminalViewOptions record; it lives as long as the arena. */
export function terminalViewOptions(arena: RawArena, options: TerminalViewOptions): number {
  const type = "ArgandTerminalViewOptions", out = arena.value(type), handle = terminals.get(options.terminal);
  if (!handle) throw new TypeError("terminal comes from createTerminal");
  setNativeField(arena, out, type, "terminal", handle(arena.api));
  if (options.preferred) writeNativeSize(arena, out + arena.api.field(type, "preferred").offset, options.preferred);
  for (const [name, given] of [["fixed", options.fixed], ["read_only", options.readOnly], ["tab_leaves", options.tabLeaves],
                               ["steady", options.steady]] as const) setNativeField(arena, out, type, name, given ? 1 : 0);
  if (options.selected) writeCellStyle(arena, out + arena.api.field(type, "selected").offset, options.selected);
  return pointerSlot(arena, out);
}

export function readTerminalShown(arena: RawArena, tree: number, node: number): TerminalShown {
  const type = "ArgandTerminalShown", rangeType = "ArgandTerminalRange", out = arena.value(type);
  arena.result("argand_terminal_view_shown", tree, node, pointerSlot(arena, out));
  const range = out + arena.api.field(type, "selection").offset, field = (name: string) => nativeField(arena, range, rangeType, name);
  return { size: nativeSize(arena, out + arena.api.field(type, "size").offset), line: nativeField(arena, out, type, "line"),
    follows: truth(arena, out, type, "follows"),
    selection: truth(arena, out, type, "selected") ? { firstLine: field("first_line"), firstColumn: field("first_column"),
      lastLine: field("last_line"), lastColumn: field("last_column"), block: truth(arena, range, rangeType, "block") } : undefined };
}

export function terminalEvent(arena: RawArena, intent: number): TerminalEvent {
  const type = "ArgandTerminalViewEvent", out = arena.value(type);
  arena.result("argand_terminal_view_event_decode", intent, pointerSlot(arena, out));
  const line = arena.unsigned(out + arena.api.field(type, "line").offset, 8);
  return { kind: events[nativeField(arena, out, type, "kind")], line: line === end ? undefined : Number(line),
    count: nativeField(arena, out, type, "count") };
}

function readInfo(arena: RawArena, out: number): TerminalInfo {
  const type = "ArgandTerminalInfo", whole = (name: string) => nativeField(arena, out, type, name);
  const yes = (name: string) => truth(arena, out, type, name), at = (name: string) => out + arena.api.field(type, name).offset;
  return { size: nativeSize(arena, at("size")), first: whole("first"), top: whole("top"), cursor: nativeCellPoint(arena, at("cursor")),
    cursorVisible: yes("cursor_visible"), cursorBlinks: yes("cursor_blinks"), cursorShape: cursors[whole("cursor_shape")],
    cursorColor: readRGBA(arena, at("cursor_color")), alternate: yes("alternate"), updating: yes("updating"),
    bracketedPaste: yes("bracketed_paste"), focusEvents: yes("focus_events"), wheelKeys: yes("wheel_keys"), mouse: mice[whole("mouse")],
    title: text(arena, out, type, "title"), directory: text(arena, out, type, "directory"), bells: whole("bells"),
    copied: text(arena, out, type, "copied"), copies: whole("copies"), revision: whole("revision") };
}

export function terminalBindings(raw: RawAPI, failure: (code: number) => Error): Terminals {
  return {
    createTerminal(options = {}) {
      let handle = raw.withArena(arena => {
        const type = "ArgandTerminalOptions", native = arena.value(type), out = arena.value("pointer");
        if (options.size) writeNativeSize(arena, native + arena.api.field(type, "size").offset, options.size);
        const kept = toU32(options.scrollback ?? 0), widths = native + arena.api.field(type, "widths").offset;
        setNativeField(arena, native, type, "scrollback", options.scrollback === 0 ? none32 : kept);
        setNativeField(arena, widths, "ArgandWidthPolicy", "ambiguous", toU32(options.ambiguousWidth ?? 0));
        setNativeField(arena, widths, "ArgandWidthPolicy", "emoji", toU32(options.emojiWidth ?? 0));
        writeColors(arena, native + arena.api.field(type, "colors").offset, options.colors ?? {});
        setNativeField(arena, native, type, "ignore_copies", options.ignoreCopies ? 1 : 0);
        arena.result("argand_terminal_create", pointerSlot(arena, 0), pointerSlot(arena, native), pointerSlot(arena, out));
        return arena.pointer(out);
      });
      const live = (): number => {
        if (!handle) throw failure(5);
        return handle;
      };
      const call = (arena: RawArena, name: string, ...slots: number[]) =>
        arena.result(`argand_terminal_${name}`, pointerSlot(arena, live()), ...slots);
      const event = (arena: RawArena, native: number, keyText: Utf8): boolean => {
        const used = arena.value("_Bool");
        call(arena, "event", pointerSlot(arena, native), arena.byteView(keyText), pointerSlot(arena, used));
        return arena.unsigned(used, arena.api.size("_Bool")) !== 0n;
      };
      const terminal: Terminal = Object.freeze<Terminal>({
        get info() {
          return raw.withArena(arena => {
            const out = arena.value("ArgandTerminalInfo");
            call(arena, "info", pointerSlot(arena, out));
            return readInfo(arena, out);
          });
        },
        get output() { return raw.withArena(arena => view(arena, arena.call("argand_terminal_output", pointerSlot(arena, live())))); },
        write: bytes => raw.withArena(arena => call(arena, "write", arena.byteView(bytes), pointerSlot(arena, 0))),
        resize: size => raw.withArena(arena => {
          const out = arena.value("ArgandCellSize");
          writeNativeSize(arena, out, size);
          call(arena, "resize", out);
        }),
        setColors: colors => raw.withArena(arena => {
          const out = arena.value("ArgandTerminalColorScheme");
          writeColors(arena, out, colors);
          call(arena, "set_colors", pointerSlot(arena, out));
        }),
        reset: () => raw.withArena(arena => call(arena, "reset")),
        line: line => raw.withArena(arena => {
          const type = "ArgandTerminalLine", out = arena.value(type);
          call(arena, "line", timeSlot(arena, wide(line)), pointerSlot(arena, out));
          return { revision: nativeField(arena, out, type, "revision"), columns: nativeField(arena, out, type, "columns"),
            wraps: truth(arena, out, type, "wraps") };
        }),
        cell: (line, column) => raw.withArena(arena => {
          const type = "ArgandCellView", out = arena.value(type);
          call(arena, "cell", timeSlot(arena, wide(line)), enumSlot(arena, "uint32_t", column), pointerSlot(arena, out));
          return { owner: 0n, glyph: text(arena, out, type, "glyph"), lead: nativeCellPoint(arena, out + arena.api.field(type, "lead").offset),
            columns: nativeField(arena, out, type, "glyph_columns"),
            style: readCellStyle(arena, out + arena.api.field(type, "style").offset), link: text(arena, out, type, "link"),
            letters: nativeField(arena, out, type, "letters") };
        }),
        text: range => raw.withArena(arena => {
          const given = terminalRange(arena, range), count = arena.value("size_t");
          const read = (out: number, room: number): number => {
            call(arena, "text", given, pointerSlot(arena, out), sizeSlot(arena, room), pointerSlot(arena, count));
            return Number(arena.unsigned(count, arena.api.size("size_t")));
          };
          const room = read(0, 0);
          if (!room) return "";
          const out = arena.allocate(room);
          return decoder.decode(arena.read(out, read(out, room)));
        }),
        event: given => raw.withArena(arena => {
          const native = arena.value("ArgandEvent");
          return event(arena, native, writeEvent(arena, native, 0n, given));
        }),
        focus: gained => raw.withArena(arena => {
          const native = arena.value("ArgandEvent");
          setNativeField(arena, native, "ArgandEvent", "kind", arena.api.constant(gained ? "ARGAND_EVENT_FOCUS_GAIN" : "ARGAND_EVENT_FOCUS_LOSS")!);
          return event(arena, native, "");
        }),
        sent: count => raw.withArena(arena => call(arena, "sent", sizeSlot(arena, count))),
        close() {
          if (!handle) return;
          const native = handle;
          handle = 0;
          raw.withArena(arena => arena.call("argand_terminal_destroy", pointerSlot(arena, native)));
        },
      });
      terminals.set(terminal, other => {
        if (other !== raw) throw failure(1);
        return live();
      });
      return terminal;
    },
  };
}
