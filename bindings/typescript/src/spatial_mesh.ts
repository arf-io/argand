import type { CallbackFailure, Color, CompositeOptions, OffscreenFrame, PaintAddress, PlotOptions, Point, SampleOptions, Size,
  Utf8, Vec3 } from "./index.js";
import { averageCode } from "./charts.js";
import { glyphStyles } from "./native.js";
import type { RawAPI, RawArena } from "./raw.js";
import { cameraPointer, checkedCount, field, pointer, readDouble, readUInt, readVector, transformPointer,
  writeProjection, writeUInt, writeVector, type SpatialCamera, type SpatialProjection, type SpatialTransform } from "./spatial.js";

export interface SpatialVertex {
  readonly position: Vec3;
  readonly uv: Point;
}

export interface SpatialFace {
  readonly indices: readonly [number, number, number];
  readonly primitiveId: bigint;
}

export interface SpatialMeshData {
  readonly vertices: readonly SpatialVertex[];
  readonly faces: readonly SpatialFace[];
  /** One per vertex; a fragment multiplies the tint by its interpolated vertex colors. */
  readonly vertexColors?: readonly Color[];
  /** One per face. */
  readonly faceColors?: readonly Color[];
}

export interface SpatialObjOptions {
  /** Reject nonplanar and self-crossing polygons instead of cutting them. */
  readonly strictPolygons?: boolean;
  /** The longest number or index, in bytes; zero or absent: 128. */
  readonly maxNumberBytes?: number;
  /** The most corners of one face; zero or absent: 256. */
  readonly maxFaceVertices?: number;
}

/** Depth-tested segments: consecutive pairs, or one connected strip. */
export interface SpatialLines {
  readonly points: readonly Vec3[];
  /** One per point; omit to use color. */
  readonly colors?: readonly Color[];
  readonly color?: Color;
  readonly strip?: boolean;
  /** View units toward the camera. */
  readonly depthBias?: number;
  readonly transform?: SpatialTransform;
  readonly objectId?: bigint;
  readonly owner?: bigint;
}

/** Depth-tested discs; radius in samples and worldRadius in world units add. */
export interface SpatialPoints {
  readonly points: readonly Vec3[];
  readonly colors?: readonly Color[];
  readonly color?: Color;
  readonly radius?: number;
  readonly worldRadius?: number;
  readonly depthBias?: number;
  readonly transform?: SpatialTransform;
  readonly objectId?: bigint;
  readonly owner?: bigint;
}

/** Flat lighting; a zero direction leaves colors unlit. */
export interface SpatialLight {
  readonly direction: Vec3;
  readonly ambient?: number;
  /** The direction is relative to the camera and follows it. */
  readonly viewSpace?: boolean;
}

export interface SpatialFragment {
  readonly kind: "triangle" | "line" | "point";
  readonly objectId: bigint;
  readonly primitiveId: bigint;
  readonly sample: Point;
  readonly depth: number;
  readonly view: Vec3;
  readonly normal: Vec3;
  readonly weights: Vec3;
  readonly uv: Point;
  /** Tint, mesh colors, texture and light applied. */
  readonly color: Color;
}

/** Replace a fragment's color before it is layered; alpha zero discards it. Return nothing to keep it. */
export type SpatialShade = (fragment: SpatialFragment) => Color | undefined | void;

export interface SpatialMesh {
  /** Copy the indexed triangles and vertices. */
  data(): SpatialMeshData;
  close(): void;
}

export interface SpatialTexture {
  readonly pixels: readonly Color[];
  readonly size: Size;
  /** Row stride in pixels. Zero or omission means tightly packed. */
  readonly stride?: number;
  readonly filter?: "nearest" | "bilinear";
  readonly horizontal?: PaintAddress;
  readonly vertical?: PaintAddress;
}

export interface SpatialMeshInstance {
  readonly mesh: SpatialMesh;
  readonly transform?: SpatialTransform;
  readonly objectId: bigint;
  readonly owner: bigint;
  readonly tint: Color;
  readonly texture?: SpatialTexture;
}

export interface SpatialRasterOptions {
  readonly projection: SpatialProjection;
  /** Omit the camera when transformed positions are already in view space. */
  readonly camera?: SpatialCamera;
  readonly samples: Size;
  readonly background: Color;
  readonly sampleLimit?: number;
  readonly triangleLimit?: number;
  readonly lines?: readonly SpatialLines[];
  readonly points?: readonly SpatialPoints[];
  readonly light?: SpatialLight;
  /** Translucent fragments kept per sample, 1 to 16; zero selects 4. */
  readonly layers?: number;
  readonly composite?: CompositeOptions;
  readonly shade?: SpatialShade;
}

