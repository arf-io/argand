import type { Motion, OffscreenFrame, Size } from "./index.js";
import type { RawAPI } from "./raw.js";
import type { SceneDispatchPolicy, SceneInput, ScenePressedKey } from "./scene.js";
/** Something that happened in a project, for the program. */
export interface SceneProjectEvent {
    /** The path, such as /out/called. */
    readonly name: string;
    /** The screen it came from; "" for the rules of any screen. */
    readonly screen: string;
    /** What came with it, or undefined. */
    readonly payload: unknown;
    readonly value: number;
    /** The project's time in microseconds. */
    readonly at: bigint;
    /** How many before it were dropped because nobody fetched them. */
    readonly dropped: bigint;
}
/** A program of several screens played from one JSON document (<argand/scene_project.h>, docs/PROJECTS.md): each screen a
 * scene of its own, the data they share and how one goes to another. It reads no clock and calls no server: what set,
 * raise, go, deliver and fault hand over takes effect in the next advance. A refusal throws a SceneError that says where
 * and why. */
export interface SceneProject {
    /** Give a shared field of the program ("by": "program") a value of its kind. null: it has none for now, and the last
     * one stays. */
    set(field: string, value: unknown): void;
    /** An event for the rules of the screen in view, and then for those of any screen. */
    raise(event: string, value?: number, payload?: unknown): void;
    /** Ask for a move by its id, for a screen by its id, or for "back". */
    go(moveOrScreen: string): void;
    /** Hand over what a source sent, to be read as its connection says. An answer that cannot be read is no error: it makes
     * the source failed. */
    deliver(connection: string, answer: string | Uint8Array): void;
    /** Say that a source did not answer, and why in plain words. */
    fault(connection: string, why: string): void;
    /** What is there now: "/shared/wind", "/known/wind", "/source/weather/state", "/source/weather/age" or
     * "/source/weather/why"; undefined for a path that names nothing. What was set is there from the next advance on. */
    value(path: string): unknown;
    /** From the next advance on, give the fields that a connection sets made-up values, the same for a seed in every
     * language. name is a case: everyday, empty, one, long, wide, missing, late, huge, below-zero, error or burst; "" is the
     * document's own, null ends it. seed 0 is the document's. While it is on, deliver and fault are refused. */
    mock(name?: string | null, seed?: number): void;
    /** Route one input to the screen in view and, for a key it does not take, to the rules of any screen. */
    dispatch(at: bigint, input: SceneInput, policy?: SceneDispatchPolicy): {
        readonly consumed: boolean;
        readonly textDelivered: boolean;
        readonly copied: boolean;
    };
    /** What was last copied on the screen in view, "" before the first. */
    readonly copied: string;
    /** What a clock in the live data shows at the project's time zero: Unix time, and local time minus UTC, both in seconds.
     * Until it is said that is midnight of 1 January 1970. */
    setClock(wallSeconds: number, utcOffsetSeconds?: number): void;
    /** How many pixels a cell has where the project is shown, for the pictures on every screen. */
    setCellPixels(cell: Size): void;
    /** The key that a press of a hint, as "n next", has made on any of the screens, to be given to dispatch
     * (Tree.takePressedKey). */
    takePressedKey(): ScenePressedKey | undefined;
    /** Tree.setFingerSize for every screen. */
    setFingerSize(cells: Size): void;
    /** What happens at which time, a line each, such as "at 1200 key b" (docs/PROJECTS.md, "The same cells, twice"). A line
     * is done in the first advance that reaches its time, before that frame; the very first advance does none. An error
     * names the line, and changes nothing. */
    script(text: string): void;
    /** The file the script wants the frame written to, if any. Ask after every render until there is none: the lines after a
     * dump wait for it. */
    scriptDump(): string | undefined;
    /** How many lines of the script are still to come. */
    readonly scriptLeft: number;
    /** Run up to nowUs. A rule that is refused stops nothing else: the frame is finished, and then the refusal thrown. */
    advance(nowUs: bigint, motion?: Motion): void;
    /** The frame at the document's size, a copy of your own to close, and its generation: the same number as before when
     * nothing changed. */
    render(): {
        readonly frame: OffscreenFrame;
        readonly generation: bigint;
    };
    /** Draw, and say only which frame it is. */
    generation(): bigint;
    /** The next thing that happened, or undefined. */
    nextEvent(): SceneProjectEvent | undefined;
    readonly size: Size;
    /** The project's time in microseconds. */
    readonly time: bigint;
    /** The id of the screen in view; during a transition the one that arrives. */
    readonly screen: string;
    /** The case of mock data that is on, or undefined. */
    readonly mocking: string | undefined;
    /** The ids of all screens, as the document has them. */
    readonly screens: readonly string[];
    /** Whether a transition is on its way. */
    readonly moving: boolean;
    /** "where: why" of the last call, or "". After an advance that succeeded it can name a move or a source that was
     * refused. */
    readonly error: string;
    close(): void;
}
export interface SceneProjectRuntime {
    readonly raw: RawAPI;
    failure(code: number): Error;
    sceneError(code: number, explanation: string): Error;
    ownFrame(address: number): OffscreenFrame;
    /** The bridge function that gives every screen the vocabularies of the module. */
    readonly prepare: number;
}
export declare function createSceneProject(runtime: SceneProjectRuntime, document: string | object): SceneProject;
