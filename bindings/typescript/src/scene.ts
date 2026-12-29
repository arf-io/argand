import type { CallbackFailure, Cell, Color, Frame, LinkRun, Motion, OffscreenFrame, Paint, PicturePlace, Point, Size, Style, Utf8 } from "./index.js";
import type { RawAPI, RawArena, RawCallbackFrame, RawCallbacks } from "./raw.js";
import { digitsInkRecord, type DigitsInk } from "./charts.js";
import { paintHookRecord, readByteView, Registration, type HookHost, type HookPhase, type PaintHook } from "./hooks.js";
import { shaderPainterRecord, type ShaderPainter } from "./painter.js";
import { glyphStyles, type GlyphStyle } from "./palettes.js";
import { setTreeTerminalColors, treeTerminalColors, type TerminalColors } from "./gradients.js";
import { copyFrame, readPicture, setTreeCellPixels, treeCellPixels } from "./pictures.js";
import { cString } from "./skin.js";
import { readLinks, readTruth } from "./clipboard.js";
import { setFingerSize, takePressedKey } from "./focus.js";
import { readTree, type Reading, type ReadingOptions } from "./reading.js";
import { enumSlot, writeEvent, type HostEvent } from "./native.js";
import { nativeCellPoint, nativeField, nativeSize, pointerSlot, readCellStyle, readRGBA, setNativeField, toU32,
  toU64, writeCellStyle, writeNativeSize } from "./native.js";

/* The JSON scene layer (<argand/scene.h>): a retained scene driven by
 * JSON commands, with ops and named callbacks supplied from TypeScript. */

export const sceneFieldTypes = ["number", "integer", "boolean", "string", "choice", "color", "glyph", "element", "path",
  "json", "object", "expression", "condition", "command", "callback", "map", "tuple", "resource"] as const;
export type SceneFieldType = typeof sceneFieldTypes[number];

/** One field of an op's table. Giving minimum or maximum bounds the value. */
export interface SceneField {
  readonly name: string;
  readonly type: SceneFieldType;
  readonly required?: boolean;
  /** An array of items of the type. */
  readonly list?: boolean;
  /** Command ops: also {"expression": E}, evaluated once. */
  readonly dynamic?: boolean;
  readonly nullable?: boolean;
  readonly minimum?: number;
  readonly maximum?: number;
  /** Space-separated names for choice, callback and resource fields. */
  readonly choices?: string;
  /** JSON text used when the field is absent. */
  readonly fallback?: string;
  readonly help?: string;
  readonly fields?: readonly SceneField[];
  readonly minItems?: number;
  readonly maxItems?: number;
  /** Element fields: a change writes this node property instead of realizing. */
  readonly property?: number;
}

/** One validated argument, readable while its op runs. Absent values read as zero, false or empty. */
export interface SceneArg {
  readonly present: boolean;
  number(): number;
  integer(): bigint;
  bool(): boolean;
  text(): string;
  /** The index of a choice in its field's choices. */
  choice(): number;
  color(): Color;
  glyph(): string;
  member(name: string): SceneArg;
  /** Items of a list, or the positions of a tuple. */
  readonly items: number;
  item(index: number): SceneArg;
}

export interface SceneArgs {
  get(name: string): SceneArg;
}

/** Raw access to an element op's tree, for mounting any stock component. */
export interface SceneNativeScope {
  readonly arena: RawArena;
  /** A slot holding the scene's ArgandTree pointer. */
  readonly tree: number;
  /** Slots holding the parent ArgandNodeId, the mount options and the node realized before (zero at first). */
  readonly parent: number;
  readonly mount: number;
  readonly node: number;
  /** Report the element's node, given the address of an ArgandNodeId. */
  bind(node: number): void;
}

