import { nativeField, pointerSlot, setNativeField, timeSlot, toU32, toU64, writeCellPoint, writePointerDevice } from "./native.js";
import { readTruth } from "./clipboard.js";
export const swipes = ["none", "left", "right", "up", "down"];
const scrolls = ["off", "two", "one"];
export function readFingerWheel(arena, address) {
    const type = "ArgandFingerWheel";
    return { scroll: scrolls[nativeField(arena, address, type, "scroll")], pinch: readTruth(arena, address + arena.api.field(type, "pinch").offset) };
}
export function fingerWheelValue(arena, wheel) {
    const type = "ArgandFingerWheel", address = arena.value(type), scroll = scrolls.indexOf(wheel.scroll ?? "off");
    setNativeField(arena, address, type, "scroll", toU32(scroll));
    setNativeField(arena, address, type, "pinch", wheel.pinch ? 1 : 0);
    return address;
}
/** Makes gestures of pointer events: two fingers move, pinch and turn, one presses long or swipes. A component keeps one,
 * captures every finger that goes down on it and gives `event` every event it hears. */
export class Fingers {
    raw;
    options;
    #state;
    constructor(raw, options = {}) {
        this.raw = raw;
        this.options = options;
    }
    /** Take an event a component hears. Other events than a pointer's change nothing. */
    event(event) {
        return this.#run("argand_fingers_event", arena => {
            const type = "ArgandEvent", pointers = [3, 4, 5], cancel = 7, hostCancel = 10, address = arena.value(type);
            setNativeField(arena, address, type, "at", toU64(event.at));
            const input = event.input;
            /* Of the others nothing is needed: the gained focus is one that carries nothing. */
            setNativeField(arena, address, type, "kind", [...pointers, cancel, hostCancel].includes(event.kind) ? event.kind : 8);
            if (pointers.includes(event.kind)) {
                const data = address + arena.api.field(type, "data.pointer").offset, part = "ArgandPointerInput";
                setNativeField(arena, data, part, "id", toU64(input.pointer));
                for (const name of ["button", "pressed", "modifiers"])
                    setNativeField(arena, data, part, name, toU32(input[name] ?? 0));
                if (input.at) {
                    setNativeField(arena, data, part, "has_position", 1);
                    writeCellPoint(arena, data + arena.api.field(part, "position").offset, input.at);
                }
                writePointerDevice(arena, data, input);
            }
            else if (event.kind === cancel) {
                const data = address + arena.api.field(type, "data.pointer_cancel").offset;
                setNativeField(arena, data, "ArgandPointerCancel", "id", toU64(input.pointer));
                setNativeField(arena, data, "ArgandPointerCancel", "reason", toU32(input.reason ?? 0));
            }
            return pointerSlot(arena, address);
        });
    }
    /** Report a long press when its time has come. */
    tick(now) {
        return this.#run("argand_fingers_tick", arena => timeSlot(arena, now));
    }
    #run(name, argument) {
        return this.raw.withArena(arena => {
            const state = arena.value("ArgandFingers"), size = arena.api.size("ArgandFingers"), out = arena.value("ArgandFingersReport");
            if (this.#state)
                arena.write(state, this.#state);
            arena.result(name, pointerSlot(arena, state), pointerSlot(arena, this.#optionsValue(arena)), argument(arena), pointerSlot(arena, out));
            this.#state = arena.read(state, size);
            const type = "ArgandFingersReport", at = (field) => arena.api.field(type, field);
            const real = (field) => arena.float64(out + at(field).offset);
            const next = out + at("next").offset, time = arena.api.field("ArgandDeadline", "at");
            return { count: nativeField(arena, out, type, "count"), at: { x: real("x"), y: real("y") }, pan: { x: real("pan_x"), y: real("pan_y") },
                pinch: real("pinch"), turn: real("turn"), longPress: !!nativeField(arena, out, type, "long_press"),
                swipe: swipes[nativeField(arena, out, type, "swipe")] ?? "none",
                ...nativeField(arena, next, "ArgandDeadline", "scheduled") ? { next: arena.unsigned(next + time.offset, time.size) } : {} };
        });
    }
    #optionsValue(arena) {
        const type = "ArgandFingersOptions", address = arena.value(type), o = this.options;
        const flags = { no_pan: o.noPan, no_pinch: o.noPinch, no_turn: o.noTurn, no_long_press: o.noLongPress, no_swipe: o.noSwipe, mouse: o.mouse };
        for (const [name, on] of Object.entries(flags))
            setNativeField(arena, address, type, name, on ? 1 : 0);
        setNativeField(arena, address, type, "long_press_us", toU64(o.longPress ?? 0n));
        setNativeField(arena, address, type, "swipe_us", toU64(o.swipeWithin ?? 0n));
        for (const [name, value] of Object.entries({ still_rows: o.stillRows, swipe_rows: o.swipeRows, cell_aspect: o.cellAspect }))
            arena.setFloat64(address + arena.api.field(type, name).offset, value ?? 0);
        return address;
    }
}
