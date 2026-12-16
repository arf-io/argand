import type { Color, OffscreenFrame, Point, SampledCell, Size, Vec3 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { nativeField, nativeSize, packedColor, pointerSlot, readCellStyle, samplingModes, setNativeField, toU32,
  writeNativeSize } from "./native.js";
import { field, writeVector } from "./spatial.js";

/* Layered sample rasters (<argand/layer_raster.h>): the drawing path of
 * the surface, flow and hull studies. */

type Sampling = typeof samplingModes[number];

export interface LayerTag {
  /** Zero draws but never owns a cell. Owners compete by priority, then depth. */
  readonly owner?: number;
  readonly role?: "fill" | "detail" | "blade";
  readonly priority?: number;
  readonly sampling?: Sampling;
}

export interface LayerFragment {
  readonly sample: Point;
  /** View distance; nearer is smaller. */
  readonly depth: number;
  readonly color: Color;
  readonly alpha: number;
  readonly tag?: LayerTag;
}

export interface LayerInk {
  readonly color: Color;
  readonly alpha: number;
  readonly tag?: LayerTag;
}

/** A pinhole or orthographic view onto the sample grid. */
export interface LayerCamera {
  readonly position: Vec3;
  readonly right: Vec3;
  readonly up: Vec3;
  readonly forward: Vec3;
  /** Sample coordinates of the view axis. */
  readonly center: { readonly x: number; readonly y: number };
  readonly focal?: number;
  readonly scale?: number;
  readonly nearPlane?: number;
  readonly farPlane?: number;
  readonly orthographic?: boolean;
}

export interface LayerRasterOptions {
  readonly cells: Size;
  readonly layers?: number;
  readonly keptLayers?: number;
  readonly depthScale?: number;
  readonly mergeDepth?: number;
  readonly sampling?: Sampling;
}

export interface LayerRaster {
  /** Two by four samples per cell. */
  readonly samples: Size;
  clear(background: Color): void;
  background(sample: Point, color: Color): void;
  fragment(fragment: LayerFragment): void;
  /** The nearest stored fragment at a sample, quantized by depthScale. */
  nearest(sample: Point): { readonly depth: number; readonly tag: Required<LayerTag> } | undefined;
  triangle(camera: LayerCamera, points: readonly [Vec3, Vec3, Vec3], ink: LayerInk): void;
  line(camera: LayerCamera, first: Vec3, last: Vec3, ink: LayerInk): void;
  /** A disc of world radius size. */
  point(camera: LayerCamera, point: Vec3, size: number, ink: LayerInk): void;
  cell(at: Point): SampledCell;
  /** Resolve the grid into a new owned frame. */
  frame(): OffscreenFrame;
  close(): void;
}

export interface LayerRasters {
  createLayerRaster(options: LayerRasterOptions): LayerRaster;
}

type Failure = (code: number) => Error;
const roles = ["fill", "detail", "blade"] as const;

function writeTag(arena: RawArena, address: number, tag: LayerTag | undefined, failure: Failure): void {
  const type = "ArgandLayerTag", role = roles.indexOf(tag?.role ?? "fill"), sampling = samplingModes.indexOf(tag?.sampling ?? "cell");
  if (role < 0 || sampling < 0) throw failure(1);
  setNativeField(arena, address, type, "owner", toU32(tag?.owner ?? 0));
  setNativeField(arena, address, type, "role", role);
  setNativeField(arena, address, type, "priority", toU32(tag?.priority ?? 0));
  setNativeField(arena, address, type, "sampling", sampling);
}

function point(arena: RawArena, at: Point): number {
  const out = arena.value("ArgandCellPoint");
  setNativeField(arena, out, "ArgandCellPoint", "x", BigInt.asUintN(32, BigInt(at.x)));
  setNativeField(arena, out, "ArgandCellPoint", "y", BigInt.asUintN(32, BigInt(at.y)));
  return out;
}

function rgba(arena: RawArena, color: Color): number {
  const out = arena.value("ArgandRgba");
  arena.setUnsigned(out, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
  return out;
}

function vector(arena: RawArena, value: Vec3): number {
  const out = arena.value("ArgandVec3");
  writeVector(arena, out, value);
  return out;
}

function camera(arena: RawArena, view: LayerCamera): number {
  const type = "ArgandLayerCamera", out = arena.value(type);
  for (const key of ["position", "right", "up", "forward"] as const) writeVector(arena, field(arena, out, type, key), view[key]);
  const center = field(arena, out, type, "center");
  arena.setFloat64(center, view.center.x);
  arena.setFloat64(center + 8, view.center.y);
  arena.setFloat64(field(arena, out, type, "focal"), view.focal ?? 0);
  arena.setFloat64(field(arena, out, type, "scale"), view.scale ?? 0);
  arena.setFloat64(field(arena, out, type, "near_plane"), view.nearPlane ?? 0);
  arena.setFloat64(field(arena, out, type, "far_plane"), view.farPlane ?? 0);
  setNativeField(arena, out, type, "orthographic", view.orthographic ? 1 : 0);
  return pointerSlot(arena, out);
}

function ink(arena: RawArena, value: LayerInk, failure: Failure): number {
  const type = "ArgandLayerInk", out = arena.value(type);
  setNativeField(arena, out, type, "color", packedColor(value.color));
  arena.setFloat64(field(arena, out, type, "alpha"), value.alpha);
  writeTag(arena, field(arena, out, type, "tag"), value.tag, failure);
  return out;
}

export function layerRasterBindings(raw: RawAPI, failure: Failure, createFrame: (handle: number) => OffscreenFrame): LayerRasters {
  return Object.freeze({
    createLayerRaster(options: LayerRasterOptions): LayerRaster {
      if (!raw.signature("argand_layer_raster_create")) throw failure(7);
      let handle = raw.withArena(arena => {
        const type = "ArgandLayerRasterOptions", settings = arena.value(type), out = arena.value("pointer");
        writeNativeSize(arena, field(arena, settings, type, "cells"), options.cells);
        setNativeField(arena, settings, type, "layers", toU32(options.layers ?? 0));
        setNativeField(arena, settings, type, "kept_layers", toU32(options.keptLayers ?? 0));
        arena.setFloat64(field(arena, settings, type, "depth_scale"), options.depthScale ?? 0);
        setNativeField(arena, settings, type, "merge_depth", toU32(options.mergeDepth ?? 0));
        const sampling = samplingModes.indexOf(options.sampling ?? "cell");
        if (sampling < 0) throw failure(1);
        setNativeField(arena, settings, type, "sampling", sampling);
        arena.result("argand_layer_raster_create", pointerSlot(arena, 0), pointerSlot(arena, settings), pointerSlot(arena, out));
        return arena.pointer(out);
      });
      const use = <T>(call: (arena: RawArena, raster: number) => T): T => raw.withArena(arena => {
        if (!handle) throw failure(5);
        return call(arena, pointerSlot(arena, handle));
      });
      return Object.freeze<LayerRaster>({
        get samples() { return use((arena, raster) => nativeSize(arena, arena.call("argand_layer_raster_samples", raster))); },
        clear: background => use((arena, raster) => arena.result("argand_layer_raster_clear", raster, rgba(arena, background))),
        background: (sample, color) => use((arena, raster) =>
          arena.result("argand_layer_raster_background", raster, point(arena, sample), rgba(arena, color))),
        fragment: value => use((arena, raster) => {
          const type = "ArgandLayerFragment", out = arena.value(type);
          const at = point(arena, value.sample);
          arena.write(field(arena, out, type, "sample"), arena.read(at, arena.api.size("ArgandCellPoint")));
          arena.setFloat64(field(arena, out, type, "depth"), value.depth);
          setNativeField(arena, out, type, "color", packedColor(value.color));
          arena.setFloat64(field(arena, out, type, "alpha"), value.alpha);
          writeTag(arena, field(arena, out, type, "tag"), value.tag, failure);
          arena.result("argand_layer_raster_fragment", raster, pointerSlot(arena, out));
        }),
        nearest: sample => use((arena, raster) => {
          const found = arena.value("_Bool"), depth = arena.value("double"), tag = arena.value("ArgandLayerTag");
          arena.result("argand_layer_raster_nearest", raster, point(arena, sample), pointerSlot(arena, found), pointerSlot(arena, depth),
            pointerSlot(arena, tag));
          if (arena.unsigned(found, arena.api.size("_Bool")) === 0n) return undefined;
          return { depth: arena.float64(depth), tag: { owner: nativeField(arena, tag, "ArgandLayerTag", "owner"),
            role: roles[nativeField(arena, tag, "ArgandLayerTag", "role")], priority: nativeField(arena, tag, "ArgandLayerTag", "priority"),
            sampling: samplingModes[nativeField(arena, tag, "ArgandLayerTag", "sampling")] } };
        }),
        triangle: (view, points, value) => use((arena, raster) => {
          const corners = arena.allocate(arena.api.size("ArgandVec3") * 3);
          points.forEach((corner, index) => writeVector(arena, corners + index * arena.api.size("ArgandVec3"), corner));
          arena.result("argand_layer_raster_triangle", raster, camera(arena, view), pointerSlot(arena, corners), ink(arena, value, failure));
        }),
        line: (view, first, last, value) => use((arena, raster) =>
          arena.result("argand_layer_raster_line", raster, camera(arena, view), vector(arena, first), vector(arena, last),
            ink(arena, value, failure))),
        point: (view, at, size, value) => use((arena, raster) => {
          const radius = arena.value("double");
          arena.setFloat64(radius, size);
          arena.result("argand_layer_raster_point", raster, camera(arena, view), vector(arena, at), radius, ink(arena, value, failure));
        }),
        cell: at => use((arena, raster) => {
          const type = "ArgandSampledCell", out = arena.value(type);
          arena.result("argand_layer_raster_cell", raster, point(arena, at), pointerSlot(arena, out));
          const glyph = arena.read(field(arena, out, type, "glyph"), nativeField(arena, out, type, "glyph_size"));
          return { glyph: new TextDecoder().decode(glyph), style: readCellStyle(arena, field(arena, out, type, "style")),
            owner: arena.unsigned(field(arena, out, type, "owner"), 8) };
        }),
        frame: () => use((arena, raster) => {
          const out = arena.value("pointer");
          arena.result("argand_layer_raster_frame", raster, pointerSlot(arena, 0), pointerSlot(arena, out));
          return createFrame(arena.pointer(out));
        }),
        close() {
          if (!handle) return;
          const native = handle;
          handle = 0;
          raw.withArena(arena => arena.call("argand_layer_raster_destroy", pointerSlot(arena, native)));
        },
      });
    },
  });
}