export interface SpatialRasterSample {
  readonly color: Color;
  readonly owner: bigint;
  readonly covered: boolean;
  readonly objectId: bigint;
  readonly primitiveId: bigint;
  readonly depth: number;
  readonly uv: Point;
}

export interface SpatialCellHit {
  readonly samplePosition: Point;
  readonly sample: SpatialRasterSample;
}

export type SpatialSampling = NonNullable<PlotOptions["sampling"]>;
/** A sampling mode, or a mode with the rule that averages the samples behind each cell. */
export type SpatialCellSampling = SpatialSampling | SampleOptions;

export interface SpatialRaster {
  readonly size: Size;
  readonly cellSize: Size;
  sample(position: Point): SpatialRasterSample;
  cellHit(cell: Point): SpatialCellHit | undefined;
  /** Produce a new frame whose cells remain valid after the raster is closed. */
  frame(mode: SpatialCellSampling): OffscreenFrame;
  close(): void;
}

export interface SpatialMeshes {
  createMesh(data: SpatialMeshData): SpatialMesh;
  decodeOBJ(source: Utf8, options?: SpatialObjOptions): SpatialMesh;
  rasterize(options: SpatialRasterOptions, instances: readonly SpatialMeshInstance[]): SpatialRaster;
}

type Failure = (code: number) => Error;
type FrameFactory = (handle: number) => OffscreenFrame;
type NativeOwner = { active(): number; close(): void; retain(): () => void };

/** What the mesh bindings borrow from the typed layer. */
export interface MeshHost {
  composite(arena: RawArena, options: CompositeOptions | undefined): number;
  callError(native: Error | null, failures: CallbackFailure[]): Error;
}

function uint32(value: number): bigint {
  if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) throw new RangeError("Expected an unsigned 32-bit integer");
  return BigInt(value);
}

function uint64(value: bigint): bigint {
  if (typeof value !== "bigint" || BigInt.asUintN(64, value) !== value) throw new RangeError("Expected an unsigned 64-bit bigint");
  return value;
}

function writeSize(arena: RawArena, address: number, size: Size): void {
  writeUInt(arena, address, "ArgandCellSize", "columns", uint32(size.columns));
  writeUInt(arena, address, "ArgandCellSize", "rows", uint32(size.rows));
}

function readSize(arena: RawArena, address: number): Size {
  return { columns: Number(readUInt(arena, address, "ArgandCellSize", "columns")),
    rows: Number(readUInt(arena, address, "ArgandCellSize", "rows")) };
}

function writeUV(arena: RawArena, address: number, uv: Point): void {
  arena.setFloat64(field(arena, address, "ArgandPoint", "x"), uv.x);
  arena.setFloat64(field(arena, address, "ArgandPoint", "y"), uv.y);
}

function readUV(arena: RawArena, address: number): Point {
  return { x: readDouble(arena, address, "ArgandPoint", "x"), y: readDouble(arena, address, "ArgandPoint", "y") };
}

function cellSlot(arena: RawArena, point: Point): number {
  const type = "ArgandCellPoint", address = arena.value(type);
  for (const axis of ["x", "y"] as const) {
    const value = point[axis];
    if (!Number.isInteger(value) || value < -0x80000000 || value > 0x7fffffff) {
      throw new RangeError("Expected a signed 32-bit integer");
    }
    writeUInt(arena, address, type, axis, BigInt(value));
  }
  return address;
}

function readCellPoint(arena: RawArena, address: number): Point {
  const coordinate = (axis: "x" | "y") => Number(BigInt.asIntN(32, readUInt(arena, address, "ArgandCellPoint", axis)));
  return { x: coordinate("x"), y: coordinate("y") };
}

function writeColor(arena: RawArena, address: number, color: Color): void {
  const rgba = new Uint8Array(4);
  for (let i = 0; i < rgba.length; i++) {
    const channel = color[i];
    if (!Number.isInteger(channel) || channel < 0 || channel > 255) throw new RangeError("Expected a color channel from zero to 255");
    rgba[i] = channel;
  }
  arena.write(address, rgba);
}