export interface SceneContext {
  readonly time: bigint;
  /** The element id, for element ops. */
  readonly element: string | undefined;
  /** True when the element was realized before. */
  readonly realized: boolean;
  /** Fail the op with a located message; the whole transaction rolls back. */
  fail(at: string | undefined, message: string): never;
  /** Run another command inside this transaction. */
  command(json: string | object): void;
  /** Element ops: mount the element's label, or update the one realized before. */
  label(text: Utf8, style?: Style): void;
  native<T>(call: (scope: SceneNativeScope) => T): T;
  /** Element ops: the scene time of the last command that changed the element's fields. */
  readonly authoredTime: bigint;
  /** The elements of the trial model in creation order. */
  elements(): readonly { readonly id: string; readonly op: string }[];
  /** An element's authored fields: every command for it merged, before expressions and fallbacks resolve. */
  authored(id: string): { readonly fields: unknown; readonly op: string };
  /** Collect: raise "/element/<id>/<what>" with a value and an optional JSON payload. */
  emit(what: string, value: number, payload?: unknown): void;
}

export interface SceneOp {
  readonly name: string;
  readonly help?: string;
  readonly kind?: "command" | "element" | "resource";
  readonly fields?: readonly SceneField[];
  /** Not allowed inside batch, trigger commands or schedule. */
  readonly topLevel?: boolean;
  /** Space-separated public C functions the op drives. */
  readonly realizes?: string;
  apply(context: SceneContext, args: SceneArgs): void;
  /** Cross-field validation after the field table. */
  check?(context: SceneContext, args: SceneArgs): void;
  /** After each dispatch and advance, turn component output into scene events with context.emit. */
  collect?(context: SceneContext, args: SceneArgs): void;
  /** Element ops: live state that input or time changed, as one JSON value, for snapshots. */
  save?(context: SceneContext): unknown;
  /** Put saved state back after a restore realized the element. */
  load?(context: SceneContext, state: unknown): void;
}

export type SceneCallback =
  | { readonly name: string; readonly help?: string; readonly kind: "paintHook"; readonly hook: PaintHook }
  | { readonly name: string; readonly help?: string; readonly kind: "digitsInk"; readonly ink: DigitsInk };

/** Stock: a document of 16 MiB, 2^21 tokens and a depth of 40; 1024 components; 1000 columns and rows for a component;
 * a chain of 64 components made one from another; names of 255 bytes. */
export interface PackLimits {
  readonly documentBytes?: number;
  readonly documentTokens?: number;
  readonly documentDepth?: number;
  readonly components?: number;
  readonly size?: number;
  readonly chain?: number;
  readonly names?: number;
}

export interface SceneOptions {
  readonly stepsPerSecond?: number;
  readonly values?: number;
  readonly triggers?: number;
  readonly schedules?: number;
  readonly intents?: number;
  readonly elements?: number;
  readonly styleRules?: number;
  /** Commit an advance every N value steps; zero makes every advance one transaction. */
  readonly advanceChunkSteps?: number;
  readonly resources?: number;
  /** What a component pack may be; each absent or zero member is stock. */
  readonly packs?: PackLimits;
  /** The longest value path, its end included; 1024 when absent. */
  readonly storePathBytes?: number;
  /** The longest id of an element or a resource, its end included; 256 when absent. */
  readonly idBytes?: number;
  /** Register the stock vocabulary of every linked library; true when omitted. */
  readonly stock?: boolean;
}

/** A part that a scene has and its last picture does not show. bounds is [column, row, columns, rows]. */
export interface SceneBlank {
  readonly id: string;
  readonly op: string;
  readonly why: "no-room" | "nothing-drawn";
  readonly bounds: readonly [number, number, number, number];
}

