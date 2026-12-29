import type { Motion, OffscreenFrame, Size } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import type { SceneDispatchPolicy, SceneInput, ScenePressedKey } from "./scene.js";
import { readTruth } from "./clipboard.js";
import { takePressedKey } from "./focus.js";
import { readByteView } from "./hooks.js";
import { enumSlot, nativeField, nativeSize, pointerSlot, readCString, setNativeField, sizeSlot, toI32, toI64, toU64, writeEvent,
  writeNativeSize } from "./native.js";
import { copyFrame } from "./pictures.js";
import { cString } from "./skin.js";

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
  dispatch(at: bigint, input: SceneInput, policy?: SceneDispatchPolicy):
    { readonly consumed: boolean; readonly textDelivered: boolean; readonly copied: boolean };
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
  render(): { readonly frame: OffscreenFrame; readonly generation: bigint };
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

const whyBytes = 512;

export function createSceneProject(runtime: SceneProjectRuntime, document: string | object): SceneProject {
  const raw = runtime.raw;
  let handle = raw.withArena(arena => {
    const type = "ArgandSceneProjectOptions", options = arena.value(type);
    setNativeField(arena, options, type, "prepare", runtime.prepare);
    const out = arena.value("pointer"), why = arena.allocate(whyBytes);
    try {
      arena.result("argand_scene_project_create", pointerSlot(arena, 0),
        arena.byteView(typeof document === "string" ? document : JSON.stringify(document)), pointerSlot(arena, options),
        pointerSlot(arena, out), pointerSlot(arena, why), sizeSlot(arena, whyBytes));
    } catch (cause) {
      const code = (cause as { code?: number }).code;
      if (typeof code === "number" && code !== 0) throw runtime.sceneError(code, readCString(arena, why));
      throw cause;
    }
    return arena.pointer(out);
  });

  const said = (arena: RawArena) => readCString(arena,
    arena.pointer(arena.call("argand_scene_project_error", pointerSlot(arena, handle))));

  function use<T>(call: (arena: RawArena, project: number) => T): T {
    if (!handle) throw runtime.failure(5);
    return raw.withArena(arena => {
      try {
        return call(arena, pointerSlot(arena, handle));
      } catch (cause) {
        const code = (cause as { code?: number }).code;
        if (typeof code === "number" && code !== 0) throw runtime.sceneError(code, said(arena));
        throw cause;
      }
    });
  }

  function draw<T>(arena: RawArena, project: number, take: (frame: number) => T): { made: T; generation: bigint } {
    const frame = arena.value("pointer"), generation = arena.value("uint64_t");
    arena.result("argand_scene_project_render", project, pointerSlot(arena, frame), pointerSlot(arena, generation));
    return { made: take(pointerSlot(arena, arena.pointer(frame))), generation: arena.unsigned(generation, 8) };
  }

  const text = (name: string) => use((arena, project) => readCString(arena, arena.pointer(arena.call(name, project))));

  return {
    set(field, value) {
      use((arena, project) => arena.result("argand_scene_project_set", project, cString(arena, field),
        arena.byteView(JSON.stringify(value) ?? "")));
    },
    raise(event, value = 0, payload) {
      use((arena, project) => {
        const number = arena.value("double");
        arena.setFloat64(number, value);
        arena.result("argand_scene_project_raise", project, cString(arena, event), number,
          arena.byteView(payload === undefined ? "" : JSON.stringify(payload)));
      });
    },
    go(moveOrScreen) {
      use((arena, project) => arena.result("argand_scene_project_go", project, cString(arena, moveOrScreen)));
    },
    deliver(connection, answer) {
      use((arena, project) => arena.result("argand_scene_project_deliver", project, cString(arena, connection),
        arena.byteView(answer)));
    },
    fault(connection, why) {
      use((arena, project) => arena.result("argand_scene_project_fault", project, cString(arena, connection), cString(arena, why)));
    },
    value(path) {
      const text = use((arena, project) => readByteView(arena, arena.call("argand_scene_project_value", project, cString(arena, path))));
      return text ? JSON.parse(text) : undefined;
    },
    mock(name = "", seed = 0) {
      use((arena, project) => arena.result("argand_scene_project_mock", project,
        name === null ? pointerSlot(arena, 0) : cString(arena, name), enumSlot(arena, "uint32_t", seed)));
    },
    dispatch(at, input, policy) {
      return use((arena, project) => {
        const event = arena.value("ArgandEvent"), type = "ArgandDispatchResult";
        const key = writeEvent(arena, event, at, input), out = arena.value(type), native = arena.value("ArgandDispatchPolicy");
        setNativeField(arena, native, "ArgandDispatchPolicy", "traverse_focus", policy?.traverseFocus ? 1 : 0);
        setNativeField(arena, native, "ArgandDispatchPolicy", "clipboard", policy?.clipboard ? 1 : 0);
        arena.result("argand_scene_project_dispatch", project, pointerSlot(arena, event), arena.byteView(key),
          pointerSlot(arena, native), pointerSlot(arena, out));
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
      if (motion !== "full" && motion !== "reduced") throw runtime.failure(1);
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
        if (!readTruth(arena, present)) return undefined;
        const field = (name: string) => out + arena.api.field(type, name).offset;
        const payload = readByteView(arena, field("payload"));
        return { name: readByteView(arena, field("name")), screen: readByteView(arena, field("screen")),
          payload: payload ? JSON.parse(payload) as unknown : undefined, value: arena.float64(field("value")),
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
        return Array.from({ length: count }, (_, index) => readCString(arena,
          arena.pointer(arena.call("argand_scene_project_screen_id", project, sizeSlot(arena, index)))));
      });
    },
    get moving() {
      return use((arena, project) => readTruth(arena, arena.call("argand_scene_project_moving", project)));
    },
    get error() {
      return text("argand_scene_project_error");
    },
    close() {
      if (!handle) return;
      const native = handle;
      handle = 0;
      raw.withArena(arena => arena.call("argand_scene_project_destroy", pointerSlot(arena, native)));
    },
  };
}