function readColor(arena: RawArena, address: number): Color {
  const data = arena.read(address, arena.api.size("ArgandRgba"));
  return [data[0], data[1], data[2], data[3]];
}

function sizeSlot(arena: RawArena, value: number): number {
  const out = arena.value("size_t");
  arena.setUnsigned(out, arena.api.size("size_t"), uint32(value));
  return out;
}

function samplingSlot(arena: RawArena, mode: SpatialSampling, failure: Failure): number {
  const code = glyphStyles.indexOf(mode);
  if (code < 0) throw failure(1);
  const out = arena.value("ArgandGlyphStyle");
  arena.setUnsigned(out, arena.api.size("ArgandGlyphStyle"), BigInt(code));
  return out;
}

/** A native object closed by its handle, and kept alive while a mount borrows it. */
function nativeOwner(raw: RawAPI, address: number, destroy: string, failure: Failure): NativeOwner {
  let closed = false, borrowers = 0;
  const release = () => {
    if (!address || !closed || borrowers) return;
    const native = address;
    address = 0;
    raw.withArena(arena => arena.call(destroy, pointer(arena, native)));
  };
  return {
    active() {
      if (!address || closed) throw failure(5);
      return address;
    },
    close() {
      closed = true;
      release();
    },
    retain() {
      if (!address || closed) throw failure(5);
      borrowers++;
      let held = true;
      return () => {
        if (!held) return;
        held = false;
        borrowers--;
        release();
      };
    },
  };
}

const dataType = "ArgandSpatialMeshData";
const vertexType = "ArgandSpatialVertex";
type MeshFailure = Failure;
const faceType = "ArgandSpatialFace";

function meshInput(arena: RawArena, data: SpatialMeshData, failure: MeshFailure): number {
  const out = arena.value(dataType);
  const { vertices, faces } = data;
  const vStride = arena.api.size(vertexType), fStride = arena.api.size(faceType);
  const vCount = checkedCount(vertices.length, vStride, failure), fCount = checkedCount(faces.length, fStride, failure);
  const vBase = vCount ? arena.allocate(vCount * vStride) : 0;
  const fBase = fCount ? arena.allocate(fCount * fStride) : 0;
  for (let i = 0; i < vCount; i++) {
    const address = vBase + i * vStride;
    const { position, uv } = vertices[i];
    writeVector(arena, field(arena, address, vertexType, "position"), position);
    writeUV(arena, field(arena, address, vertexType, "uv"), uv);
  }
  const indexSize = arena.api.size("uint32_t");
  for (let i = 0; i < fCount; i++) {
    const address = fBase + i * fStride;
    const { indices, primitiveId } = faces[i];
    if (indices.length !== 3) throw failure(1);
    const start = field(arena, address, faceType, "indices");
    for (let j = 0; j < 3; j++) arena.setUnsigned(start + j * indexSize, indexSize, uint32(indices[j]));
    writeUInt(arena, address, faceType, "primitive_id", uint64(primitiveId));
  }
  arena.setPointer(field(arena, out, dataType, "vertices"), vBase);
  arena.setPointer(field(arena, out, dataType, "faces"), fBase);
  writeUInt(arena, out, dataType, "vertex_count", BigInt(vCount));
  writeUInt(arena, out, dataType, "face_count", BigInt(fCount));
  for (const [key, name, count] of [["vertexColors", "vertex_colors", vCount], ["faceColors", "face_colors", fCount]] as const) {
    const colors = data[key];
    if (colors === undefined) continue;
    if (colors.length !== count) throw failure(1);
    arena.setPointer(field(arena, out, dataType, name), colorArray(arena, colors, failure));
  }
  return pointer(arena, out);
}

function colorArray(arena: RawArena, colors: readonly Color[], failure: Failure): number {
  const size = arena.api.size("ArgandRgba"), count = checkedCount(colors.length, size, failure);
  const base = count ? arena.allocate(count * size) : 0;
  for (let i = 0; i < count; i++) writeColor(arena, base + i * size, colors[i]);
  return base;
}

function vectorArray(arena: RawArena, points: readonly Vec3[], failure: Failure): number {
  const size = arena.api.size("ArgandVec3"), count = checkedCount(points.length, size, failure);
  const base = count ? arena.allocate(count * size) : 0;
  for (let i = 0; i < count; i++) writeVector(arena, base + i * size, points[i]);
  return base;
}

