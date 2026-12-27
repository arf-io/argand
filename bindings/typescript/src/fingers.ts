import { nativeField, pointerSlot, setNativeField, timeSlot, toU32, toU64, writeCellPoint, writePointerDevice } from "./native.js";
import { readTruth } from "./clipboard.js";
import type { PointerDeviceInput } from "./native.js";
import type { Point } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";

export const swipes = ["none", "left", "right", "up", "down"] as const;

/** What becomes of a finger's press when fingers scroll. One that gives way ends in a pointer cancel, and the wheel is heard
 * in its place. "keeps": it never does, as a slider's. "two": to two fingers, since one alone selects or moves something.
 * "one": to one as well, as in a list whose rows are pressed. */
export type PressYield = "keeps" | "two" | "one";

const scrolls = ["off", "two", "one"] as const;

/** Whether fingers scroll and zoom as the wheel does. The component under them hears a wheel event with `cells`. */
export interface FingerWheel {
  /** "two": two fingers scroll, and one presses and drags. "one": one does where its press gives way, and two everywhere
   * else. */
  readonly scroll?: typeof scrolls[number];
  /** Two fingers going apart or together are the wheel with Control. */
  readonly pinch?: boolean;
}

export function readFingerWheel(arena: RawArena, address: number): Required<FingerWheel> {
  const type = "ArgandFingerWheel";
  return { scroll: scrolls[nativeField(arena, address, type, "scroll")]!, pinch: readTruth(arena, address + arena.api.field(type, "pinch").offset) };
}

export function fingerWheelValue(arena: RawArena, wheel: FingerWheel): number {
  const type = "ArgandFingerWheel", address = arena.value(type), scroll = scrolls.indexOf(wheel.scroll ?? "off");
  setNativeField(arena, address, type, "scroll", toU32(scroll));
  setNativeField(arena, address, type, "pinch", wheel.pinch ? 1 : 0);
  return address;
}

/** Which gestures there are, and their bounds. Left out, it is every gesture, by fingers and pens. */
export interface FingersOptions {
  readonly noPan?: boolean;
  readonly noPinch?: boolean;
  readonly noTurn?: boolean;
  readonly noLongPress?: boolean;
  readonly noSwipe?: boolean;
  /** The mouse's first button presses long and swipes as well. */
  readonly mouse?: boolean;
  /** Microseconds; 0: 500 ms. */
  readonly longPress?: bigint;
  /** So far a finger may wander and still press long; 0: 1. */
  readonly stillRows?: number;
  /** Microseconds in which a swipe is over; 0: 300 ms. */
  readonly swipeWithin?: bigint;
  /** And it goes at least so far; 0: 4. */
  readonly swipeRows?: number;
  /** How much taller than wide a cell is; 0: 2. */
  readonly cellAspect?: number;
}

/** What the fingers did since the last event. */
export interface FingersReport {
  /** Fingers down now. */
  readonly count: number;
  /** The middle between them, in cells of the frame, */
  readonly at: Point;
  /** and how far it went. */
  readonly pan: Point;
  /** How many times as far apart they are as before; 1 is no pinch. */
  readonly pinch: number;
  /** How far they turned about the middle, in radians and clockwise. */
  readonly turn: number;
  readonly longPress: boolean;
  readonly swipe: typeof swipes[number];
  /** When `tick` has to be called. */
  readonly next?: bigint;
}

/** The part of a component's `Event` that gestures are made of. */
export interface FingersEvent {
  readonly kind: number;
  readonly at: bigint;
  readonly input: object;
}

/** Makes gestures of pointer events: two fingers move, pinch and turn, one presses long or swipes. A component keeps one,
 * captures every finger that goes down on it and gives `event` every event it hears. */
export class Fingers {
  #state?: Uint8Array;

  constructor(private readonly raw: RawAPI, public options: FingersOptions = {}) {}

