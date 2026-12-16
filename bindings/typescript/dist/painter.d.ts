import { Registration, type HookHost } from "./hooks.js";
import type { Color } from "./index.js";
import type { RawArena } from "./raw.js";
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
/** Register a painter's methods and fill an ArgandShaderPainter record at address. */
export declare function shaderPainterRecord(host: HookHost, arena: RawArena, address: number, painter: ShaderPainter): Registration;
