import { readTruth } from "./clipboard.js";
import { takePressedKey } from "./focus.js";
import { readByteView } from "./hooks.js";
import { enumSlot, nativeField, nativeSize, pointerSlot, readCString, setNativeField, sizeSlot, toI32, toI64, toU64, writeEvent, writeNativeSize } from "./native.js";
import { copyFrame } from "./pictures.js";
import { cString } from "./skin.js";
const whyBytes = 512;
export function createSceneProject(runtime, document) {
    const raw = runtime.raw;
    let handle = raw.withArena(arena => {
        const type = "ArgandSceneProjectOptions", options = arena.value(type);
        setNativeField(arena, options, type, "prepare", runtime.prepare);
        const out = arena.value("pointer"), why = arena.allocate(whyBytes);
        try {
            arena.result("argand_scene_project_create", pointerSlot(arena, 0), arena.byteView(typeof document === "string" ? document : JSON.stringify(document)), pointerSlot(arena, options), pointerSlot(arena, out), pointerSlot(arena, why), sizeSlot(arena, whyBytes));
        }
        catch (cause) {
            const code = cause.code;
            if (typeof code === "number" && code !== 0)
                throw runtime.sceneError(code, readCString(arena, why));
            throw cause;
        }
        return arena.pointer(out);
    });
    const said = (arena) => readCString(arena, arena.pointer(arena.call("argand_scene_project_error", pointerSlot(arena, handle))));
    function use(call) {
        if (!handle)
            throw runtime.failure(5);
        return raw.withArena(arena => {
            try {
                return call(arena, pointerSlot(arena, handle));
            }
            catch (cause) {
                const code = cause.code;
                if (typeof code === "number" && code !== 0)
                    throw runtime.sceneError(code, said(arena));
                throw cause;
            }
        });
    }
    function draw(arena, project, take) {
        const frame = arena.value("pointer"), generation = arena.value("uint64_t");
        arena.result("argand_scene_project_render", project, pointerSlot(arena, frame), pointerSlot(arena, generation));
        return { made: take(pointerSlot(arena, arena.pointer(frame))), generation: arena.unsigned(generation, 8) };
    }
    const text = (name) => use((arena, project) => readCString(arena, arena.pointer(arena.call(name, project))));
    return {
        set(field, value) {
            use((arena, project) => arena.result("argand_scene_project_set", project, cString(arena, field), arena.byteView(JSON.stringify(value) ?? "")));
        },
        raise(event, value = 0, payload) {
            use((arena, project) => {
                const number = arena.value("double");
                arena.setFloat64(number, value);
                arena.result("argand_scene_project_raise", project, cString(arena, event), number, arena.byteView(payload === undefined ? "" : JSON.stringify(payload)));
            });
        },
        go(moveOrScreen) {
            use((arena, project) => arena.result("argand_scene_project_go", project, cString(arena, moveOrScreen)));
        },
        deliver(connection, answer) {
            use((arena, project) => arena.result("argand_scene_project_deliver", project, cString(arena, connection), arena.byteView(answer)));
        },
        fault(connection, why) {
            use((arena, project) => arena.result("argand_scene_project_fault", project, cString(arena, connection), cString(arena, why)));
        },
        value(path) {
            const text = use((arena, project) => readByteView(arena, arena.call("argand_scene_project_value", project, cString(arena, path))));
            return text ? JSON.parse(text) : undefined;
        },
        mock(name = "", seed = 0) {
            use((arena, project) => arena.result("argand_scene_project_mock", project, name === null ? pointerSlot(arena, 0) : cString(arena, name), enumSlot(arena, "uint32_t", seed)));
        },
        dispatch(at, input, policy) {
            return use((arena, project) => {
                const event = arena.value("ArgandEvent"), type = "ArgandDispatchResult";
                const key = writeEvent(arena, event, at, input), out = arena.value(type), native = arena.value("ArgandDispatchPolicy");
                setNativeField(arena, native, "ArgandDispatchPolicy", "traverse_focus", policy?.traverseFocus ? 1 : 0);
                setNativeField(arena, native, "ArgandDispatchPolicy", "clipboard", policy?.clipboard ? 1 : 0);
                arena.result("argand_scene_project_dispatch", project, pointerSlot(arena, event), arena.byteView(key), pointerSlot(arena, native), pointerSlot(arena, out));
                return { consumed: nativeField(arena, out, type, "consumed") !== 0,
                    textDelivered: nativeField(arena, out, type, "text_delivered") !== 0, copied: nativeField(arena, out, type, "copied") !== 0 };
            });
        },
        get copied() {
            return use((arena, project) => readByteView(arena, arena.call("argand_scene_project_copied", project)));
        },
        setClock(wallSeconds, utcOffsetSeconds = 0) {
            use((arena, project) => {
                const wall = arena.value("int64_t"), offset = arena.value("int32_t");
                arena.setUnsigned(wall, 8, BigInt.asUintN(64, toI64(BigInt(wallSeconds))));
                arena.setUnsigned(offset, 4, BigInt(toI32(utcOffsetSeconds) >>> 0));
                arena.result("argand_scene_project_set_clock", project, wall, offset);
            });
        },
        setCellPixels(cell) {
            use((arena, project) => {
                const size = arena.value("ArgandCellSize");
                writeNativeSize(arena, size, cell);
                arena.result("argand_scene_project_set_cell_pixels", project, size);
            });
        },
        takePressedKey() {
            const pressed = use((arena, project) => takePressedKey(arena, project, "argand_scene_project_take_pressed_key"));
            return pressed && { kind: "key", ...pressed.key, text: pressed.text };
        },
        setFingerSize(cells) {
            use((arena, project) => {
                const size = arena.value("ArgandCellSize");
                writeNativeSize(arena, size, cells);
                arena.result("argand_scene_project_set_finger_size", project, size);
            });
        },
        script(lines) {
            use((arena, project) => arena.result("argand_scene_project_script", project, arena.byteView(lines)));
        },
        scriptDump() {
            return use((arena, project) => {
                const path = arena.value("ArgandByteView"), present = arena.value("_Bool");
                arena.result("argand_scene_project_script_dump", project, pointerSlot(arena, path), pointerSlot(arena, present));
                return readTruth(arena, present) ? readByteView(arena, path) : undefined;
            });
        },
        get scriptLeft() {
            return use((arena, project) => Number(arena.unsigned(arena.call("argand_scene_project_script_left", project), arena.api.size("size_t"))));
        },
        advance(nowUs, motion = "full") {
            if (motion !== "full" && motion !== "reduced")
                throw runtime.failure(1);
            use((arena, project) => {
                const policy = arena.value("ArgandMotionPolicy"), at = arena.value("ArgandTimeUs");
                arena.setUnsigned(policy, arena.api.size("ArgandMotionPolicy"), motion === "reduced" ? 1n : 0n);
                arena.setUnsigned(at, 8, toU64(nowUs));
                arena.result("argand_scene_project_advance", project, at, policy);
            });
        },
        render() {
            return use((arena, project) => {
                const { made, generation } = draw(arena, project, frame => copyFrame(arena, frame, address => runtime.ownFrame(address)));
                return { frame: made, generation };
            });
        },
        generation: () => use((arena, project) => draw(arena, project, () => undefined).generation),
        nextEvent() {
            return use((arena, project) => {
                const type = "ArgandSceneProjectEvent", out = arena.value(type), present = arena.value("_Bool");
                arena.result("argand_scene_project_next_event", project, pointerSlot(arena, out), pointerSlot(arena, present));
                if (!readTruth(arena, present))
                    return undefined;
                const field = (name) => out + arena.api.field(type, name).offset;
                const payload = readByteView(arena, field("payload"));
                return { name: readByteView(arena, field("name")), screen: readByteView(arena, field("screen")),
                    payload: payload ? JSON.parse(payload) : undefined, value: arena.float64(field("value")),
                    at: arena.unsigned(field("at"), 8), dropped: arena.unsigned(field("dropped"), 8) };
            });
        },
        get size() {
            return use((arena, project) => nativeSize(arena, arena.call("argand_scene_project_size", project)));
        },
        get time() {
            return use((arena, project) => arena.unsigned(arena.call("argand_scene_project_time", project), 8));
        },
        get screen() {
            return text("argand_scene_project_screen");
        },
        get mocking() {
            return use((arena, project) => {
                const name = arena.pointer(arena.call("argand_scene_project_mocking", project));
                return name ? readCString(arena, name) : undefined;
            });
        },
        get screens() {
            return use((arena, project) => {
                const count = Number(arena.unsigned(arena.call("argand_scene_project_screen_count", project), arena.api.size("size_t")));
                return Array.from({ length: count }, (_, index) => readCString(arena, arena.pointer(arena.call("argand_scene_project_screen_id", project, sizeSlot(arena, index)))));
            });
        },
        get moving() {
            return use((arena, project) => readTruth(arena, arena.call("argand_scene_project_moving", project)));
        },
        get error() {
            return text("argand_scene_project_error");
        },
        close() {
            if (!handle)
                return;
            const native = handle;
            handle = 0;
            raw.withArena(arena => arena.call("argand_scene_project_destroy", pointerSlot(arena, native)));
        },
    };
}