  /** Take an event a component hears. Other events than a pointer's change nothing. */
  event(event: FingersEvent): FingersReport {
    return this.#run("argand_fingers_event", arena => {
      const type = "ArgandEvent", pointers = [3, 4, 5], cancel = 7, hostCancel = 10, address = arena.value(type);
      setNativeField(arena, address, type, "at", toU64(event.at));
      const input = event.input as PointerDeviceInput & { pointer: bigint; at?: Point; button?: number; pressed?: number;
        modifiers?: number; reason?: number };
      /* Of the others nothing is needed: the gained focus is one that carries nothing. */
      setNativeField(arena, address, type, "kind", [...pointers, cancel, hostCancel].includes(event.kind) ? event.kind : 8);
      if (pointers.includes(event.kind)) {
        const data = address + arena.api.field(type, "data.pointer").offset, part = "ArgandPointerInput";
        setNativeField(arena, data, part, "id", toU64(input.pointer));
        for (const name of ["button", "pressed", "modifiers"] as const) setNativeField(arena, data, part, name, toU32(input[name] ?? 0));
        if (input.at) {
          setNativeField(arena, data, part, "has_position", 1);
          writeCellPoint(arena, data + arena.api.field(part, "position").offset, input.at);
        }
        writePointerDevice(arena, data, input);
      } else if (event.kind === cancel) {
        const data = address + arena.api.field(type, "data.pointer_cancel").offset;
        setNativeField(arena, data, "ArgandPointerCancel", "id", toU64(input.pointer));
        setNativeField(arena, data, "ArgandPointerCancel", "reason", toU32(input.reason ?? 0));
      }
      return pointerSlot(arena, address);
    });
  }

  /** Report a long press when its time has come. */
  tick(now: bigint): FingersReport {
    return this.#run("argand_fingers_tick", arena => timeSlot(arena, now));
  }

  #run(name: string, argument: (arena: RawArena) => number): FingersReport {
    return this.raw.withArena(arena => {
      const state = arena.value("ArgandFingers"), size = arena.api.size("ArgandFingers"), out = arena.value("ArgandFingersReport");
      if (this.#state) arena.write(state, this.#state);
      arena.result(name, pointerSlot(arena, state), pointerSlot(arena, this.#optionsValue(arena)), argument(arena), pointerSlot(arena, out));
      this.#state = arena.read(state, size);
      const type = "ArgandFingersReport", at = (field: string) => arena.api.field(type, field);
      const real = (field: string) => arena.float64(out + at(field).offset);
      const next = out + at("next").offset, time = arena.api.field("ArgandDeadline", "at");
      return { count: nativeField(arena, out, type, "count"), at: { x: real("x"), y: real("y") }, pan: { x: real("pan_x"), y: real("pan_y") },
        pinch: real("pinch"), turn: real("turn"), longPress: !!nativeField(arena, out, type, "long_press"),
        swipe: swipes[nativeField(arena, out, type, "swipe")] ?? "none",
        ...nativeField(arena, next, "ArgandDeadline", "scheduled") ? { next: arena.unsigned(next + time.offset, time.size) } : {} };
    });
  }

  #optionsValue(arena: RawArena): number {
    const type = "ArgandFingersOptions", address = arena.value(type), o = this.options;
    const flags = { no_pan: o.noPan, no_pinch: o.noPinch, no_turn: o.noTurn, no_long_press: o.noLongPress, no_swipe: o.noSwipe, mouse: o.mouse };
    for (const [name, on] of Object.entries(flags)) setNativeField(arena, address, type, name, on ? 1 : 0);
    setNativeField(arena, address, type, "long_press_us", toU64(o.longPress ?? 0n));
    setNativeField(arena, address, type, "swipe_us", toU64(o.swipeWithin ?? 0n));
    for (const [name, value] of Object.entries({ still_rows: o.stillRows, swipe_rows: o.swipeRows, cell_aspect: o.cellAspect }))
      arena.setFloat64(address + arena.api.field(type, name).offset, value ?? 0);
    return address;
  }
}
