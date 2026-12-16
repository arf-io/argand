import { failStatus, readByteView, Registration, type HookHost } from "./hooks.js";
import type { Color } from "./index.js";
import { nativeField, readRGBA, setNativeField } from "./native.js";
import type { RawArena, RawCallbackFrame } from "./raw.js";

/* What draws a scene's shaders and 3D models (ArgandShaderPainter in
 * <argand/shader.h>). */

/** One picture of a shader that is wanted. A point that the shader sees is the same size at each scale. */
export interface ShaderFrame {
  /** Points across and down. */
  readonly columns: number;
  readonly rows: number;
  /** Points to one of the shader's own, each way: 1 or 2. */
  readonly scale: number;
  /** Pictures before this one. */
  readonly frame: number;
  /** Seconds on the shader's clock, and since the picture before. */
  readonly time: number;
  readonly delta: number;
  /** The uniforms that are given, with their numbers. One that the shader does not use is no failure. */
  readonly values: ReadonlyArray<readonly [string, Float32Array]>;
}

/** One picture of a model. Both matrices are column after column. */
export interface ModelPicture {
  readonly columns: number;
  readonly rows: number;
  /** From the model to the camera, which looks along -z. */
  readonly view: Float32Array;
  /** From there to clip space, with depths from -1 to 1. */
  readonly project: Float32Array;
  /** Toward the light, as the camera sees it; zero leaves the colors unlit. */
  readonly light: Float32Array;
  /** 0 to 1: the light where none falls. */
  readonly ambient: number;
  /** Multiplies the colors. */
  readonly tint: Color;
  /** Where the model is not. */
  readonly background: Color;
  /** Pixels across a point. */
  readonly point: number;
}

/**
 * Draws pictures that the SDK then shows in characters. `Painter` of `@arf-io/argand/webgl` is the browser's; one of
 * your own has these methods. They are synchronous. `pixels` is the program's memory, four bytes to a pixel and the upper
 * row first, and is written before the method returns: nothing may be kept of it. A picture that fails is a shader's
 * last, and what its element names beside it is shown from then on.
 */
export interface ShaderPainter<Program = any, Model = any> {
  /** Make a program of GLSL as Shadertoy has it. Throw an error whose `name` is "SourceError" where the source is at
   * fault: its message is the reason. Any other says that nothing can be drawn here. */
  compile(source: string): Program;
  draw(program: Program, frame: ShaderFrame, pixels: Uint8Array): void;
  release(program: Program): void;
  /** Models, all three methods or none. `kind` is 0 for triangles, 1 for lines and 2 for points; a vertex is 28 bytes: a
   * position and a normal of three floats each, and a color of four bytes. */
  load?(kind: number, vertices: Uint8Array): Model;
  drawModel?(model: Model, picture: ModelPicture, pixels: Uint8Array): void;
  unload?(model: Model): void;
  /** It draws with the processor: then the SDK draws the models itself, which is faster. */
  readonly software?: boolean;
}

const UNSUPPORTED = 7, INVALID = 1, CALLBACK_FAILED = 9;

function floats(arena: RawArena, address: number, count: number): Float32Array {
  return new Float32Array(arena.read(address, count * 4).buffer);
}

/** Register a painter's methods and fill an ArgandShaderPainter record at address. */
export function shaderPainterRecord(host: HookHost, arena: RawArena, address: number, painter: ShaderPainter): Registration {
  const models = [painter.load, painter.drawModel, painter.unload];
  if (![painter.compile, painter.draw, painter.release].every(method => typeof method === "function")
      || (models.some(method => method !== undefined) && !models.every(method => typeof method === "function"))) {
    throw new TypeError("A shader painter has compile, draw and release, and load, drawModel and unload or none of them");
  }
  const things = new Map<number, unknown>();
  let last = 0;
  const pointer = (frame: RawCallbackFrame, index: number) => frame.arena.pointer(frame.argument(index));
  const keep = (frame: RawCallbackFrame, index: number, thing: unknown) => {
    const slot = frame.arena.value("pointer");
    things.set(++last, thing);
    frame.arena.setPointer(slot, last);
    frame.writeOutput(index, slot, frame.arena.api.size("pointer"));
    return undefined;
  };
  const draws = (act: (frame: RawCallbackFrame) => void) => (frame: RawCallbackFrame) => {
    try {
      host.isolate(() => act(frame));
      return undefined;
    } catch (cause) {
      host.fail("shaderPainter", cause);
      return failStatus(frame, CALLBACK_FAILED);
    }
  };
  const lets = (act: (thing: any) => void) => (frame: RawCallbackFrame) => {
    const at = pointer(frame, 0), thing = things.get(at);
    things.delete(at);
    try {
      host.isolate(() => act(thing));
    } catch (cause) {
      host.fail("shaderPainter", cause);
    }
    return undefined;
  };
  const type = "ArgandShaderPainter";
  const handlers: Record<string, (frame: RawCallbackFrame) => undefined> = {
    [`${type}.compile`]: frame => {
      const local = frame.arena, source = readByteView(local, frame.argument(0));
      try {
        return keep(frame, 1, host.isolate(() => painter.compile(source)));
      } catch (cause) {
        if (!(cause instanceof Error) || cause.name !== "SourceError") return failStatus(frame, UNSUPPORTED);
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
      const number = (name: string) => nativeField(local, at, of, name);
      const columns = number("columns"), rows = number("rows"), each = "ArgandShaderValue", values: [string, Float32Array][] = [];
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
        return keep(frame, 3, host.isolate(() => painter.load!(kind, vertices)));
      } catch {
        return failStatus(frame, UNSUPPORTED);
      }
    };
    handlers[`${type}.draw_model`] = draws(frame => {
      const local = frame.arena, at = pointer(frame, 1), of = "ArgandPaintedView";
      const within = (name: string) => at + local.api.field(of, name).offset;
      const columns = nativeField(local, at, of, "columns"), rows = nativeField(local, at, of, "rows");
      painter.drawModel!(things.get(pointer(frame, 0)), { columns, rows, view: floats(local, within("view"), 16),
        project: floats(local, within("project"), 16), light: floats(local, within("light"), 3),
        ambient: floats(local, within("ambient"), 1)[0], tint: readRGBA(local, within("tint")),
        background: readRGBA(local, within("background")), point: nativeField(local, at, of, "point") },
        frame.output(2, columns * rows * 4));
    });
    handlers[`${type}.release_model`] = lets(model => painter.unload!(model));
  }
  const callbacks = host.raw.callbacks(handlers);
  for (const name of Object.keys(handlers)) {
    setNativeField(arena, address, type, name.slice(type.length + 1), callbacks.function(name));
  }
  setNativeField(arena, address, type, "context", callbacks.context);
  return new Registration(callbacks);
}