/** Write ArgandSpatialLines or ArgandSpatialPoints records into arena; returns the array address. */
export function geometryArray(arena: RawArena, kind: "lines" | "points", items: readonly (SpatialLines | SpatialPoints)[],
  failure: Failure): number {
  const type = kind === "lines" ? "ArgandSpatialLines" : "ArgandSpatialPoints";
  const size = arena.api.size(type), count = checkedCount(items.length, size, failure);
  const base = count ? arena.allocate(count * size) : 0;
  for (let i = 0; i < count; i++) {
    const at = base + i * size, item = items[i];
    arena.setPointer(field(arena, at, type, "points"), vectorArray(arena, item.points, failure));
    writeUInt(arena, at, type, "count", BigInt(item.points.length));
    if (item.colors) {
      if (item.colors.length !== item.points.length) throw failure(1);
      arena.setPointer(field(arena, at, type, "colors"), colorArray(arena, item.colors, failure));
    }
    writeColor(arena, field(arena, at, type, "color"), item.color ?? [255, 255, 255, 255]);
    arena.setFloat64(field(arena, at, type, "depth_bias"), item.depthBias ?? 0);
    if (item.transform) arena.setPointer(field(arena, at, type, "transform"),
      arena.pointer(transformPointer(arena, item.transform, failure)));
    writeUInt(arena, at, type, "object_id", uint64(item.objectId ?? 0n));
    writeUInt(arena, at, type, "owner", uint64(item.owner ?? 0n));
    if (kind === "lines") {
      writeUInt(arena, at, type, "strip", (item as SpatialLines).strip ? 1n : 0n);
    } else {
      arena.setFloat64(field(arena, at, type, "radius"), (item as SpatialPoints).radius ?? 0);
      arena.setFloat64(field(arena, at, type, "world_radius"), (item as SpatialPoints).worldRadius ?? 0);
    }
  }
  return base;
}

export function writeLight(arena: RawArena, address: number, light: SpatialLight): void {
  const type = "ArgandSpatialLight";
  writeVector(arena, field(arena, address, type, "direction"), light.direction);
  arena.setFloat64(field(arena, address, type, "ambient"), light.ambient ?? 0);
  writeUInt(arena, address, type, "view_space", light.viewSpace ? 1n : 0n);
}

export function writeSampleOptions(arena: RawArena, address: number, sampling: SpatialCellSampling, failure: Failure): void {
  const value = typeof sampling === "string" ? { mode: sampling } : sampling;
  const mode = glyphStyles.indexOf(value.mode);
  if (mode < 0) throw failure(1);
  writeUInt(arena, address, "ArgandSampleOptions", "mode", BigInt(mode));
  writeUInt(arena, address, "ArgandSampleOptions", "average", BigInt(averageCode(arena, value.average)));
}

const fragmentKinds = ["triangle", "line", "point"] as const;

/** Register a fragment shade; failures are collected for the caller. */
export function spatialShade(raw: RawAPI, shade: SpatialShade, report: (failure: CallbackFailure) => void,
  name = "ArgandSpatialRasterOptions.shade") {
  return raw.callbacks({
    [name]: frame => {
      const arena = frame.arena, at = arena.pointer(frame.argument(0)), type = "ArgandSpatialFragment";
      try {
        const color = shade({ kind: fragmentKinds[Number(readUInt(arena, at, type, "kind"))],
          objectId: readUInt(arena, at, type, "object_id"), primitiveId: readUInt(arena, at, type, "primitive_id"),
          sample: readCellPoint(arena, field(arena, at, type, "sample")), depth: readDouble(arena, at, type, "depth"),
          view: readVector(arena, field(arena, at, type, "view")), normal: readVector(arena, field(arena, at, type, "normal")),
          weights: readVector(arena, field(arena, at, type, "weights")), uv: readUV(arena, field(arena, at, type, "uv")),
          color: readColor(arena, field(arena, at, type, "color")) });
        if (color instanceof Promise) throw new TypeError("A fragment shade must return synchronously");
        if (color === undefined) return undefined;
        const out = arena.value("ArgandRgba");
        writeColor(arena, out, color);
        frame.writeOutput(1, out, arena.api.size("ArgandRgba"));
      } catch (cause) {
        report({ phase: "modelShade", cause });
        const result = arena.value("ArgandResult");
        arena.setUnsigned(result, arena.api.size("ArgandResult"), 9n);
        return frame.returnValue(result);
      }
      return undefined;
    },
  });
}