export interface Scene {
  /** One command object or an array of them, as one transaction. */
  command(json: string | object): void;
  /** "where: why" for the last failure, or "" after a success. */
  readonly error: string;
  advance(nowUs: bigint, motion?: Motion): void;
  readonly time: bigint;
  /** When the scene has to be advanced and rendered next; undefined: not until a command or an input comes. */
  readonly nextUpdate: bigint | undefined;
  /** Publish the scene's tree. The frame expires at the next scene call that changes it. */
  render(size: Size): Frame;
  /** Route a key, text, paste, pointer or wheel event, turn the intents it raised into scene events and run one value
   * tick. traverseFocus lets Tab and Shift+Tab move focus when nothing consumes them. */
  dispatch(at: bigint, input: SceneInput, policy?: SceneDispatchPolicy):
    { readonly consumed: boolean; readonly textDelivered: boolean; readonly copied: boolean };
  /** The text last copied or cut in the scene, "" before the first. */
  readonly copied: string;
  /** Copy text for the program itself, as a Copy button does. The next dispatch reports it as copied. */
  copy(value: Utf8): void;
  /** Whether a paste would go into something now. */
  takesText(): boolean;
  /** Tree.takePressedKey for a scene: the key that a press of a hint has made, to be given to dispatch. */
  takePressedKey(): ScenePressedKey | undefined;
  /** Tree.setFingerSize for a scene. */
  setFingerSize(cells: Size): void;
  /** Tell what the last render shows, in the order a person reads it. An element is named with "says". */
  read(options?: ReadingOptions): Reading;
  info(): unknown;
  help(): unknown;
  /** The parts that the scene has and its last picture does not show. Render first. */
  blank(): readonly SceneBlank[];
  snapshot(): string;
  restore(snapshot: string): void;
  /** Read a component pack (docs/PACKS.md, argand.pack.v1) and keep it; the place op makes its components. */
  registerPack(pack: string | object): void;
  /** Forget a pack; what was placed from it stays. */
  unregisterPack(name: string): void;
  /** What a place request would run, without running it: commands, hidden parts, rules and target fields. */
  expand(request: string | object): unknown;
  /** Put one component (as a pack of format 2 holds it) into the pack of that name, in place of one of the same name;
   * the pack is made when there is none. A refusal changes no pack. */
  packPut(pack: string, component: string | object): void;
  /** Take one component out of a pack; a pack left with none is unregistered. */
  packRemove(pack: string, component: string): void;
  /** A pack's document, to keep in a file and register another day. */
  packWrite(pack: string): unknown;
  /** A component made from an element of the scene and what is inside it (docs/PACKS.md), ready for packPut. */
  makeComponent(request: string | object): unknown;
  /** The scene commands in the source of a program in C, Rust, Go, Python or TypeScript (chosen by the extension of
   * name), read without running it: the commands with their lines, live data, packs, an Argand Stage project carried in
   * comments, and each part not read or given a value, by line. A refusal throws a SceneError saying why. */
  importSource(name: string, source: string | Uint8Array): unknown;
  registerOp(op: SceneOp): void;
  unregisterOp(name: string): void;
  registerCallback(callback: SceneCallback): void;
  unregisterCallback(name: string): void;
  /** What every picture of the scene is drawn with: "shapes" has its models drawn by the painter, and "asDrawn" leaves
   * each its own sampling. A restore keeps it. */
  glyphStyle: GlyphStyle;
  /** The pixels of a cell where the scene is shown, so that pictures keep their shape. Zero by zero, as it begins, is
   * unknown and counts as eight by sixteen. */
  cellPixels: Size;
  /** What the terminal shows, as a tree's terminalColors. */
  get terminalColors(): Required<TerminalColors>;
  set terminalColors(colors: TerminalColors);
  /** Draw the scene's shaders and 3D models with this, or with undefined: then a shader shows what its element names
   * beside it, and the SDK draws a model itself. A restore keeps it. With one in place, a source that it refuses fails
   * the command that brings it, with the compiler's words. */
  setShaderPainter(painter: ShaderPainter | undefined): void;
  /** Live data for this scene, described as data (<argand/scene_feed.h>): a JSON array whose entries name an
   * element, the option it writes and where the value comes from. Refuses an invalid list with INVALID_ARGUMENT. */
  createFeeds(list: string | object, options?: SceneFeedOptions): SceneFeeds;
  close(): void;
}

/** What the clock source shows at scene time zero: wallSeconds (Unix time) shifted by utcOffsetSeconds. Omitted,
 * midnight, 1 January 1970, plus the scene's time, the same on every machine. */
export interface SceneFeedOptions {
  readonly wallSeconds?: bigint | number;
  readonly utcOffsetSeconds?: number;
}

export interface SceneFeeds {
  /** The number of entries. */
  readonly length: number;
  /** Send what is due at nowUs, the scene's time. Every due source runs; the first refused write throws a
   * SceneError whose explanation names the element and field. */
  run(nowUs: bigint): void;
  /** "<id>.<field>: <the scene's reason>" for the last refused run, or "". */
  readonly error: string;
  close(): void;
}

export type SceneInput = HostEvent;

