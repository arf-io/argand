import type { ModelPicture, ShaderFrame, ShaderPainter } from "./index.js";

/** Why a source was refused. Its name is "SourceError". */
export class SourceError extends Error {}

/**
 * The browser's graphics processor, for `Scene.setShaderPainter`: WebGL 2 on a canvas that is never shown. A browser has
 * only so many, so share one between scenes. Throws where there is no WebGL 2.
 */
export class Painter implements ShaderPainter<object, object> {
  /** A canvas of its own when omitted. */
  constructor(canvas?: OffscreenCanvas | HTMLCanvasElement);
  /** What the driver calls itself. */
  readonly renderer: string;
  readonly software: boolean;
  compile(source: string): object;
  draw(program: object, frame: ShaderFrame, pixels: Uint8Array): void;
  release(program: object): void;
  load(kind: number, vertices: Uint8Array): object;
  drawModel(model: object, picture: ModelPicture, pixels: Uint8Array): void;
  unload(model: object): void;
}
