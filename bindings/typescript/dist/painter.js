import { failStatus, readByteView, Registration } from "./hooks.js";
import { nativeField, readRGBA, setNativeField } from "./native.js";
const UNSUPPORTED = 7, INVALID = 1, CALLBACK_FAILED = 9;
function floats(arena, address, count) {
    return new Float32Array(arena.read(address, count * 4).buffer);
}
/** Register a painter's methods and fill an ArgandShaderPainter record at address. */
export function shaderPainterRecord(host, arena, address, painter) {
    const models = [painter.load, painter.drawModel, painter.unload];
    if (![painter.compile, painter.draw, painter.release].every(method => typeof method === "function")
        || (models.some(method => method !== undefined) && !models.every(method => typeof method === "function"))) {
        throw new TypeError("A shader painter has compile, draw and release, and load, drawModel and unload or none of them");
    }
    const things = new Map();
    let last = 0;
    const pointer = (frame, index) => frame.arena.pointer(frame.argument(index));
    const keep = (frame, index, thing) => {
        const slot = frame.arena.value("pointer");
        things.set(++last, thing);
        frame.arena.setPointer(slot, last);
        frame.writeOutput(index, slot, frame.arena.api.size("pointer"));
        return undefined;
    };
    const draws = (act) => (frame) => {
        try {
            host.isolate(() => act(frame));
            return undefined;
        }
        catch (cause) {
            host.fail("shaderPainter", cause);
            return failStatus(frame, CALLBACK_FAILED);
        }
    };
    const lets = (act) => (frame) => {
        const at = pointer(frame, 0), thing = things.get(at);
        things.delete(at);
        try {
            host.isolate(() => act(thing));
        }
        catch (cause) {
            host.fail("shaderPainter", cause);
        }
        return undefined;
    };
    const type = "ArgandShaderPainter";
    const handlers = {
        [`${type}.compile`]: frame => {
            const local = frame.arena, source = readByteView(local, frame.argument(0));
            try {
                return keep(frame, 1, host.isolate(() => painter.compile(source)));
            }
            catch (cause) {
                if (!(cause instanceof Error) || cause.name !== "SourceError")
                    return failStatus(frame, UNSUPPORTED);
                const room = Number(local.unsigned(frame.argument(3), local.api.size("size_t")));
                if (room) {
                    const words = new Uint8Array(room);
                    new TextEncoder().encodeInto(cause.message, words.subarray(0, room - 1));
                    const copy = local.allocate(room);
                    local.write(copy, words);
                    frame.writeOutput(2, copy, room);
                }
                return failStatus(frame, INVALID);
            }
        },
        [`${type}.draw`]: draws(frame => {
            const local = frame.arena, at = pointer(frame, 1), of = "ArgandShaderFrame";
            const number = (name) => nativeField(local, at, of, name);
            const columns = number("columns"), rows = number("rows"), each = "ArgandShaderValue", values = [];
            for (let i = 0, first = number("values"), count = number("value_count"); i < count; i++) {
                const value = first + i * local.api.size(each);
                values.push([readByteView(local, value + local.api.field(each, "name").offset),
                    floats(local, nativeField(local, value, each, "values"), nativeField(local, value, each, "count"))]);
            }
            painter.draw(things.get(pointer(frame, 0)), { columns, rows, scale: number("scale"), frame: number("frame"),
                time: local.float64(at + local.api.field(of, "time").offset),
                delta: local.float64(at + local.api.field(of, "delta").offset), values }, frame.output(2, columns * rows * 4));
        }),
        [`${type}.release`]: lets(program => painter.release(program)),
    };
    if (painter.load && !painter.software) {
        handlers[`${type}.load_model`] = frame => {
            const local = frame.arena, count = Number(local.unsigned(frame.argument(2), local.api.size("size_t")));
            const kind = Number(local.unsigned(frame.argument(0), local.api.size("ArgandPaintedKind")));
            const vertices = local.read(pointer(frame, 1), count * local.api.size("ArgandPaintedVertex"));
            try {
                return keep(frame, 3, host.isolate(() => painter.load(kind, vertices)));
            }
            catch {
                return failStatus(frame, UNSUPPORTED);
            }
        };
        handlers[`${type}.draw_model`] = draws(frame => {
            const local = frame.arena, at = pointer(frame, 1), of = "ArgandPaintedView";
            const within = (name) => at + local.api.field(of, name).offset;
            const columns = nativeField(local, at, of, "columns"), rows = nativeField(local, at, of, "rows");
            painter.drawModel(things.get(pointer(frame, 0)), { columns, rows, view: floats(local, within("view"), 16),
                project: floats(local, within("project"), 16), light: floats(local, within("light"), 3),
                ambient: floats(local, within("ambient"), 1)[0], tint: readRGBA(local, within("tint")),
                background: readRGBA(local, within("background")), point: nativeField(local, at, of, "point") }, frame.output(2, columns * rows * 4));
        });
        handlers[`${type}.release_model`] = lets(model => painter.unload(model));
    }
    const callbacks = host.raw.callbacks(handlers);
    for (const name of Object.keys(handlers)) {
        setNativeField(arena, address, type, name.slice(type.length + 1), callbacks.function(name));
    }
    setNativeField(arena, address, type, "context", callbacks.context);
    return new Registration(callbacks);
}