/** The key that a hint pressed, as an input for the scene's dispatch. */
export interface ScenePressedKey {
  readonly kind: "key";
  readonly code: number;
  readonly modifiers: number;
  readonly state: number;
  readonly text: string;
}

export interface SceneDispatchPolicy {
  readonly traverseFocus?: boolean;
  /** The copy, cut and select-all keys work where no component uses them. */
  readonly clipboard?: boolean;
}

export interface SceneRuntime {
  readonly raw: RawAPI;
  failure(code: number): Error;
  /** A native error carrying the scene's explanation. */
  sceneError(code: number, explanation: string): Error;
  callError(native: Error | null, failures: readonly CallbackFailure[]): Error;
  isolate<T>(call: () => T): T;
  paint(context: number, borrow: () => void, host: HookHost): Paint;
  /** Let a frame stand wherever a frame is taken. Frames of one owner share what claim holds. */
  frame(frame: Frame, owner: object, publication: object, claim: () => { readonly handle: number; readonly release: () => void }): void;
  ownFrame(address: number): OffscreenFrame;
  /** The bridge trampoline for an op member: 0 apply, 1 check, 2 collect, 3 save, 4 load. */
  sceneTrampoline(kind: number): number;
  /** The size of the bridge's trampoline table. */
  readonly sceneOpSize: number;
}

const decoder = new TextDecoder();

/** A located refusal thrown by SceneContext.fail. */
class SceneFailure extends Error {
  constructor(readonly at: string | undefined, message: string) {
    super(message);
  }
}

function json(value: string | object): string {
  return typeof value === "string" ? value : JSON.stringify(value);
}

function constant(arena: RawArena, name: string): number {
  const value = arena.api.constant(name);
  if (value === undefined) throw arena.error(7);
  return Number(value);
}