function meshOutput(arena: RawArena, out: number): SpatialMeshData {
  const vBase = arena.pointer(field(arena, out, dataType, "vertices")), fBase = arena.pointer(field(arena, out, dataType, "faces"));
  const vStride = arena.api.size(vertexType), fStride = arena.api.size(faceType), indexSize = arena.api.size("uint32_t");
  const vertices = Array.from({ length: Number(readUInt(arena, out, dataType, "vertex_count")) }, (_, i) => {
    const address = vBase + i * vStride;
    return { position: readVector(arena, field(arena, address, vertexType, "position")),
      uv: readUV(arena, field(arena, address, vertexType, "uv")) };
  });
  const faces = Array.from({ length: Number(readUInt(arena, out, dataType, "face_count")) }, (_, i): SpatialFace => {
    const address = fBase + i * fStride, start = field(arena, address, faceType, "indices");
    const index = (j: number) => Number(arena.unsigned(start + j * indexSize, indexSize));
    return { indices: [index(0), index(1), index(2)], primitiveId: readUInt(arena, address, faceType, "primitive_id") };
  });
  const colors = (name: string, count: number): Color[] | undefined => {
    const base = arena.pointer(field(arena, out, dataType, name)), size = arena.api.size("ArgandRgba");
    return base ? Array.from({ length: count }, (_, i) => readColor(arena, base + i * size)) : undefined;
  };
  const vertexColors = colors("vertex_colors", vertices.length), faceColors = colors("face_colors", faces.length);
  return { vertices, faces, ...(vertexColors ? { vertexColors } : {}), ...(faceColors ? { faceColors } : {}) };
}

function writeTexture(arena: RawArena, entry: number, texture: SpatialTexture, failure: Failure): void {
  const { pixels, size, stride = 0, filter = "nearest", horizontal = 0, vertical = 0 } = texture;
  const colorSize = arena.api.size("ArgandRgba"), count = checkedCount(pixels.length, colorSize, failure);
  const colors = count ? arena.allocate(count * colorSize) : 0;
  for (let i = 0; i < count; i++) writeColor(arena, colors + i * colorSize, pixels[i]);
  const type = "ArgandImageView", image = arena.value(type), instance = "ArgandSpatialMeshInstance";
  arena.setPointer(field(arena, image, type, "pixels"), colors);
  const { columns, rows } = size;
  writeSize(arena, field(arena, image, type, "size"), { columns, rows });
  writeUInt(arena, image, type, "stride", uint32(stride === 0 ? columns : stride));
  writeUInt(arena, image, type, "count", BigInt(count));
  if (filter !== "nearest" && filter !== "bilinear") throw failure(1);
  const sampling = field(arena, entry, instance, "sampling");
  writeUInt(arena, sampling, "ArgandImageSampling", "filter", filter === "nearest" ? 0n : 1n);
  writeUInt(arena, sampling, "ArgandImageSampling", "horizontal", uint32(horizontal));
  writeUInt(arena, sampling, "ArgandImageSampling", "vertical", uint32(vertical));
  arena.setPointer(field(arena, entry, instance, "texture"), image);
}

function rasterOptions(arena: RawArena, options: SpatialRasterOptions, failure: Failure, host?: MeshHost): number {
  const type = "ArgandSpatialRasterOptions", input = arena.value(type);
  const { projection, camera, samples, background, sampleLimit = 0, triangleLimit = 0 } = options;
  for (const [kind, items] of [["lines", options.lines], ["points", options.points]] as const) {
    if (!items?.length) continue;
    arena.setPointer(field(arena, input, type, kind), geometryArray(arena, kind, items, failure));
    writeUInt(arena, input, type, kind === "lines" ? "line_count" : "point_count", BigInt(items.length));
  }
  if (options.light) writeLight(arena, field(arena, input, type, "light"), options.light);
  writeUInt(arena, input, type, "layers", uint32(options.layers ?? 0));
  if (options.composite) {
    if (!host) throw failure(7);
    arena.setPointer(field(arena, input, type, "composite"), arena.pointer(host.composite(arena, options.composite)));
  }
  writeProjection(arena, field(arena, input, type, "projection"), projection, failure);
  if (camera !== undefined) arena.setPointer(field(arena, input, type, "camera"), arena.pointer(cameraPointer(arena, camera)));
  writeSize(arena, field(arena, input, type, "samples"), samples);
  writeColor(arena, field(arena, input, type, "background"), background);
  writeUInt(arena, input, type, "sample_limit", uint32(sampleLimit));
  writeUInt(arena, input, type, "triangle_limit", uint32(triangleLimit));
  return pointer(arena, input);
}

