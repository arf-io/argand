import type { Point } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
export declare const swipes: readonly ["none", "left", "right", "up", "down"];
/** What becomes of a finger's press when fingers scroll. One that gives way ends in a pointer cancel, and the wheel is heard
 * in its place. "keeps": it never does, as a slider's. "two": to two fingers, since one alone selects or moves something.
 * "one": to one as well, as in a list whose rows are pressed. */
export type PressYield = "keeps" | "two" | "one";
declare const scrolls: readonly ["off", "two", "one"];
/** Whether fingers scroll and zoom as the wheel does. The component under them hears a wheel event with `cells`. */
export interface FingerWheel {
    /** "two": two fingers scroll, and one presses and drags. "one": one does where its press gives way, and two everywhere
     * else. */
    readonly scroll?: typeof scrolls[number];
    /** Two fingers going apart or together are the wheel with Control. */
    readonly pinch?: boolean;
}
export declare function readFingerWheel(arena: RawArena, address: number): Required<FingerWheel>;
export declare function fingerWheelValue(arena: RawArena, wheel: FingerWheel): number;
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
export declare class Fingers {
    #private;
    private readonly raw;
    options: FingersOptions;
    constructor(raw: RawAPI, options?: FingersOptions);
    /** Take an event a component hears. Other events than a pointer's change nothing. */
    event(event: FingersEvent): FingersReport;
    /** Report a long press when its time has come. */
    tick(now: bigint): FingersReport;
}
export {};