/** Write a field table into lasting storage; strings and nested tables live as long as the registration. */
function fieldTable(arena: RawArena, fields: readonly SceneField[]): number {
  const type = "ArgandSceneField", size = arena.api.size(type);
  if (!fields.length) return 0;
  const base = arena.allocate(size * fields.length);
  fields.forEach((field, index) => {
    const at = base + index * size;
    const text = (name: string, value: string | undefined) => {
      if (value !== undefined) setNativeField(arena, at, type, name, arena.pointer(cString(arena, value)));
    };
    text("name", field.name);
    const kind = sceneFieldTypes.indexOf(field.type);
    if (kind < 0) throw arena.error(1);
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
function sceneArgs(frame: RawCallbackFrame, args: number, live: () => void): SceneArgs {
  const arena = frame.arena;
  const wrap = (arg: number): SceneArg => {
    const read = (name: string) => {
      live();
      return arena.call(name, arg);
    };
    const unsigned = (name: string, result: string) => arena.unsigned(read(name), arena.api.size(result));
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
        return decoder.decode(arena.read(glyph + arena.api.field("ArgandGlyph", "utf8").offset,
          nativeField(arena, glyph, "ArgandGlyph", "length")));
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

function labelOptions(arena: RawArena, text: Utf8, style?: Style): number {
  const type = "ArgandLabelOptions", options = arena.value(type);
  arena.write(options + arena.api.field(type, "text").offset, arena.read(arena.byteView(text), arena.api.size("ArgandByteView")));
  const label = options + arena.api.field(type, "style").offset;
  const width = label + arena.api.field("ArgandLabelStyle", "width").offset;
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", 1);
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", 2);
  setNativeField(arena, label, "ArgandLabelStyle", "tab_stop", 4);
  writeCellStyle(arena, label + arena.api.field("ArgandLabelStyle", "color").offset,
    style ?? { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] });
  return pointerSlot(arena, options);
}

function cText(arena: RawArena, address: number): string {
  if (!address) return "";
  let end = address;
  while (arena.read(end, 1)[0] !== 0) end++;
  return decoder.decode(arena.read(address, end - address));
}

class SceneFrame implements Frame {
  constructor(private readonly runtime: SceneRuntime, private readonly use: <T>(call: (arena: RawArena, frame: number) => T) => T) {}

  get size(): Size {
    return this.use((arena, frame) => nativeSize(arena, arena.call("argand_frame_size", pointerSlot(arena, frame))));
  }

  cell(at: Point): Cell {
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
        letters: nativeField(arena, out, type, "letters") } satisfies Cell;
    });
  }

  links(): readonly LinkRun[] {
    return this.use((arena, frame) => readLinks(arena, pointerSlot(arena, frame)));
  }

  picture(at: Point): PicturePlace | undefined {
    return this.use((arena, frame) => readPicture(this.runtime.raw, arena, pointerSlot(arena, frame), at, code => this.runtime.failure(code)));
  }

  copy(): OffscreenFrame {
    return this.use((arena, frame) => copyFrame(arena, pointerSlot(arena, frame), address => this.runtime.ownFrame(address)));
  }
}

export function createScene(runtime: SceneRuntime, options: SceneOptions = {}): Scene {
  const raw = runtime.raw;
  let handle = 0, busy = false, publication = 0, frameAddress = 0;
  let failures: CallbackFailure[] = [];
  let painting: Registration | undefined;
  const ops = new Map<string, Registration>(), callbacks = new Map<string, Registration>();
  const host: HookHost = { raw, fail: (phase: HookPhase, cause: unknown) => failures.push({ phase, cause }),
    paint: (context, borrow) => runtime.paint(context, borrow, host), isolate: call => runtime.isolate(call) };

  raw.withArena(arena => {
    const type = "ArgandSceneOptions", native = arena.value(type);
    const set = (name: string, value: number | undefined) => setNativeField(arena, native, type, name, toU32(value ?? 0));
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
    for (const [name, value] of [["components", limits.components], ["size", limits.size], ["chain", limits.chain], ["names", limits.names]] as const)
      setNativeField(arena, packs, "ArgandPackLimits", name, toU32(value ?? 0));
    for (const [name, value] of [["bytes", limits.documentBytes], ["tokens", limits.documentTokens], ["depth", limits.documentDepth]] as const)
      setNativeField(arena, document, "ArgandJsonLimits", name, toU32(value ?? 0));
    setNativeField(arena, native + arena.api.field(type, "store").offset, "ArgandStoreOptions", "path_bytes", toU32(options.storePathBytes ?? 0));
    const out = arena.value("pointer");
    arena.result("argand_scene_create", pointerSlot(arena, 0), pointerSlot(arena, native), pointerSlot(arena, out));
    handle = arena.pointer(out);
    if (options.stock === false) return;
    try {
      arena.result("argand_scene_register_stock", pointerSlot(arena, handle));
      for (const name of ["argand_scene_register_graph", "argand_scene_register_spatial", "argand_scene_register_simulation"]) {
        if (raw.signature(name)) arena.result(name, pointerSlot(arena, handle));
      }
    } catch (cause) {
      arena.call("argand_scene_destroy", pointerSlot(arena, handle));
      handle = 0;
      throw cause;
    }
  });

  /** Lend the scene to one synchronous call; host causes accompany a native refusal. */
  function use<T>(call: (arena: RawArena, scene: number) => T, changes = true, explain = false): T {
    if (!handle) throw runtime.failure(5);
    if (busy) throw runtime.failure(6);
    busy = true;
    if (changes) publication++;
    failures = [];
    try {
      return raw.withArena(arena => {
        try {
          return call(arena, pointerSlot(arena, handle));
        } catch (cause) {
          const code = (cause as { code?: number }).code;
          const error = explain && typeof code === "number" && code !== 0
            ? runtime.sceneError(code, decoder.decode(readError(arena))) : cause;
          if (failures.length) throw runtime.callError(error instanceof Error ? error : null, failures);
          throw error;
        }
      });
    } finally {
      failures = [];
      busy = false;
    }
  }

  function readError(arena: RawArena): Uint8Array {
    const text = arena.pointer(arena.call("argand_scene_error", pointerSlot(arena, handle)));
    if (!text) return new Uint8Array();
    let end = text;
    while (arena.read(end, 1)[0] !== 0) end++;
    return arena.read(text, end - text);
  }

  function writer<T>(name: string, read: (text: string) => T): T {
    return use((arena, scene) => {
      const out = arena.value("pointer");
      arena.result("argand_json_writer_create", pointerSlot(arena, 0), arena.value("size_t"), pointerSlot(arena, out));
      const writer = pointerSlot(arena, arena.pointer(out));
      try {
        arena.result(name, scene, writer);
        return read(readByteView(arena, arena.call("argand_json_writer_view", writer)));
      } finally {
        arena.call("argand_json_writer_destroy", writer);
      }
    }, name === "argand_scene_info" || name === "argand_scene_snapshot" || name === "argand_scene_blank");
  }

  function contextFor(frame: RawCallbackFrame, context: number, live: () => void): SceneContext {
    const arena = frame.arena, slot = pointerSlot(arena, context);
    const node = () => {
      live();
      return arena.call("argand_scene_context_node", slot);
    };
    const nativeScope = (): SceneNativeScope => ({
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
        if (!text) return undefined;
        let end = text;
        while (arena.read(end, 1)[0] !== 0) end++;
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
        arena.result("argand_scene_context_emit", slot, cString(arena, what), number,
          arena.byteView(payload === undefined ? "" : JSON.stringify(payload)));
      },
    };
  }

  /** One host callback of an op; refusals become located scene errors. */
  function opHandler(name: "ArgandSceneApply" | "ArgandSceneSave" | "ArgandSceneLoad",
    run: (frame: RawCallbackFrame, context: number, live: () => void) => void): RawCallbacks {
    return raw.callbacks({
      [name](frame: RawCallbackFrame) {
        let active = true;
        const live = () => { if (!active) throw runtime.failure(5); };
        const arena = frame.arena, context = arena.pointer(frame.argument(0));
        const refuse = (at: string | undefined, message: string) => {
          const status = arena.call("argand_scene_context_fail", pointerSlot(arena, context),
            at === undefined ? pointerSlot(arena, 0) : cString(arena, at), cString(arena, message));
          return frame.returnValue(status);
        };
        try {
          const result: unknown = runtime.isolate(() => run(frame, context, live));
          if (result instanceof Promise) throw new TypeError("Scene ops must return synchronously");
          return undefined;
        } catch (cause) {
          if (cause instanceof SceneFailure) return refuse(cause.at, cause.message);
          const code = (cause as { code?: number }).code;
          if (typeof code === "number" && code > 0 && code < 9) {
            const status = arena.value("ArgandResult");
            arena.setUnsigned(status, arena.api.size("ArgandResult"), BigInt(code));
            return frame.returnValue(status);
          }
          failures.push({ phase: "sceneOp", cause });
          return refuse(undefined, cause instanceof Error ? cause.message : String(cause));
        } finally {
          active = false;
        }
      },
    });
  }

  /** Register an op's callbacks and fill the trampoline table every member forwards through. */
  function opCallbacks(op: SceneOp, lasting: RawArena, record: number): Registration {
    const made: RawCallbacks[] = [];
    try {
      const args = (member: "apply" | "check" | "collect") => {
        const call = op[member];
        if (!call) return undefined;
        const handler = opHandler("ArgandSceneApply", (frame, context, live) =>
          call.call(op, contextFor(frame, context, live), sceneArgs(frame, frame.arena.pointer(frame.argument(1)), live)));
        made.push(handler);
        return handler;
      };
      const apply = args("apply")!, check = args("check"), collect = args("collect");
      const save = op.save ? opHandler("ArgandSceneSave", (frame, context, live) => {
        const value = op.save!.call(op, contextFor(frame, context, live));
        if (value === undefined) return;
        frame.arena.result("argand_json_write_raw", pointerSlot(frame.arena, frame.arena.pointer(frame.argument(1))),
          frame.arena.byteView(JSON.stringify(value)));
      }) : undefined;
      if (save) made.push(save);
      const load = op.load ? opHandler("ArgandSceneLoad", (frame, context, live) => {
        const local = frame.arena, document = local.pointer(frame.argument(1));
        const token = local.unsigned(frame.argument(2), 4);
        const span = local.call("argand_json_span", pointerSlot(local, document), (() => {
          const slot = local.value("uint32_t");
          local.setUnsigned(slot, 4, token);
          return slot;
        })());
        op.load!.call(op, contextFor(frame, context, live), JSON.parse(readByteView(local, span)));
      }) : undefined;
      if (load) made.push(load);
      const table = lasting.allocate(runtime.sceneOpSize);
      const word = (index: number, value: number) => lasting.setUnsigned(table + index * 4, 4, BigInt(value));
      word(0, apply.function("ArgandSceneApply"));
      if (save) word(1, save.function("ArgandSceneSave"));
      if (load) word(2, load.function("ArgandSceneLoad"));
      [apply, check, collect, save, load].forEach((handler, index) => word(3 + index, handler?.context ?? 0));
      const type = "ArgandSceneOp";
      setNativeField(lasting, record, type, "apply", runtime.sceneTrampoline(0));
      if (check) setNativeField(lasting, record, type, "check", runtime.sceneTrampoline(1));
      if (collect) setNativeField(lasting, record, type, "collect", runtime.sceneTrampoline(2));
      if (save) setNativeField(lasting, record, type, "save", runtime.sceneTrampoline(3));
      if (load) setNativeField(lasting, record, type, "load", runtime.sceneTrampoline(4));
      setNativeField(lasting, record, type, "user", table);
      return new Registration(undefined, undefined, made.map(handler => new Registration(handler)));
    } catch (cause) {
      for (const handler of made) handler.close();
      throw cause;
    }
  }

  function release(map: Map<string, Registration>, name: string): void {
    map.get(name)?.close();
    map.delete(name);
  }

  return {
    command(value) {
      use((arena, scene) => arena.result("argand_scene_command", scene, arena.byteView(json(value))), true, true);
    },
    createFeeds(list, feedOptions = {}) {
      if (!handle) throw runtime.failure(5);
      let feeds = raw.withArena(arena => {
        const type = "ArgandSceneFeedOptions", native = arena.value(type);
        setNativeField(arena, native, type, "wall_seconds", BigInt.asUintN(64, BigInt(feedOptions.wallSeconds ?? 0)));
        setNativeField(arena, native, type, "utc_offset_seconds", (feedOptions.utcOffsetSeconds ?? 0) >>> 0);
        const out = arena.value("pointer");
        arena.result("argand_scene_feeds_create", pointerSlot(arena, 0), arena.byteView(json(list)), pointerSlot(arena, native),
          pointerSlot(arena, out));
        return arena.pointer(out);
      });
      const live = () => {
        if (!feeds) throw runtime.failure(5);
        return feeds;
      };
      const errorText = () => raw.withArena(arena => cText(arena, arena.pointer(arena.call("argand_scene_feeds_error",
        pointerSlot(arena, live())))));
      return {
        get length() {
          return raw.withArena(arena => Number(arena.unsigned(arena.call("argand_scene_feeds_count", pointerSlot(arena, live())),
            arena.api.size("size_t"))));
        },
        run(nowUs) {
          const at = live();
          try {
            use((arena, scene) => {
              const now = arena.value("ArgandTimeUs");
              arena.setUnsigned(now, 8, toU64(nowUs));
              arena.result("argand_scene_feeds_run", pointerSlot(arena, at), scene, now);
            });
          } catch (cause) {
            const code = (cause as { code?: number }).code;
            if (typeof code === "number" && code !== 0) throw runtime.sceneError(code, errorText());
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
      if (!handle) throw runtime.failure(5);
      return raw.withArena(arena => decoder.decode(readError(arena)));
    },
    advance(nowUs, motion = "full") {
      if (motion !== "full" && motion !== "reduced") throw runtime.failure(1);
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
        } catch (cause) {
          frameAddress = 0;
          throw cause;
        }
        frameAddress = arena.pointer(out);
        const issued = publication;
        const ready = () => {
          if (!handle || issued !== publication) throw runtime.failure(5);
          if (busy) throw runtime.failure(6);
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
        arena.result("argand_scene_dispatch", scene, pointerSlot(arena, event), arena.byteView(text), pointerSlot(arena, native),
          pointerSlot(arena, out));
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
    blank: () => writer("argand_scene_blank", text => JSON.parse(text) as readonly SceneBlank[]),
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
        } finally {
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
        } finally {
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
        } finally {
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
        } finally {
          arena.call("argand_json_writer_destroy", writer);
        }
      }, false, true);
    },
    registerOp(op) {
      if (typeof op?.apply !== "function" || typeof op.name !== "string") throw runtime.failure(1);
      const lasting = raw.openArena();
      let handlers: Registration | undefined;
      try {
        const record = lasting.value("ArgandSceneOp");
        handlers = opCallbacks(op, lasting, record);
        use(arena => {
          const type = "ArgandSceneOp";
          setNativeField(lasting, record, type, "name", lasting.pointer(cString(lasting, op.name)));
          if (op.help !== undefined) setNativeField(lasting, record, type, "help", lasting.pointer(cString(lasting, op.help)));
          const kind = ["command", "element", "resource"].indexOf(op.kind ?? "command");
          if (kind < 0) throw runtime.failure(1);
          setNativeField(lasting, record, type, "kind", kind);
          const fields = op.fields ?? [];
          setNativeField(lasting, record, type, "fields", fieldTable(lasting, fields));
          setNativeField(lasting, record, type, "field_count", fields.length);
          setNativeField(lasting, record, type, "flags", op.topLevel ? constant(arena, "ARGAND_SCENE_OP_TOP_LEVEL") : 0);
          if (op.realizes !== undefined) setNativeField(lasting, record, type, "realizes", lasting.pointer(cString(lasting, op.realizes)));
          arena.result("argand_scene_register", pointerSlot(arena, handle), pointerSlot(arena, record));
        }, false);
      } catch (cause) {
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
      let registration: Registration | undefined;
      try {
        use(arena => {
          const type = "ArgandSceneCallback", record = arena.value(type);
          setNativeField(arena, record, type, "name", arena.pointer(cString(arena, callback.name)));
          if (callback.help !== undefined) setNativeField(arena, record, type, "help", lasting.pointer(cString(lasting, callback.help)));
          if (callback.kind === "paintHook") {
            setNativeField(arena, record, type, "kind", constant(arena, "ARGAND_SCENE_CALLBACK_PAINT_HOOK"));
            registration = paintHookRecord(host, arena, record + arena.api.field(type, "paint").offset, callback.hook);
          } else if (callback.kind === "digitsInk") {
            setNativeField(arena, record, type, "kind", constant(arena, "ARGAND_SCENE_CALLBACK_DIGITS_INK"));
            registration = digitsInkRecord(host, arena, record + arena.api.field(type, "ink").offset, callback.ink);
          } else {
            throw runtime.failure(1);
          }
          arena.result("argand_scene_register_callback", pointerSlot(arena, handle), pointerSlot(arena, record));
        }, false);
      } catch (cause) {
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
    get terminalColors(): Required<TerminalColors> {
      return use((arena, scene) => treeTerminalColors(arena, arena.call("argand_scene_tree", scene)), false);
    },
    set terminalColors(colors: TerminalColors) {
      use((arena, scene) => setTreeTerminalColors(arena, arena.call("argand_scene_tree", scene), colors));
    },
    get glyphStyle() {
      return use((arena, scene) => glyphStyles[Number(arena.unsigned(
        arena.call("argand_tree_glyph_style", arena.call("argand_scene_tree", scene)), arena.api.size("ArgandGlyphStyle")))], false);
    },
    set glyphStyle(style) {
      const at = glyphStyles.indexOf(style);
      if (at < 0) throw runtime.failure(1);
      use((arena, scene) => arena.result("argand_tree_set_glyph_style", arena.call("argand_scene_tree", scene),
        enumSlot(arena, "ArgandGlyphStyle", at)));
    },
    setShaderPainter(painter) {
      let next: Registration | undefined;
      try {
        use((arena, scene) => {
          const record = painter ? arena.value("ArgandShaderPainter") : 0;
          if (painter) next = shaderPainterRecord(host, arena, record, painter);
          arena.result("argand_scene_set_shader_painter", scene, pointerSlot(arena, record));
        });
      } catch (cause) {
        next?.close();
        throw cause;
      }
      // The programs of the one before are gone now.
      painting?.close();
      painting = next;
    },
    close() {
      if (!handle || busy) {
        if (busy) throw runtime.failure(6);
        return;
      }
      raw.withArena(arena => arena.call("argand_scene_destroy", pointerSlot(arena, handle)));
      handle = 0;
      for (const map of [ops, callbacks]) {
        for (const registration of map.values()) registration.close();
        map.clear();
      }
      painting?.close();
      painting = undefined;
    },
  };
}