function sampleOutput(arena: RawArena, address: number): SpatialRasterSample {
  const type = "ArgandSpatialRasterSample";
  return { color: readColor(arena, field(arena, address, type, "color")),
    owner: readUInt(arena, address, type, "owner"), covered: readUInt(arena, address, type, "covered") !== 0n,
    objectId: readUInt(arena, address, type, "object_id"), primitiveId: readUInt(arena, address, type, "primitive_id"),
    depth: readDouble(arena, address, type, "depth"), uv: readUV(arena, field(arena, address, type, "uv")) };
}

export function spatialMeshBindings(raw: RawAPI, failure: Failure, createFrame: FrameFactory, host: MeshHost) {
  const meshes = new WeakMap<SpatialMesh, NativeOwner>();
  const rasters = new WeakMap<SpatialRaster, NativeOwner>();
  const resolve = <T extends object>(map: WeakMap<T, NativeOwner>, value: T): number => {
    const owner = map.get(value);
    if (!owner) throw failure(1);
    return owner.active();
  };
  function createMesh(name: string, input: (arena: RawArena) => number | number[]): SpatialMesh {
    return raw.withArena(arena => {
      const out = arena.value("pointer");
      const args = input(arena);
      arena.result(name, pointer(arena, 0), ...(Array.isArray(args) ? args : [args]), pointer(arena, out));
      const owner = nativeOwner(raw, arena.pointer(out), "argand_spatial_mesh_destroy", failure);
      const mesh = Object.freeze<SpatialMesh>({
        data() {
          return raw.withArena(arena => {
            const out = arena.value(dataType);
            arena.result("argand_spatial_mesh_data", pointer(arena, owner.active()), pointer(arena, out));
            return meshOutput(arena, out);
          });
        },
        close: owner.close,
      });
      meshes.set(mesh, owner);
      return mesh;
    });
  }
  function ownRaster(address: number): SpatialRaster {
    const owner = nativeOwner(raw, address, "argand_spatial_raster_destroy", failure);
    const size = (name: string) => raw.withArena(arena => readSize(arena, arena.call(name, pointer(arena, owner.active()))));
    const raster = Object.freeze<SpatialRaster>({
      get size() { return size("argand_spatial_raster_size"); },
      get cellSize() { return size("argand_spatial_raster_cell_size"); },
      sample(position) {
        return raw.withArena(arena => {
          const at = cellSlot(arena, position), out = arena.value("ArgandSpatialRasterSample");
          arena.result("argand_spatial_raster_sample", pointer(arena, owner.active()), at, pointer(arena, out));
          return sampleOutput(arena, out);
        });
      },
      cellHit(cell) {
        return raw.withArena(arena => {
          const type = "ArgandSpatialCellHit", at = cellSlot(arena, cell), out = arena.value(type), found = arena.value("_Bool");
          arena.result("argand_spatial_raster_cell_hit", pointer(arena, owner.active()), at, pointer(arena, found), pointer(arena, out));
          if (arena.unsigned(found, arena.api.size("_Bool")) === 0n) return undefined;
          return { samplePosition: readCellPoint(arena, field(arena, out, type, "sample_position")),
            sample: sampleOutput(arena, field(arena, out, type, "sample")) };
        });
      },
      frame(mode) {
        return raw.withArena(arena => {
          const out = arena.value("pointer");
          if (typeof mode === "string") {
            arena.result("argand_spatial_raster_frame", pointer(arena, owner.active()), samplingSlot(arena, mode, failure),
              pointer(arena, 0), pointer(arena, out));
          } else {
            const settings = arena.value("ArgandSampleOptions");
            writeSampleOptions(arena, settings, mode, failure);
            arena.result("argand_spatial_raster_frame_with", pointer(arena, owner.active()), settings, pointer(arena, 0),
              pointer(arena, out));
          }
          return createFrame(arena.pointer(out));
        });
      },
      close: owner.close,
    });
    rasters.set(raster, owner);
    return raster;
  }
  const methods: SpatialMeshes = {
    createMesh: data => createMesh("argand_spatial_mesh_create", arena => meshInput(arena, data, failure)),
    decodeOBJ: (source, options) => options === undefined
      ? createMesh("argand_spatial_mesh_decode_obj", arena => arena.byteView(source))
      : createMesh("argand_spatial_mesh_decode_obj_with", arena => {
        const settings = arena.value("ArgandSpatialObjOptions");
        writeUInt(arena, settings, "ArgandSpatialObjOptions", "strict_polygons", options.strictPolygons ? 1n : 0n);
        writeUInt(arena, settings, "ArgandSpatialObjOptions", "max_number_bytes", BigInt(options.maxNumberBytes ?? 0));
        writeUInt(arena, settings, "ArgandSpatialObjOptions", "max_face_vertices", BigInt(options.maxFaceVertices ?? 0));
        // Two arguments precede the output: the source and the options.
        return [arena.byteView(source), pointer(arena, settings)];
      }),
    rasterize(options, instances) {
      const failures: CallbackFailure[] = [];
      const shade = options.shade ? spatialShade(raw, options.shade, failure => failures.push(failure)) : undefined;
      try {
        return raster(options, instances, shade);
      } catch (cause) {
        if (failures.length) throw host.callError(cause instanceof Error ? cause : null, failures);
        throw cause;
      } finally {
        shade?.close();
      }
    },
  };
  function raster(options: SpatialRasterOptions, instances: readonly SpatialMeshInstance[],
    shade: ReturnType<typeof spatialShade> | undefined): SpatialRaster {
      return raw.withArena(arena => {
        const type = "ArgandSpatialMeshInstance", stride = arena.api.size(type), count = checkedCount(instances.length, stride, failure);
        const input = rasterOptions(arena, options, failure, host), entries = count ? arena.allocate(count * stride) : 0;
        if (shade) {
          const native = arena.pointer(input);
          arena.setPointer(field(arena, native, "ArgandSpatialRasterOptions", "shade"), shade.function("ArgandSpatialRasterOptions.shade"));
          arena.setPointer(field(arena, native, "ArgandSpatialRasterOptions", "shade_user"), shade.context);
        }
        const sources: SpatialMesh[] = [];
        for (let i = 0; i < count; i++) {
          const address = entries + i * stride;
          const { mesh, transform, objectId, owner, tint, texture } = instances[i];
          sources.push(mesh);
          if (transform !== undefined) arena.setPointer(field(arena, address, type, "transform"),
            arena.pointer(transformPointer(arena, transform, failure)));
          writeUInt(arena, address, type, "object_id", uint64(objectId));
          writeUInt(arena, address, type, "owner", uint64(owner));
          writeColor(arena, field(arena, address, type, "tint"), tint);
          if (texture !== undefined) writeTexture(arena, address, texture, failure);
        }
        // All caller fields have been read. Resolve the live owners before C reads any handles.
        for (let i = 0; i < count; i++) {
          arena.setPointer(field(arena, entries + i * stride, type, "mesh"), resolve(meshes, sources[i]));
        }
        const out = arena.value("pointer");
        arena.result("argand_spatial_rasterize", pointer(arena, 0), input, pointer(arena, entries), sizeSlot(arena, count), pointer(arena, out));
        return ownRaster(arena.pointer(out));
      });
  }
  return {
    methods,
    /** Keep a mesh's native object alive while a mount borrows it. */
    retainMesh(mesh: SpatialMesh): { address: number; release(): void } {
      const owner = meshes.get(mesh);
      if (!owner) throw failure(1);
      const release = owner.retain();
      return { address: owner.active(), release };
    },
    paint(raster: SpatialRaster, context: number, origin: Point, mode: SpatialCellSampling, borrow: () => void) {
      raw.withArena(arena => {
        const at = cellSlot(arena, origin);
        if (typeof mode === "string") {
          const settings = samplingSlot(arena, mode, failure);
          borrow();
          arena.result("argand_spatial_raster_paint", pointer(arena, resolve(rasters, raster)), pointer(arena, context), at, settings);
        } else {
          const settings = arena.value("ArgandSampleOptions");
          writeSampleOptions(arena, settings, mode, failure);
          borrow();
          arena.result("argand_spatial_raster_paint_with", pointer(arena, resolve(rasters, raster)), pointer(arena, context), at,
            settings);
        }
      });
    },
  };
}
