import { digitsInkRecord } from "./charts.js";
import { paintHookRecord, readByteView, Registration } from "./hooks.js";
import { shaderPainterRecord } from "./painter.js";
import { glyphStyles } from "./palettes.js";
import { setTreeTerminalColors, treeTerminalColors } from "./gradients.js";
import { copyFrame, readPicture, setTreeCellPixels, treeCellPixels } from "./pictures.js";
import { cString } from "./skin.js";
import { readLinks, readTruth } from "./clipboard.js";
import { setFingerSize, takePressedKey } from "./focus.js";
import { readTree } from "./reading.js";
import { enumSlot, writeEvent } from "./native.js";
import { nativeCellPoint, nativeField, nativeSize, pointerSlot, readCellStyle, readRGBA, setNativeField, toU32, toU64, writeCellStyle, writeNativeSize } from "./native.js";
/* The JSON scene layer (<argand/scene.h>): a retained scene driven by
 * JSON commands, with ops and named callbacks supplied from TypeScript. */
export const sceneFieldTypes = ["number", "integer", "boolean", "string", "choice", "color", "glyph", "element", "path",
    "json", "object", "expression", "condition", "command", "callback", "map", "tuple", "resource"];
const decoder = new TextDecoder();
/** A located refusal thrown by SceneContext.fail. */
class SceneFailure extends Error {
    at;
    constructor(at, message) {
        super(message);
        this.at = at;
    }
}
function json(value) {
    return typeof value === "string" ? value : JSON.stringify(value);
}
function constant(arena, name) {
    const value = arena.api.constant(name);
    if (value === undefined)
        throw arena.error(7);
    return Number(value);
}
/** Write a field table into lasting storage; strings and nested tables live as long as the registration. */
function fieldTable(arena, fields) {
    const type = "ArgandSceneField", size = arena.api.size(type);
    if (!fields.length)
        return 0;
    const base = arena.allocate(size * fields.length);
    fields.forEach((field, index) => {
        const at = base + index * size;
        const text = (name, value) => {
            if (value !== undefined)
                setNativeField(arena, at, type, name, arena.pointer(cString(arena, value)));
        };
        text("name", field.name);
        const kind = sceneFieldTypes.indexOf(field.type);
        if (kind < 0)
            throw arena.error(1);
        setNativeField(arena, at, type, "type", kind);
        const bounded = field.minimum !== undefined || field.maximum !== undefined;
        const flags = (field.required ? constant(arena, "ARGAND_SCENE_REQUIRED") : 0)
            | (field.list ? constant(arena, "ARGAND_SCENE_LIST") : 0) | (field.dynamic ? constant(arena, "ARGAND_SCENE_DYNAMIC") : 0)
            | (field.nullable ? constant(arena, "ARGAND_SCENE_NULLABLE") : 0) | (bounded ? constant(arena, "ARGAND_SCENE_BOUNDED") : 0);
        setNativeField(arena, at, type, "flags", flags);
        arena.setFloat64(at + arena.api.field(type, "minimum").offset, field.minimum ?? -Number.MAX_VALUE);
        arena.setFloat64(at + arena.api.field(type, "maximum").offset, field.maximum ?? Number.MAX_VALUE);
        text("choices", field.choices);
        text("fallback", field.fallback);
        text("help", field.help);
        if (field.fields?.length) {
            setNativeField(arena, at, type, "fields", fieldTable(arena, field.fields));
            setNativeField(arena, at, type, "field_count", field.fields.length);
        }
        setNativeField(arena, at, type, "min_items", toU32(field.minItems ?? 0));
        setNativeField(arena, at, type, "max_items", toU32(field.maxItems ?? 0));
        setNativeField(arena, at, type, "property", toU32(field.property ?? 0));
    });
    return base;
}
/** Argument readers bound to one live callback frame. */
function sceneArgs(frame, args, live) {
    const arena = frame.arena;
    const wrap = (arg) => {
        const read = (name) => {
            live();
            return arena.call(name, arg);
        };
        const unsigned = (name, result) => arena.unsigned(read(name), arena.api.size(result));
        return {
            get present() { return unsigned("argand_scene_present", "_Bool") !== 0n; },
            number: () => arena.float64(read("argand_scene_number")),
            integer: () => BigInt.asIntN(64, unsigned("argand_scene_integer", "int64_t")),
            bool: () => unsigned("argand_scene_bool", "_Bool") !== 0n,
            text: () => readByteView(arena, read("argand_scene_text")),
            choice: () => Number(unsigned("argand_scene_choice", "size_t")),
            color: () => readRGBA(arena, read("argand_scene_color")),
            glyph: () => {
                const glyph = read("argand_scene_glyph");
                return decoder.decode(arena.read(glyph + arena.api.field("ArgandGlyph", "utf8").offset, nativeField(arena, glyph, "ArgandGlyph", "length")));
            },
            member(name) {
                live();
                return wrap(arena.call("argand_scene_member", arg, cString(arena, name)));
            },
            get items() { return Number(unsigned("argand_scene_items", "size_t")); },
            item(index) {
                live();
                const slot = arena.value("size_t");
                arena.setUnsigned(slot, arena.api.size("size_t"), BigInt(toU32(index)));
                return wrap(arena.call("argand_scene_item", arg, slot));
            },
        };
    };
    return {
        get(name) {
            live();
            return wrap(arena.call("argand_scene_get", pointerSlot(arena, args), cString(arena, name)));
        },
    };
}
function labelOptions(arena, text, style) {
    const type = "ArgandLabelOptions", options = arena.value(type);
    arena.write(options + arena.api.field(type, "text").offset, arena.read(arena.byteView(text), arena.api.size("ArgandByteView")));
    const label = options + arena.api.field(type, "style").offset;
    const width = label + arena.api.field("ArgandLabelStyle", "width").offset;
    setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", 1);
    setNativeField(arena, width, "ArgandWidthPolicy", "emoji", 2);
    setNativeField(arena, label, "ArgandLabelStyle", "tab_stop", 4);
    writeCellStyle(arena, label + arena.api.field("ArgandLabelStyle", "color").offset, style ?? { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] });
    return pointerSlot(arena, options);
}
function cText(arena, address) {
    if (!address)
        return "";
    let end = address;
    while (arena.read(end, 1)[0] !== 0)
        end++;
    return decoder.decode(arena.read(address, end - address));
}
class SceneFrame {
    runtime;
    use;
    constructor(runtime, use) {
        this.runtime = runtime;
        this.use = use;
    }
    get size() {
        return this.use((arena, frame) => nativeSize(arena, arena.call("argand_frame_size", pointerSlot(arena, frame))));
    }
    cell(at) {
        return this.use((arena, frame) => {
            const type = "ArgandCellView", out = arena.value(type), point = arena.value("ArgandCellPoint");
            setNativeField(arena, point, "ArgandCellPoint", "x", BigInt.asUintN(32, BigInt(at.x)));
            setNativeField(arena, point, "ArgandCellPoint", "y", BigInt.asUintN(32, BigInt(at.y)));
            arena.result("argand_frame_cell", pointerSlot(arena, frame), point, pointerSlot(arena, out));
            const { offset, size } = arena.api.field(type, "owner");
            return { owner: arena.unsigned(out + offset, size), glyph: readByteView(arena, out + arena.api.field(type, "glyph").offset),
                lead: nativeCellPoint(arena, out + arena.api.field(type, "lead").offset),
                columns: nativeField(arena, out, type, "glyph_columns"),
                style: readCellStyle(arena, out + arena.api.field(type, "style").offset),
                link: readByteView(arena, out + arena.api.field(type, "link").offset),
                letters: nativeField(arena, out, type, "letters") };
        });
    }
    links() {
        return this.use((arena, frame) => readLinks(arena, pointerSlot(arena, frame)));
    }
    picture(at) {
        return this.use((arena, frame) => readPicture(this.runtime.raw, arena, pointerSlot(arena, frame), at, code => this.runtime.failure(code)));
    }
    copy() {
        return this.use((arena, frame) => copyFrame(arena, pointerSlot(arena, frame), address => this.runtime.ownFrame(address)));
    }
}
export function createScene(runtime, options = {}) {
    const raw = runtime.raw;
    let handle = 0, busy = false, publication = 0, frameAddress = 0;
    let failures = [];
    let painting;
    const ops = new Map(), callbacks = new Map();
    const host = { raw, fail: (phase, cause) => failures.push({ phase, cause }),
        paint: (context, borrow) => runtime.paint(context, borrow, host), isolate: call => runtime.isolate(call) };
    raw.withArena(arena => {
        const type = "ArgandSceneOptions", native = arena.value(type);
        const set = (name, value) => setNativeField(arena, native, type, name, toU32(value ?? 0));
        set("steps_per_second", options.stepsPerSecond);
        set("values", options.values);
        set("triggers", options.triggers);
        set("schedules", options.schedules);
        set("intents", options.intents);
        set("elements", options.elements);
        set("style_rules", options.styleRules);
        set("advance_chunk_steps", options.advanceChunkSteps);
        set("resources", options.resources);
        set("id_bytes", options.idBytes);
        const packs = native + arena.api.field(type, "packs").offset, document = packs + arena.api.field("ArgandPackLimits", "document").offset;
        const limits = options.packs ?? {};
        for (const [name, value] of [["components", limits.components], ["size", limits.size], ["chain", limits.chain], ["names", limits.names]])
            setNativeField(arena, packs, "ArgandPackLimits", name, toU32(value ?? 0));
        for (const [name, value] of [["bytes", limits.documentBytes], ["tokens", limits.documentTokens], ["depth", limits.documentDepth]])
            setNativeField(arena, document, "ArgandJsonLimits", name, toU32(value ?? 0));
        setNativeField(arena, native + arena.api.field(type, "store").offset, "ArgandStoreOptions", "path_bytes", toU32(options.storePathBytes ?? 0));
        const out = arena.value("pointer");
        arena.result("argand_scene_create", pointerSlot(arena, 0), pointerSlot(arena, native), pointerSlot(arena, out));
        handle = arena.pointer(out);
        if (options.stock === false)
            return;
        try {
            arena.result("argand_scene_register_stock", pointerSlot(arena, handle));
            for (const name of ["argand_scene_register_graph", "argand_scene_register_spatial", "argand_scene_register_simulation"]) {
                if (raw.signature(name))
                    arena.result(name, pointerSlot(arena, handle));
            }
        }
        catch (cause) {
            arena.call("argand_scene_destroy", pointerSlot(arena, handle));
            handle = 0;
            throw cause;
        }
    });
    /** Lend the scene to one synchronous call; host causes accompany a native refusal. */
    function use(call, changes = true, explain = false) {
        if (!handle)
            throw runtime.failure(5);
        if (busy)
            throw runtime.failure(6);
        busy = true;
        if (changes)
            publication++;
        failures = [];
        try {
            return raw.withArena(arena => {
                try {
                    return call(arena, pointerSlot(arena, handle));
                }
                catch (cause) {
                    const code = cause.code;
                    const error = explain && typeof code === "number" && code !== 0
                        ? runtime.sceneError(code, decoder.decode(readError(arena))) : cause;
                    if (failures.length)
                        throw runtime.callError(error instanceof Error ? error : null, failures);
                    throw error;
                }
            });
        }
        finally {
            failures = [];
            busy = false;
        }
    }
    function readError(arena) {
        const text = arena.pointer(arena.call("argand_scene_error", pointerSlot(arena, handle)));
        if (!text)
            return new Uint8Array();
        let end = text;
        while (arena.read(end, 1)[0] !== 0)
            end++;
        return arena.read(text, end - text);
    }
    function writer(name, read) {
        return use((arena, scene) => {
            const out = arena.value("pointer");
            arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
            const writer = pointerSlot(arena, arena.pointer(out));
            try {
                arena.result(name, scene, writer);
                return read(readByteView(arena, arena.call("argand_json_writer_view", writer)));
            }
            finally {
                arena.call("argand_json_writer_destroy", writer);
            }
        }, name === "argand_scene_info" || name === "argand_scene_snapshot" || name === "argand_scene_blank");
    }
    function contextFor(frame, context, live) {
        const arena = frame.arena, slot = pointerSlot(arena, context);
        const node = () => {
            live();
            return arena.call("argand_scene_context_node", slot);
        };
        const nativeScope = () => ({
            arena, tree: pointerSlot(arena, arena.pointer(arena.call("argand_scene_context_tree", slot))),
            parent: arena.call("argand_scene_context_parent", slot), mount: arena.call("argand_scene_context_mount", slot), node: node(),
            bind(address) {
                live();
                arena.result("argand_scene_context_bind", slot, address);
            },
        });
        return {
            get time() {
                live();
                return arena.unsigned(arena.call("argand_scene_context_time", slot), 8);
            },
            get element() {
                live();
                const text = arena.pointer(arena.call("argand_scene_context_element", slot));
                if (!text)
                    return undefined;
                let end = text;
                while (arena.read(end, 1)[0] !== 0)
                    end++;
                return decoder.decode(arena.read(text, end - text));
            },
            get realized() {
                return nativeField(arena, node(), "ArgandNodeId", "generation") !== 0;
            },
            fail(at, message) {
                throw new SceneFailure(at, message);
            },
            command(value) {
                live();
                arena.result("argand_scene_context_command", slot, arena.byteView(json(value)));
            },
            label(text, style) {
                live();
                const scope = nativeScope();
                const options = labelOptions(arena, text, style);
                if (nativeField(arena, scope.node, "ArgandNodeId", "generation") !== 0) {
                    arena.result("argand_label_set", scope.tree, scope.node, options);
                    return;
                }
                const out = arena.value("ArgandNodeId");
                arena.result("argand_label_mount", scope.tree, scope.parent, scope.mount, options, pointerSlot(arena, out));
                scope.bind(out);
            },
            native(call) {
                live();
                return call(nativeScope());
            },
            get authoredTime() {
                live();
                return arena.unsigned(arena.call("argand_scene_context_authored_time", slot), 8);
            },
            elements() {
                live();
                const count = Number(arena.unsigned(arena.call("argand_scene_context_element_count", slot), arena.api.size("size_t")));
                return Array.from({ length: count }, (_, index) => {
                    const at = arena.value("size_t"), op = arena.value("pointer");
                    arena.setUnsigned(at, arena.api.size("size_t"), BigInt(index));
                    const id = cText(arena, arena.pointer(arena.call("argand_scene_context_element_at", slot, at, pointerSlot(arena, op))));
                    return { id, op: cText(arena, arena.pointer(op)) };
                });
            },
            authored(id) {
                live();
                const document = arena.value("pointer"), op = arena.value("pointer");
                arena.result("argand_scene_context_authored", slot, cString(arena, id), pointerSlot(arena, document), pointerSlot(arena, op));
                const token = arena.value("uint32_t");
                const span = arena.call("argand_json_span", pointerSlot(arena, arena.pointer(document)), token);
                return { fields: JSON.parse(readByteView(arena, span)), op: cText(arena, arena.pointer(op)) };
            },
            emit(what, value, payload) {
                live();
                const number = arena.value("double");
                arena.setFloat64(number, value);
                arena.result("argand_scene_context_emit", slot, cString(arena, what), number, arena.byteView(payload === undefined ? "" : JSON.stringify(payload)));
            },
        };
    }
    /** One host callback of an op; refusals become located scene errors. */
    function opHandler(name, run) {
        return raw.callbacks({
            [name](frame) {
                let active = true;
                const live = () => { if (!active)
                    throw runtime.failure(5); };
                const arena = frame.arena, context = arena.pointer(frame.argument(0));
                const refuse = (at, message) => {
                    const status = arena.call("argand_scene_context_fail", pointerSlot(arena, context), at === undefined ? pointerSlot(arena, 0) : cString(arena, at), cString(arena, message));
                    return frame.returnValue(status);
                };
                try {
                    const result = runtime.isolate(() => run(frame, context, live));
                    if (result instanceof Promise)
                        throw new TypeError("Scene ops must return synchronously");
                    return undefined;
                }
                catch (cause) {
                    if (cause instanceof SceneFailure)
                        return refuse(cause.at, cause.message);
                    const code = cause.code;
                    if (typeof code === "number" && code > 0 && code < 9) {
                        const status = arena.value("ArgandResult");
                        arena.setUnsigned(status, arena.api.size("ArgandResult"), BigInt(code));
                        return frame.returnValue(status);
                    }
                    failures.push({ phase: "sceneOp", cause });
                    return refuse(undefined, cause instanceof Error ? cause.message : String(cause));
                }
                finally {
                    active = false;
                }
            },
        });
    }
    /** Register an op's callbacks and fill the trampoline table every member forwards through. */
    function opCallbacks(op, lasting, record) {
        const made = [];
        try {
            const args = (member) => {
                const call = op[member];
                if (!call)
                    return undefined;
                const handler = opHandler("ArgandSceneApply", (frame, context, live) => call.call(op, contextFor(frame, context, live), sceneArgs(frame, frame.arena.pointer(frame.argument(1)), live)));
                made.push(handler);
                return handler;
            };
            const apply = args("apply"), check = args("check"), collect = args("collect");
            const save = op.save ? opHandler("ArgandSceneSave", (frame, context, live) => {
                const value = op.save.call(op, contextFor(frame, context, live));
                if (value === undefined)
                    return;
                frame.arena.result("argand_json_write_raw", pointerSlot(frame.arena, frame.arena.pointer(frame.argument(1))), frame.arena.byteView(JSON.stringify(value)));
            }) : undefined;
            if (save)
                made.push(save);
            const load = op.load ? opHandler("ArgandSceneLoad", (frame, context, live) => {
                const local = frame.arena, document = local.pointer(frame.argument(1));
                const token = local.unsigned(frame.argument(2), 4);
                const span = local.call("argand_json_span", pointerSlot(local, document), (() => {
                    const slot = local.value("uint32_t");
                    local.setUnsigned(slot, 4, token);
                    return slot;
                })());
                op.load.call(op, contextFor(frame, context, live), JSON.parse(readByteView(local, span)));
            }) : undefined;
            if (load)
                made.push(load);
            const table = lasting.allocate(runtime.sceneOpSize);
            const word = (index, value) => lasting.setUnsigned(table + index * 4, 4, BigInt(value));
            word(0, apply.function("ArgandSceneApply"));
            if (save)
                word(1, save.function("ArgandSceneSave"));
            if (load)
                word(2, load.function("ArgandSceneLoad"));
            [apply, check, collect, save, load].forEach((handler, index) => word(3 + index, handler?.context ?? 0));
            const type = "ArgandSceneOp";
            setNativeField(lasting, record, type, "apply", runtime.sceneTrampoline(0));
            if (check)
                setNativeField(lasting, record, type, "check", runtime.sceneTrampoline(1));
            if (collect)
                setNativeField(lasting, record, type, "collect", runtime.sceneTrampoline(2));
            if (save)
                setNativeField(lasting, record, type, "save", runtime.sceneTrampoline(3));
            if (load)
                setNativeField(lasting, record, type, "load", runtime.sceneTrampoline(4));
            setNativeField(lasting, record, type, "user", table);
            return new Registration(undefined, undefined, made.map(handler => new Registration(handler)));
        }
        catch (cause) {
            for (const handler of made)
                handler.close();
            throw cause;
        }
    }
    function release(map, name) {
        map.get(name)?.close();
        map.delete(name);
    }
    return {
        command(value) {
            use((arena, scene) => arena.result("argand_scene_command", scene, arena.byteView(json(value))), true, true);
        },
        createFeeds(list, feedOptions = {}) {
            if (!handle)
                throw runtime.failure(5);
            let feeds = raw.withArena(arena => {
                const type = "ArgandSceneFeedOptions", native = arena.value(type);
                setNativeField(arena, native, type, "wall_seconds", BigInt.asUintN(64, BigInt(feedOptions.wallSeconds ?? 0)));
                setNativeField(arena, native, type, "utc_offset_seconds", (feedOptions.utcOffsetSeconds ?? 0) >>> 0);
                const out = arena.value("pointer");
                arena.result("argand_scene_feeds_create", pointerSlot(arena, 0), arena.byteView(json(list)), pointerSlot(arena, native), pointerSlot(arena, out));
                return arena.pointer(out);
            });
            const live = () => {
                if (!feeds)
                    throw runtime.failure(5);
                return feeds;
            };
            const errorText = () => raw.withArena(arena => cText(arena, arena.pointer(arena.call("argand_scene_feeds_error", pointerSlot(arena, live())))));
            return {
                get length() {
                    return raw.withArena(arena => Number(arena.unsigned(arena.call("argand_scene_feeds_count", pointerSlot(arena, live())), arena.api.size("size_t"))));
                },
                run(nowUs) {
                    const at = live();
                    try {
                        use((arena, scene) => {
                            const now = arena.value("ArgandTimeUs");
                            arena.setUnsigned(now, 8, toU64(nowUs));
                            arena.result("argand_scene_feeds_run", pointerSlot(arena, at), scene, now);
                        });
                    }
                    catch (cause) {
                        const code = cause.code;
                        if (typeof code === "number" && code !== 0)
                            throw runtime.sceneError(code, errorText());
                        throw cause;
                    }
                },
                get error() {
                    return errorText();
                },
                close() {
                    if (feeds) {
                        const at = feeds;
                        feeds = 0;
                        raw.withArena(arena => arena.call("argand_scene_feeds_destroy", pointerSlot(arena, at)));
                    }
                },
            };
        },
        get error() {
            if (!handle)
                throw runtime.failure(5);
            return raw.withArena(arena => decoder.decode(readError(arena)));
        },
        advance(nowUs, motion = "full") {
            if (motion !== "full" && motion !== "reduced")
                throw runtime.failure(1);
            use((arena, scene) => {
                const policy = arena.value("ArgandMotionPolicy");
                arena.setUnsigned(policy, arena.api.size("ArgandMotionPolicy"), motion === "reduced" ? 1n : 0n);
                const at = arena.value("ArgandTimeUs");
                arena.setUnsigned(at, 8, toU64(nowUs));
                arena.result("argand_scene_advance", scene, at, policy);
            }, true, true);
        },
        get time() {
            return use((arena, scene) => arena.unsigned(arena.call("argand_scene_time", scene), 8), false);
        },
        get nextUpdate() {
            return use((arena, scene) => {
                const next = arena.call("argand_scene_next_update", scene), type = "ArgandDeadline";
                return nativeField(arena, next, type, "scheduled")
                    ? arena.unsigned(next + arena.api.field(type, "at").offset, 8) : undefined;
            }, false);
        },
        render(size) {
            return use((arena, scene) => {
                const cells = arena.value("ArgandCellSize"), out = arena.value("pointer");
                writeNativeSize(arena, cells, size);
                try {
                    arena.result("argand_scene_render", scene, cells, pointerSlot(arena, out));
                }
                catch (cause) {
                    frameAddress = 0;
                    throw cause;
                }
                frameAddress = arena.pointer(out);
                const issued = publication;
                const ready = () => {
                    if (!handle || issued !== publication)
                        throw runtime.failure(5);
                    if (busy)
                        throw runtime.failure(6);
                };
                const frame = new SceneFrame(runtime, call => {
                    ready();
                    return raw.withArena(local => call(local, frameAddress));
                });
                runtime.frame(frame, ops, frame, () => {
                    ready();
                    busy = true;
                    return { handle: frameAddress, release: () => { busy = false; } };
                });
                return frame;
            });
        },
        dispatch(at, input, policy) {
            return use((arena, scene) => {
                const event = arena.value("ArgandEvent");
                const text = writeEvent(arena, event, at, input);
                const out = arena.value("ArgandDispatchResult");
                let native = 0;
                if (policy?.traverseFocus || policy?.clipboard) {
                    native = arena.value("ArgandDispatchPolicy");
                    setNativeField(arena, native, "ArgandDispatchPolicy", "traverse_focus", policy.traverseFocus ? 1 : 0);
                    setNativeField(arena, native, "ArgandDispatchPolicy", "clipboard", policy.clipboard ? 1 : 0);
                }
                arena.result("argand_scene_dispatch", scene, pointerSlot(arena, event), arena.byteView(text), pointerSlot(arena, native), pointerSlot(arena, out));
                return { consumed: nativeField(arena, out, "ArgandDispatchResult", "consumed") !== 0,
                    textDelivered: nativeField(arena, out, "ArgandDispatchResult", "text_delivered") !== 0,
                    copied: nativeField(arena, out, "ArgandDispatchResult", "copied") !== 0 };
            }, true, true);
        },
        get copied() {
            return use((arena, scene) => readByteView(arena, arena.call("argand_tree_copied", arena.call("argand_scene_tree", scene))), false);
        },
        copy(value) {
            use((arena, scene) => arena.result("argand_tree_copy", arena.call("argand_scene_tree", scene), arena.byteView(value)), false);
        },
        takePressedKey() {
            const pressed = use((arena, scene) => takePressedKey(arena, arena.call("argand_scene_tree", scene)), false);
            return pressed && { kind: "key", ...pressed.key, text: pressed.text };
        },
        setFingerSize(cells) {
            use((arena, scene) => setFingerSize(arena, arena.call("argand_scene_tree", scene), cells), false);
        },
        takesText() {
            return use((arena, scene) => readTruth(arena, arena.call("argand_tree_takes_text", arena.call("argand_scene_tree", scene))), false);
        },
        read(options = {}) {
            return use((arena, scene) => readTree(arena, arena.call("argand_scene_tree", scene), options), false);
        },
        info: () => writer("argand_scene_info", text => JSON.parse(text)),
        help: () => writer("argand_scene_help", text => JSON.parse(text)),
        blank: () => writer("argand_scene_blank", text => JSON.parse(text)),
        snapshot: () => writer("argand_scene_snapshot", text => text),
        restore(snapshot) {
            use((arena, scene) => arena.result("argand_scene_restore", scene, arena.byteView(snapshot)), true, true);
        },
        registerPack(pack) {
            use((arena, scene) => arena.result("argand_scene_register_pack", scene, arena.byteView(json(pack))), false, true);
        },
        unregisterPack(name) {
            use((arena, scene) => arena.result("argand_scene_unregister_pack", scene, cString(arena, name)), false);
        },
        expand(request) {
            return use((arena, scene) => {
                const out = arena.value("pointer");
                arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
                const writer = pointerSlot(arena, arena.pointer(out));
                try {
                    arena.result("argand_scene_expand", scene, arena.byteView(json(request)), writer);
                    return JSON.parse(readByteView(arena, arena.call("argand_json_writer_view", writer)));
                }
                finally {
                    arena.call("argand_json_writer_destroy", writer);
                }
            }, false, true);
        },
        packPut(pack, component) {
            use((arena, scene) => arena.result("argand_scene_pack_put", scene, cString(arena, pack), arena.byteView(json(component))), false, true);
        },
        packRemove(pack, component) {
            use((arena, scene) => arena.result("argand_scene_pack_remove", scene, cString(arena, pack), cString(arena, component)), false, true);
        },
        makeComponent(request) {
            return use((arena, scene) => {
                const out = arena.value("pointer");
                arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
                const writer = pointerSlot(arena, arena.pointer(out));
                try {
                    arena.result("argand_scene_make_component", scene, arena.byteView(json(request)), writer);
                    return JSON.parse(readByteView(arena, arena.call("argand_json_writer_view", writer)));
                }
                finally {
                    arena.call("argand_json_writer_destroy", writer);
                }
            }, false, true);
        },
        packWrite(pack) {
            return use((arena, scene) => {
                const out = arena.value("pointer");
                arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
                const writer = pointerSlot(arena, arena.pointer(out));
                try {
                    arena.result("argand_scene_pack_write", scene, cString(arena, pack), writer);
                    return JSON.parse(readByteView(arena, arena.call("argand_json_writer_view", writer)));
                }
                finally {
                    arena.call("argand_json_writer_destroy", writer);
                }
            }, false, true);
        },
        importSource(name, source) {
            return use((arena, scene) => {
                const out = arena.value("pointer");
                arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
                const writer = pointerSlot(arena, arena.pointer(out));
                try {
                    arena.result("argand_scene_import", scene, cString(arena, name), arena.byteView(source), writer);
                    return JSON.parse(readByteView(arena, arena.call("argand_json_writer_view", writer)));
                }
                finally {
                    arena.call("argand_json_writer_destroy", writer);
                }
            }, false, true);
        },
        registerOp(op) {
            if (typeof op?.apply !== "function" || typeof op.name !== "string")
                throw runtime.failure(1);
            const lasting = raw.openArena();
            let handlers;
            try {
                const record = lasting.value("ArgandSceneOp");
                handlers = opCallbacks(op, lasting, record);
                use(arena => {
                    const type = "ArgandSceneOp";
                    setNativeField(lasting, record, type, "name", lasting.pointer(cString(lasting, op.name)));
                    if (op.help !== undefined)
                        setNativeField(lasting, record, type, "help", lasting.pointer(cString(lasting, op.help)));
                    const kind = ["command", "element", "resource"].indexOf(op.kind ?? "command");
                    if (kind < 0)
                        throw runtime.failure(1);
                    setNativeField(lasting, record, type, "kind", kind);
                    const fields = op.fields ?? [];
                    setNativeField(lasting, record, type, "fields", fieldTable(lasting, fields));
                    setNativeField(lasting, record, type, "field_count", fields.length);
                    setNativeField(lasting, record, type, "flags", op.topLevel ? constant(arena, "ARGAND_SCENE_OP_TOP_LEVEL") : 0);
                    if (op.realizes !== undefined)
                        setNativeField(lasting, record, type, "realizes", lasting.pointer(cString(lasting, op.realizes)));
                    arena.result("argand_scene_register", pointerSlot(arena, handle), pointerSlot(arena, record));
                }, false);
            }
            catch (cause) {
                handlers?.close();
                lasting.close();
                throw cause;
            }
            release(ops, op.name);
            ops.set(op.name, new Registration(undefined, undefined, [handlers], lasting));
        },
        unregisterOp(name) {
            use(arena => arena.result("argand_scene_unregister", pointerSlot(arena, handle), cString(arena, name)), false);
            release(ops, name);
        },
        registerCallback(callback) {
            const lasting = raw.openArena();
            let registration;
            try {
                use(arena => {
                    const type = "ArgandSceneCallback", record = arena.value(type);
                    setNativeField(arena, record, type, "name", arena.pointer(cString(arena, callback.name)));
                    if (callback.help !== undefined)
                        setNativeField(arena, record, type, "help", lasting.pointer(cString(lasting, callback.help)));
                    if (callback.kind === "paintHook") {
                        setNativeField(arena, record, type, "kind", constant(arena, "ARGAND_SCENE_CALLBACK_PAINT_HOOK"));
                        registration = paintHookRecord(host, arena, record + arena.api.field(type, "paint").offset, callback.hook);
                    }
                    else if (callback.kind === "digitsInk") {
                        setNativeField(arena, record, type, "kind", constant(arena, "ARGAND_SCENE_CALLBACK_DIGITS_INK"));
                        registration = digitsInkRecord(host, arena, record + arena.api.field(type, "ink").offset, callback.ink);
                    }
                    else {
                        throw runtime.failure(1);
                    }
                    arena.result("argand_scene_register_callback", pointerSlot(arena, handle), pointerSlot(arena, record));
                }, false);
            }
            catch (cause) {
                registration?.close();
                lasting.close();
                throw cause;
            }
            release(callbacks, callback.name);
            callbacks.set(callback.name, new Registration(undefined, undefined, registration ? [registration] : [], lasting));
        },
        unregisterCallback(name) {
            use(arena => arena.result("argand_scene_unregister_callback", pointerSlot(arena, handle), cString(arena, name)), false);
            release(callbacks, name);
        },
        get cellPixels() {
            return use((arena, scene) => treeCellPixels(arena, arena.call("argand_scene_tree", scene)), false);
        },
        set cellPixels(cell) {
            use((arena, scene) => setTreeCellPixels(arena, arena.call("argand_scene_tree", scene), cell));
        },
        get terminalColors() {
            return use((arena, scene) => treeTerminalColors(arena, arena.call("argand_scene_tree", scene)), false);
        },
        set terminalColors(colors) {
            use((arena, scene) => setTreeTerminalColors(arena, arena.call("argand_scene_tree", scene), colors));
        },
        get glyphStyle() {
            return use((arena, scene) => glyphStyles[Number(arena.unsigned(arena.call("argand_tree_glyph_style", arena.call("argand_scene_tree", scene)), arena.api.size("ArgandGlyphStyle")))], false);
        },
        set glyphStyle(style) {
            const at = glyphStyles.indexOf(style);
            if (at < 0)
                throw runtime.failure(1);
            use((arena, scene) => arena.result("argand_tree_set_glyph_style", arena.call("argand_scene_tree", scene), enumSlot(arena, "ArgandGlyphStyle", at)));
        },
        setShaderPainter(painter) {
            let next;
            try {
                use((arena, scene) => {
                    const record = painter ? arena.value("ArgandShaderPainter") : 0;
                    if (painter)
                        next = shaderPainterRecord(host, arena, record, painter);
                    arena.result("argand_scene_set_shader_painter", scene, pointerSlot(arena, record));
                });
            }
            catch (cause) {
                next?.close();
                throw cause;
            }
            // The programs of the one before are gone now.
            painting?.close();
            painting = next;
        },
        close() {
            if (!handle || busy) {
                if (busy)
                    throw runtime.failure(6);
                return;
            }
            raw.withArena(arena => arena.call("argand_scene_destroy", pointerSlot(arena, handle)));
            handle = 0;
            for (const map of [ops, callbacks]) {
                for (const registration of map.values())
                    registration.close();
                map.clear();
            }
            painting?.close();
            painting = undefined;
        },
    };
}
