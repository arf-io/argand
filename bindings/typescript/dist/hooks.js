import { boolSlot, nativeBounds, nativeCellPoint, nativeField, nativeSize, packedColor, readCellStyle, readRGBA, setNativeField, toU32, toU64, writeCellPoint, writeCellStyle, writeNativeBounds } from "./native.js";
const decoder = new TextDecoder();
const encoder = new TextEncoder();
export function motionOf(code) {
    return code === 0 ? "full" : "reduced";
}
export function readByteView(arena, address) {
    const count = nativeField(arena, address, "ArgandByteView", "count");
    if (count === 0)
        return "";
    return decoder.decode(arena.read(nativeField(arena, address, "ArgandByteView", "data"), count));
}
/**
 * Interned UTF-8 that outlives the callback that produced it: C copies
 * replacement bytes after the callback returns.
 */
export class LastingBytes {
    #arena;
    #bytes = new Map();
    constructor(api) {
        this.#arena = api.openArena();
    }
    /** Write a counted view of value into the ArgandByteView at address in arena. */
    view(arena, address, value) {
        const bytes = typeof value === "string" ? encoder.encode(value) : value;
        const key = typeof value === "string" ? value : `\u0000${Array.from(bytes).join(",")}`;
        let data = this.#bytes.get(key);
        if (data === undefined && bytes.length) {
            data = this.#arena.allocate(bytes.length);
            this.#arena.write(data, bytes);
            this.#bytes.set(key, data);
        }
        setNativeField(arena, address, "ArgandByteView", "data", data ?? 0);
        setNativeField(arena, address, "ArgandByteView", "count", bytes.length);
    }
    close() {
        this.#arena.close();
        this.#bytes.clear();
    }
}
/** A native callback registration and the storage its results borrow. */
export class Registration {
    callbacks;
    bytes;
    parts;
    storage;
    release;
    constructor(callbacks, bytes, parts = [], storage, release) {
        this.callbacks = callbacks;
        this.bytes = bytes;
        this.parts = parts;
        this.storage = storage;
        this.release = release;
    }
    close() {
        this.callbacks?.close();
        this.bytes?.close();
        for (const part of this.parts)
            part.close();
        this.storage?.close();
        this.release?.();
    }
}
/** Copy the record behind pointer argument index, edit it, and write it back. */
export function editArgument(frame, index, type, edit) {
    const arena = frame.arena;
    const target = arena.pointer(frame.argument(index));
    const copy = arena.value(type);
    arena.write(copy, arena.read(target, arena.api.size(type)));
    edit(copy);
    frame.writeOutput(index, copy, arena.api.size(type));
}
export function pointedRecord(frame, index) {
    return frame.arena.pointer(frame.argument(index));
}
export function writeFalse(frame, index) {
    frame.writeOutput(index, boolSlot(frame.arena, false), frame.arena.api.size("_Bool"));
}
export function failStatus(frame, code = 9) {
    const arena = frame.arena;
    const result = arena.value("ArgandResult");
    arena.setUnsigned(result, arena.api.size("ArgandResult"), BigInt(code));
    return frame.returnValue(result);
}
/** Run a host callback; a thrown cause is recorded and the native call sees CALLBACK_FAILED. */
export function guarded(host, phase, frame, work) {
    try {
        host.isolate(work);
        return undefined;
    }
    catch (cause) {
        host.fail(phase, cause);
        return failStatus(frame);
    }
}
function timeField(arena, address, type, name) {
    const { offset, size } = arena.api.field(type, name);
    return arena.unsigned(address + offset, size);
}
function field(arena, address, type, name) {
    return address + arena.api.field(type, name).offset;
}
function readPaintCell(arena, cell) {
    const type = "ArgandPaintCell";
    return { lead: nativeCellPoint(arena, field(arena, cell, type, "lead")),
        glyph: readByteView(arena, field(arena, cell, type, "glyph")),
        columns: nativeField(arena, cell, type, "columns"),
        style: readCellStyle(arena, field(arena, cell, type, "style")),
        assigned: nativeSize(arena, field(arena, cell, type, "assigned")),
        now: timeField(arena, cell, type, "now"), motion: motionOf(nativeField(arena, cell, type, "motion")),
        sequence: nativeField(arena, cell, type, "sequence") };
}
function readPaintFill(arena, fill) {
    const type = "ArgandPaintFill";
    return { bounds: nativeBounds(arena, field(arena, fill, type, "bounds")),
        color: readRGBA(arena, field(arena, fill, type, "color")),
        assigned: nativeSize(arena, field(arena, fill, type, "assigned")),
        now: timeField(arena, fill, type, "now"), motion: motionOf(nativeField(arena, fill, type, "motion")) };
}
function readPaintBlend(arena, cell) {
    const type = "ArgandPaintBlend";
    return { lead: nativeCellPoint(arena, field(arena, cell, type, "lead")),
        fill: nativeField(arena, cell, type, "fill") !== 0,
        beneathGlyph: readByteView(arena, field(arena, cell, type, "beneath_glyph")),
        beneath: readCellStyle(arena, field(arena, cell, type, "beneath")),
        glyph: readByteView(arena, field(arena, cell, type, "glyph")),
        style: readCellStyle(arena, field(arena, cell, type, "style")),
        assigned: nativeSize(arena, field(arena, cell, type, "assigned")),
        now: timeField(arena, cell, type, "now"), motion: motionOf(nativeField(arena, cell, type, "motion")) };
}
function checkSynchronous(value) {
    if (value instanceof Promise || (typeof value === "object" && value !== null && "then" in value)) {
        throw new TypeError("Paint hook callbacks must return synchronously");
    }
}
/** Register the hook's callbacks and fill an ArgandPaintHook record at address. */
export function paintHookRecord(host, arena, address, hook) {
    const bytes = new LastingBytes(host.raw);
    const handlers = {};
    if (hook.glyph)
        handlers["ArgandPaintHook.glyph"] = frame => guarded(host, "paintHook", frame, () => {
            const change = hook.glyph(readPaintCell(frame.arena, pointedRecord(frame, 0)));
            checkSynchronous(change);
            if (change === false)
                return writeFalse(frame, 1);
            if (!change)
                return;
            editArgument(frame, 0, "ArgandPaintCell", copy => {
                const local = frame.arena, type = "ArgandPaintCell";
                if (change.lead)
                    writeCellPoint(local, field(local, copy, type, "lead"), change.lead);
                if (change.glyph !== undefined)
                    bytes.view(local, field(local, copy, type, "glyph"), change.glyph);
                if (change.columns !== undefined)
                    setNativeField(local, copy, type, "columns", toU32(change.columns));
                if (change.style)
                    writeCellStyle(local, field(local, copy, type, "style"), change.style);
            });
        });
    if (hook.fill)
        handlers["ArgandPaintHook.fill"] = frame => guarded(host, "paintHook", frame, () => {
            const change = hook.fill(readPaintFill(frame.arena, pointedRecord(frame, 0)));
            checkSynchronous(change);
            if (change === false)
                return writeFalse(frame, 1);
            if (!change)
                return;
            editArgument(frame, 0, "ArgandPaintFill", copy => {
                const local = frame.arena, type = "ArgandPaintFill";
                if (change.bounds)
                    writeNativeBounds(local, field(local, copy, type, "bounds"), change.bounds);
                if (change.color)
                    setNativeField(local, copy, type, "color", packedColor(change.color));
            });
        });
    for (const side of ["before", "after"]) {
        const draw = hook[side];
        if (!draw)
            continue;
        handlers[`ArgandPaintHook.${side}`] = frame => guarded(host, "paintHook", frame, () => {
            const local = frame.arena;
            const context = local.pointer(frame.argument(0));
            const assigned = nativeSize(local, frame.argument(1));
            let active = true;
            const borrow = () => { if (!active)
                throw local.error(5); };
            try {
                checkSynchronous(draw.call(hook, host.paint(context, borrow), assigned));
            }
            finally {
                active = false;
            }
        });
    }
    if (hook.blend)
        handlers["ArgandPaintHook.blend"] = frame => guarded(host, "paintHook", frame, () => {
            const result = hook.blend(readPaintBlend(frame.arena, pointedRecord(frame, 0)));
            checkSynchronous(result);
            if (!result)
                return;
            editArgument(frame, 0, "ArgandPaintBlend", copy => {
                const local = frame.arena, type = "ArgandPaintBlend";
                if (result.glyph !== undefined)
                    bytes.view(local, field(local, copy, type, "glyph"), result.glyph);
                if (result.style)
                    writeCellStyle(local, field(local, copy, type, "style"), result.style);
            });
        });
    const type = "ArgandPaintHook";
    setNativeField(arena, address, type, "replace", hook.replace ? 1 : 0);
    setNativeField(arena, address, type, "repaint_us", toU64(hook.repaintUs ?? 0n));
    if (!Object.keys(handlers).length) {
        bytes.close();
        return new Registration();
    }
    const callbacks = host.raw.callbacks(handlers);
    for (const name of Object.keys(handlers)) {
        setNativeField(arena, address, type, name.slice("ArgandPaintHook.".length), callbacks.function(name));
    }
    setNativeField(arena, address, type, "user", callbacks.context);
    return new Registration(callbacks, bytes);
}
/** Register a tap's callbacks and fill an ArgandSurfaceTap record at address. */
export function surfaceTapRecord(host, arena, address, tap) {
    const bytes = new LastingBytes(host.raw);
    const handlers = {};
    const owner = (local, at, type) => timeField(local, at, type, "owner");
    if (tap.glyph)
        handlers["ArgandSurfaceTap.glyph"] = frame => guarded(host, "surfaceTap", frame, () => {
            const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandPlacedGlyph";
            const change = tap.glyph({ position: nativeCellPoint(local, field(local, at, type, "position")),
                glyph: readByteView(local, field(local, at, type, "glyph")), columns: nativeField(local, at, type, "columns"),
                style: readCellStyle(local, field(local, at, type, "style")), owner: owner(local, at, type) });
            checkSynchronous(change);
            if (change === false)
                return writeFalse(frame, 1);
            if (!change)
                return;
            editArgument(frame, 0, type, copy => {
                if (change.position)
                    writeCellPoint(local, field(local, copy, type, "position"), change.position);
                if (change.glyph !== undefined)
                    bytes.view(local, field(local, copy, type, "glyph"), change.glyph);
                if (change.columns !== undefined)
                    setNativeField(local, copy, type, "columns", toU32(change.columns));
                if (change.style)
                    writeCellStyle(local, field(local, copy, type, "style"), change.style);
            });
        });
    if (tap.fill)
        handlers["ArgandSurfaceTap.fill"] = frame => guarded(host, "surfaceTap", frame, () => {
            const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandSurfaceFill";
            const change = tap.fill({ bounds: nativeBounds(local, field(local, at, type, "bounds")),
                color: readRGBA(local, field(local, at, type, "color")), owner: owner(local, at, type) });
            checkSynchronous(change);
            if (change === false)
                return writeFalse(frame, 1);
            if (!change)
                return;
            editArgument(frame, 0, type, copy => {
                if (change.bounds)
                    writeNativeBounds(local, field(local, copy, type, "bounds"), change.bounds);
                if (change.color)
                    setNativeField(local, copy, type, "color", packedColor(change.color));
            });
        });
    if (tap.blend)
        handlers["ArgandSurfaceTap.blend"] = frame => guarded(host, "surfaceTap", frame, () => {
            const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandSurfaceBlend";
            const result = tap.blend({ position: nativeCellPoint(local, field(local, at, type, "position")),
                fill: nativeField(local, at, type, "fill") !== 0,
                beneathGlyph: readByteView(local, field(local, at, type, "beneath_glyph")),
                beneath: readCellStyle(local, field(local, at, type, "beneath")),
                glyph: readByteView(local, field(local, at, type, "glyph")),
                style: readCellStyle(local, field(local, at, type, "style")), owner: owner(local, at, type) });
            checkSynchronous(result);
            if (!result)
                return;
            editArgument(frame, 0, type, copy => {
                if (result.glyph !== undefined)
                    bytes.view(local, field(local, copy, type, "glyph"), result.glyph);
                if (result.style)
                    writeCellStyle(local, field(local, copy, type, "style"), result.style);
            });
        });
    const type = "ArgandSurfaceTap";
    if (tap.origin)
        writeCellPoint(arena, field(arena, address, type, "origin"), tap.origin);
    if (!Object.keys(handlers).length) {
        bytes.close();
        return new Registration();
    }
    const callbacks = host.raw.callbacks(handlers);
    for (const name of Object.keys(handlers)) {
        setNativeField(arena, address, type, name.slice("ArgandSurfaceTap.".length), callbacks.function(name));
    }
    setNativeField(arena, address, type, "user", callbacks.context);
    return new Registration(callbacks, bytes);
}
/** Register a shade and return its native function and context. */
export function cellShade(host, shade, phase = "shade") {
    if (typeof shade !== "function")
        throw new TypeError("A shade must be a function");
    const bytes = new LastingBytes(host.raw);
    const callbacks = host.raw.callbacks({
        ArgandCellShade: frame => guarded(host, phase, frame, () => {
            const local = frame.arena, at = pointedRecord(frame, 0), type = "ArgandShadeSample";
            const below = field(local, at, type, "below");
            const readCell = (cell) => ({ glyph: readByteView(local, field(local, cell, "ArgandShadeCell", "glyph")),
                columns: nativeField(local, cell, "ArgandShadeCell", "columns"),
                style: readCellStyle(local, field(local, cell, "ArgandShadeCell", "style")) });
            const change = shade({ position: nativeCellPoint(local, field(local, at, type, "position")),
                size: nativeSize(local, field(local, at, type, "size")), now: timeField(local, at, type, "now"),
                motion: motionOf(nativeField(local, at, type, "motion")), below: readCell(below),
                cell: nativeCellPoint(local, field(local, at, type, "cell")) });
            checkSynchronous(change);
            if (change === false)
                return writeFalse(frame, 2);
            if (!change)
                return;
            editArgument(frame, 1, "ArgandShadeCell", copy => {
                if (change.glyph !== undefined)
                    bytes.view(local, field(local, copy, "ArgandShadeCell", "glyph"), change.glyph);
                if (change.columns !== undefined)
                    setNativeField(local, copy, "ArgandShadeCell", "columns", toU32(change.columns));
                if (change.style)
                    writeCellStyle(local, field(local, copy, "ArgandShadeCell", "style"), change.style);
            });
        }),
    });
    return { function: callbacks.function("ArgandCellShade"), context: callbacks.context,
        registration: new Registration(callbacks, bytes) };
}
/** Run argand_frame_map_colors on a frame with a host map; failures are collected for the caller. */
export function mapFrameColors(raw, arena, frame, map, fail) {
    const callbacks = raw.callbacks({
        ArgandFrameColorMap: callback => {
            const local = callback.arena, at = local.pointer(callback.argument(0)), type = "ArgandFrameColor";
            try {
                const color = map({ cell: nativeCellPoint(local, field(local, at, type, "cell")),
                    foreground: nativeField(local, at, type, "foreground") !== 0, color: readRGBA(local, field(local, at, type, "color")) });
                if (color instanceof Promise)
                    throw new TypeError("A colour map must return synchronously");
                if (!color)
                    return undefined;
                const out = local.value("ArgandRgba");
                local.setUnsigned(out, 4, BigInt(packedColor(color)));
                callback.writeOutput(1, out, 4);
                return undefined;
            }
            catch (cause) {
                fail(cause);
                const status = local.value("ArgandResult");
                local.setUnsigned(status, local.api.size("ArgandResult"), 9n);
                return callback.returnValue(status);
            }
        },
    });
    try {
        const slot = arena.value("pointer"), fn = arena.value("pointer"), user = arena.value("pointer");
        arena.setPointer(slot, frame);
        arena.setPointer(fn, callbacks.function("ArgandFrameColorMap"));
        arena.setPointer(user, callbacks.context);
        arena.result("argand_frame_map_colors", slot, fn, user);
    }
    finally {
        callbacks.close();
    }
}
/** A view of a native frame while live() holds. */
export function lendFrame(raw, frame, live, fail) {
    const use = (call) => {
        live();
        return raw.withArena(arena => {
            const slot = arena.value("pointer");
            arena.setPointer(slot, frame);
            return call(arena, slot);
        });
    };
    const point = (arena, at) => {
        const out = arena.value("ArgandCellPoint");
        writeCellPoint(arena, out, at);
        return out;
    };
    return {
        get size() { return use((arena, slot) => nativeSize(arena, arena.call("argand_frame_size", slot))); },
        cell: at => use((arena, slot) => {
            const type = "ArgandCellView", out = arena.value(type), outSlot = arena.value("pointer");
            arena.setPointer(outSlot, out);
            arena.result("argand_frame_cell", slot, point(arena, at), outSlot);
            return { glyph: readByteView(arena, field(arena, out, type, "glyph")), columns: nativeField(arena, out, type, "glyph_columns"),
                style: readCellStyle(arena, field(arena, out, type, "style")), owner: timeField(arena, out, type, "owner"),
                link: readByteView(arena, field(arena, out, type, "link")), letters: nativeField(arena, out, type, "letters") };
        }),
        link: address => use((arena, slot) => arena.result("argand_frame_link", slot, arena.byteView(address))),
        letters: letters => use((arena, slot) => {
            const marks = arena.value("uint32_t");
            arena.setUnsigned(marks, 4, BigInt(toU32(letters)));
            arena.result("argand_frame_letters", slot, marks);
        }),
        setGlyph: (at, glyph, columns, style, owner = 0n) => use((arena, slot) => {
            const cells = arena.value("uint8_t"), styled = arena.value("ArgandCellStyle"), ownerSlot = arena.value("ArgandOwnerToken");
            arena.setUnsigned(cells, 1, BigInt(toU32(columns)));
            writeCellStyle(arena, styled, style);
            arena.setUnsigned(ownerSlot, 8, toU64(owner));
            arena.result("argand_frame_set_glyph", slot, point(arena, at), arena.byteView(glyph), cells, styled, ownerSlot);
        }),
        clearGlyph: at => use((arena, slot) => arena.result("argand_frame_clear_glyph", slot, point(arena, at))),
        mapColors: map => use(arena => mapFrameColors(raw, arena, frame, map, fail)),
    };
}
/** A tree post-process: the callback receives the painted frame before it is published. */
export function postProcessCallbacks(host, process) {
    return host.raw.callbacks({
        ArgandFramePostProcess: frame => guarded(host, "postProcess", frame, () => {
            const local = frame.arena;
            let active = true;
            const lent = lendFrame(host.raw, local.pointer(frame.argument(0)), () => { if (!active)
                throw local.error(5); }, cause => host.fail("postProcess", cause));
            try {
                process(lent, local.unsigned(frame.argument(1), 8), motionOf(Number(local.unsigned(frame.argument(2), 4))));
            }
            finally {
                active = false;
            }
        }),
    });
}
