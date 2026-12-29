import { enumSlot, nativeCellPoint, nativeField, nativeSize, packedColor, pointerSlot, readCellStyle, readRGBA, setNativeField, sizeSlot, timeSlot, toU32, valueArray, writeCellStyle, writeEvent, writeNativeSize } from "./native.js";
/* The screen of a program that runs in a pseudoterminal, and a view of it (<argand/terminal.h>, <argand/terminal_view.h>).
 * Neither starts a program or opens anything. Lines are counted from the first the program ever wrote. */
const cursors = ["block", "underline", "bar"];
const mice = ["none", "presses", "buttons", "drags", "moves"];
const events = ["output", "scrolled", "selected"];
const none32 = 0xffffffff, end = 0xffffffffffffffffn;
export const TerminalIntent = 0x4e55000b;
const terminals = new WeakMap();
const decoder = new TextDecoder("utf-8", { ignoreBOM: true });
function wide(value) {
    if (!Number.isSafeInteger(value) || value < 0)
        throw new RangeError("Expected the number of a line");
    return BigInt(value);
}
function truth(arena, address, type, name) {
    return nativeField(arena, address, type, name) !== 0;
}
function view(arena, address) {
    const count = nativeField(arena, address, "ArgandByteView", "count");
    return count ? arena.read(nativeField(arena, address, "ArgandByteView", "data"), count) : new Uint8Array();
}
function text(arena, address, type, name) {
    return decoder.decode(view(arena, address + arena.api.field(type, name).offset));
}
function writeColors(arena, address, colors) {
    const type = "ArgandTerminalColorScheme", palette = colors.palette ?? [], entries = valueArray(arena, "ArgandRgba", palette.length);
    for (const name of ["foreground", "background", "cursor"]) {
        const given = colors[name];
        if (given)
            setNativeField(arena, address, type, name, packedColor(given));
    }
    palette.forEach((color, index) => arena.setUnsigned(entries + 4 * index, 4, BigInt(packedColor(color))));
    setNativeField(arena, address, type, "palette", entries);
    setNativeField(arena, address, type, "palette_count", palette.length);
}
/** The range as a call wants it. */
export function terminalRange(arena, range) {
    const type = "ArgandTerminalRange", out = arena.value(type);
    setNativeField(arena, out, type, "first_line", wide(range.firstLine));
    setNativeField(arena, out, type, "last_line", wide(range.lastLine));
    setNativeField(arena, out, type, "first_column", toU32(range.firstColumn));
    setNativeField(arena, out, type, "last_column", toU32(range.lastColumn));
    setNativeField(arena, out, type, "block", range.block ? 1 : 0);
    return pointerSlot(arena, out);
}
/** A line, or the end for none. */
export function terminalLineSlot(arena, line) {
    return timeSlot(arena, line === undefined ? end : wide(line));
}
/** Fill an ArgandTerminalViewOptions record; it lives as long as the arena. */
export function terminalViewOptions(arena, options) {
    const type = "ArgandTerminalViewOptions", out = arena.value(type), handle = terminals.get(options.terminal);
    if (!handle)
        throw new TypeError("terminal comes from createTerminal");
    setNativeField(arena, out, type, "terminal", handle(arena.api));
    if (options.preferred)
        writeNativeSize(arena, out + arena.api.field(type, "preferred").offset, options.preferred);
    for (const [name, given] of [["fixed", options.fixed], ["read_only", options.readOnly], ["tab_leaves", options.tabLeaves],
        ["steady", options.steady]])
        setNativeField(arena, out, type, name, given ? 1 : 0);
    if (options.selected)
        writeCellStyle(arena, out + arena.api.field(type, "selected").offset, options.selected);
    return pointerSlot(arena, out);
}
export function readTerminalShown(arena, tree, node) {
    const type = "ArgandTerminalShown", rangeType = "ArgandTerminalRange", out = arena.value(type);
    arena.result("argand_terminal_view_shown", tree, node, pointerSlot(arena, out));
    const range = out + arena.api.field(type, "selection").offset, field = (name) => nativeField(arena, range, rangeType, name);
    return { size: nativeSize(arena, out + arena.api.field(type, "size").offset), line: nativeField(arena, out, type, "line"),
        follows: truth(arena, out, type, "follows"),
        selection: truth(arena, out, type, "selected") ? { firstLine: field("first_line"), firstColumn: field("first_column"),
            lastLine: field("last_line"), lastColumn: field("last_column"), block: truth(arena, range, rangeType, "block") } : undefined };
}
export function terminalEvent(arena, intent) {
    const type = "ArgandTerminalViewEvent", out = arena.value(type);
    arena.result("argand_terminal_view_event_decode", intent, pointerSlot(arena, out));
    const line = arena.unsigned(out + arena.api.field(type, "line").offset, 8);
    return { kind: events[nativeField(arena, out, type, "kind")], line: line === end ? undefined : Number(line),
        count: nativeField(arena, out, type, "count") };
}
function readInfo(arena, out) {
    const type = "ArgandTerminalInfo", whole = (name) => nativeField(arena, out, type, name);
    const yes = (name) => truth(arena, out, type, name), at = (name) => out + arena.api.field(type, name).offset;
    return { size: nativeSize(arena, at("size")), first: whole("first"), top: whole("top"), cursor: nativeCellPoint(arena, at("cursor")),
        cursorVisible: yes("cursor_visible"), cursorBlinks: yes("cursor_blinks"), cursorShape: cursors[whole("cursor_shape")],
        cursorColor: readRGBA(arena, at("cursor_color")), alternate: yes("alternate"), updating: yes("updating"),
        bracketedPaste: yes("bracketed_paste"), focusEvents: yes("focus_events"), wheelKeys: yes("wheel_keys"), mouse: mice[whole("mouse")],
        title: text(arena, out, type, "title"), directory: text(arena, out, type, "directory"), bells: whole("bells"),
        copied: text(arena, out, type, "copied"), copies: whole("copies"), revision: whole("revision") };
}
export function terminalBindings(raw, failure) {
    return {
        createTerminal(options = {}) {
            let handle = raw.withArena(arena => {
                const type = "ArgandTerminalOptions", native = arena.value(type), out = arena.value("pointer");
                if (options.size)
                    writeNativeSize(arena, native + arena.api.field(type, "size").offset, options.size);
                const kept = toU32(options.scrollback ?? 0), widths = native + arena.api.field(type, "widths").offset;
                setNativeField(arena, native, type, "scrollback", options.scrollback === 0 ? none32 : kept);
                setNativeField(arena, widths, "ArgandWidthPolicy", "ambiguous", toU32(options.ambiguousWidth ?? 0));
                setNativeField(arena, widths, "ArgandWidthPolicy", "emoji", toU32(options.emojiWidth ?? 0));
                writeColors(arena, native + arena.api.field(type, "colors").offset, options.colors ?? {});
                setNativeField(arena, native, type, "ignore_copies", options.ignoreCopies ? 1 : 0);
                arena.result("argand_terminal_create", pointerSlot(arena, 0), pointerSlot(arena, native), pointerSlot(arena, out));
                return arena.pointer(out);
            });
            const live = () => {
                if (!handle)
                    throw failure(5);
                return handle;
            };
            const call = (arena, name, ...slots) => arena.result(`argand_terminal_${name}`, pointerSlot(arena, live()), ...slots);
            const event = (arena, native, keyText) => {
                const used = arena.value("_Bool");
                call(arena, "event", pointerSlot(arena, native), arena.byteView(keyText), pointerSlot(arena, used));
                return arena.unsigned(used, arena.api.size("_Bool")) !== 0n;
            };
            const terminal = Object.freeze({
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
                    const read = (out, room) => {
                        call(arena, "text", given, pointerSlot(arena, out), sizeSlot(arena, room), pointerSlot(arena, count));
                        return Number(arena.unsigned(count, arena.api.size("size_t")));
                    };
                    const room = read(0, 0);
                    if (!room)
                        return "";
                    const out = arena.allocate(room);
                    return decoder.decode(arena.read(out, read(out, room)));
                }),
                event: given => raw.withArena(arena => {
                    const native = arena.value("ArgandEvent");
                    return event(arena, native, writeEvent(arena, native, 0n, given));
                }),
                focus: gained => raw.withArena(arena => {
                    const native = arena.value("ArgandEvent");
                    setNativeField(arena, native, "ArgandEvent", "kind", arena.api.constant(gained ? "ARGAND_EVENT_FOCUS_GAIN" : "ARGAND_EVENT_FOCUS_LOSS"));
                    return event(arena, native, "");
                }),
                sent: count => raw.withArena(arena => call(arena, "sent", sizeSlot(arena, count))),
                close() {
                    if (!handle)
                        return;
                    const native = handle;
                    handle = 0;
                    raw.withArena(arena => arena.call("argand_terminal_destroy", pointerSlot(arena, native)));
                },
            });
            terminals.set(terminal, other => {
                if (other !== raw)
                    throw failure(1);
                return live();
            });
            return terminal;
        },
    };
}
