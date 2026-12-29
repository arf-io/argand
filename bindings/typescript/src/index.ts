import { RawAPI, type RawArena, type RawCallback, type RawCallbackFrame, type RawCallbacks, type RawExports } from "./raw.js";
import { mapFrameColors, postProcessCallbacks, type FrameColorMap, type LentFrame } from "./hooks.js";
export type { FrameColor, FrameColorMap, LentFrame } from "./hooks.js";
import { cellShade, guarded, paintHookRecord, Registration, surfaceTapRecord, type CellShade, type HookHost, type HookPhase, type PaintHook,
  type SurfaceTap } from "./hooks.js";
export type { PaintBlendCell, PaintBlendResult, PaintCell, PaintCellChange, PaintFillCell, PaintFillChange,
  CellShade, PaintHook, ShadeCell, ShadeSample, SurfaceTap, SurfaceTapBlend, SurfaceTapFill, SurfaceTapGlyph } from "./hooks.js";
import { mixRoundings, type MixRounding, type MixRules, type MixScope } from "./charts.js";
import { averageCode, cellRuleCode, writeMixRules, digitsCellFaceRecord, digitsInkRecord, lineRuleCode, plotInkRecord,
  plotTurnRecord, writeGround, type CellRule, type DigitsCellFace, type DigitsInk, type LineRule, type PlotGround,
  type PlotInk, type SampleAverage } from "./charts.js";
export type { CellRule, DigitsCellFace, DigitsInk, DigitsSegment, Flatten, LineRule, MixRounding, MixRules, PlotGround,
  PlotInk, PlotInkAt, SampleAverage } from "./charts.js";
import { createScene, type Scene, type SceneOptions } from "./scene.js";
export type { Scene, SceneArg, SceneArgs, SceneCallback, SceneContext, SceneFeedOptions, SceneFeeds, SceneField,
  SceneFieldType, SceneDispatchPolicy, SceneInput, ScenePressedKey, SceneNativeScope, SceneOp, SceneOptions, PackLimits } from "./scene.js";
import { createSceneProject, type SceneProject } from "./scene_project.js";
export type { SceneProject, SceneProjectEvent } from "./scene_project.js";
export type { ModelPicture, ShaderFrame, ShaderPainter } from "./painter.js";
import { rowSourceBindings, rowSourceHandle, type RowSource, type RowSources } from "./rows.js";
export type { RowCell, RowSource, RowSourceOptions, RowSources } from "./rows.js";
import { laneMarkPlace, lanesEvent, lanesOptions, lanesState, lanesView, type LanesEvent, type LanesOptions, type LanesState,
  type LanesView } from "./lanes.js";
export { LanesIntent } from "./lanes.js";
export type { Lane, LaneMark, LanesEvent, LanesOptions, LanesState, LanesStyle, LanesView } from "./lanes.js";
import { diffBindings, diffEvent, diffState, diffViewOptions, readDiffLines, readDiffSections, readDiffShown, type Diffs, type DiffEvent,
  type DiffLine, type DiffSection, type DiffShown, type DiffState, type DiffViewOptions } from "./diff.js";
export { DiffIntent } from "./diff.js";
export type { Diff, DiffEvent, DiffInfo, DiffLine, DiffOptions, Diffs, DiffSection, DiffShown, DiffState, DiffStyle,
  DiffViewOptions } from "./diff.js";
import { readTerminalShown, terminalBindings, terminalEvent, terminalLineSlot, terminalRange, terminalViewOptions, type TerminalEvent,
  type TerminalRange, type Terminals, type TerminalShown, type TerminalViewOptions } from "./terminal.js";
export { TerminalIntent } from "./terminal.js";
export type { Terminal, TerminalColorScheme, TerminalEvent, TerminalInfo, TerminalLine, TerminalOptions, TerminalRange, Terminals,
  TerminalShown, TerminalViewOptions } from "./terminal.js";
import { cellLayerBindings, type CellLayers } from "./cell_layer.js";
export type { CellCompositeOptions, CellLayer, CellLayers, LayerCell } from "./cell_layer.js";
import { cameraPoses, deterministicMath, mathPointer, type CameraPoses, type DeterministicMath,
  type MathSource } from "./math.js";
export type { CameraPose, CameraPoses, DeterministicMath, FlightPlan, FlightStep, MathSource } from "./math.js";
import { twinkleBindings, writeCellStars, type CellStars, type Twinkles } from "./twinkle.js";
export type { CellStar, CellStars, Twinkle, TwinkleLevel, TwinkleShape, Twinkles } from "./twinkle.js";
import { backdropBindings, writeBackdropOptions, type BackdropOptions, type Backdrops } from "./backdrop.js";
export type { BackdropLayer, BackdropOptions, BackdropView, Backdrops, CellStarsLayer, StarDrift, StarLayer,
  StarStyle } from "./backdrop.js";
import { assetBindings, cellArtOptions, type Assets, type CellArt, type CellArtOptions } from "./assets.js";
import { copyFrame, pictureBindings, pictureHandle, picturePaint, pictureView, readPicture, setTreeCellPixels, treeCellPixels, type Picture,
  type PicturePaint, type PicturePlace, type Pictures, type PictureViewOptions } from "./pictures.js";
export { PictureError } from "./pictures.js";
export type { Picture, PictureDraw, PictureFit, PictureFormat, PictureInfo, PictureLimits, PictureLook, PicturePaint, PicturePlace, PicturePlay,
  PictureReport, Pictures, PictureViewOptions } from "./pictures.js";
import { cellGlyphs, cellSamples, compositePointer, fitCellFor, gradientFill, gradientText, setTreeTerminalColors, treeTerminalColors,
  writeColorInterpolation, writeGradient, writePalette, type CellFitOptions, type CompositeMethod, type GradientFill,
  type GradientText, type TerminalColors } from "./gradients.js";
export { colorDepths, compositeMethods, gradientShapes, gradientTargets } from "./gradients.js";
export type { CellFitOptions, ColorDepth, CompositeMethod, GradientFill, GradientShape, GradientTarget, GradientText,
  TerminalColors } from "./gradients.js";
import { blendedCells, glassPanelPointer, glassPointer, type BlendedCell, type Glass } from "./glass.js";
export type { BlendedCell, Glass } from "./glass.js";
export type { AnsiArtOptions, ArtCell, Assets, CellArt, CellArtOptions, NamedPalette } from "./assets.js";
import { colorMapHandle, glyphStyles, paletteBindings, type ColorMap, type GlyphStyle, type Palettes } from "./palettes.js";
export { glyphStyles, pageRoles } from "./palettes.js";
export type { ColorMap, GlyphStyle, PagePalette, PageRole, Palettes } from "./palettes.js";
import { colorPickerBindings, colorPickerOptions, type ColorPickerOptions, type ColorPickers } from "./color_picker.js";
export { ColorPickerIntent, colorPickerWords } from "./color_picker.js";
export type { ColorChannel, ColorPickerChange, ColorPickerEvent, ColorPickerForm, ColorPickerOptions, ColorPickerPart,
  ColorPickers, ColorPickerWord, ColorsApartOptions, PaletteSet } from "./color_picker.js";
import { spatialGraphs, type SpatialGraphs } from "./graph3d.js";
export type { SpatialGraphEdge, SpatialGraphLayout, SpatialGraphLayoutOptions, SpatialGraphNode, SpatialGraphPlacement,
  SpatialGraphs } from "./graph3d.js";
import { layerRasterBindings, type LayerRasters } from "./layer_raster.js";
export type { LayerCamera, LayerFragment, LayerInk, LayerRaster, LayerRasterOptions, LayerRasters, LayerTag } from "./layer_raster.js";
import { depositBindings, type DepositStores } from "./deposits.js";
export type { Deposit, DepositRules, Deposits, DepositShape, DepositsOptions, DepositStores, DepositTile,
  StoredDeposit } from "./deposits.js";
import { writeRecord, type SimulationViewOptions } from "./simulation_view.js";
export type { SimCamera, SimTriangle, SimulationOptions, SimulationViewOptions } from "./simulation_view.js";
import { readInputEffect, writeModalOptions, writePromptLook, type InputEffect, type ModalEditorOptions,
  type PromptLook } from "./prompt.js";
export type { CaretChange, CaretOptions, CaretShape, CaretState, InputEffect, InputEffectOptions, ModalBinding,
  ModalEditorOptions, ModalMode, PromptLabel, PromptLook } from "./prompt.js";
import type { HostEvent } from "./native.js";
export type { HostEvent } from "./native.js";
export { CopyStatus, type ClipboardKey } from "./clipboard.js";
import { fingerCells, focusedStop, focusMark, focusOptions, focusRevealer, keyHints, keyHintStop, setFingerSize, setFocusOptions, stopAt,
  stopSlot, tabSlot, takePressedKey, type FocusedStop, type FocusMark, type FocusOptions, type FocusRevealer, type FocusStop,
  type KeyHint, type PressedKey, type PressedStop, type TabUse } from "./focus.js";
export { fingerPixels, FocusMark, revealAfter, revealBefore, StopKind, TabUse, type FocusedStop, type FocusOptions, type FocusReveal,
  type FocusRevealer, type FocusStop, type KeyHint, type PressedKey, type PressedStop } from "./focus.js";
import { readTree, type Reading, type ReadingOptions } from "./reading.js";
export { readingStates, roles, type Reading, type ReadingItem, type ReadingOptions, type ReadingState,
  type Role } from "./reading.js";
export { KeysDown, type HeldKey, type KeyHold } from "./keys_down.js";
export { Fingers, type FingersEvent, type FingersOptions, type FingersReport, type FingerWheel, type PressYield } from "./fingers.js";
export { PointerDevice, type PointerDeviceInput } from "./native.js";
export type { BorderGlyphs, BorderGlyphSet, BorderStyle, ControlMarks, Glyph, GlyphPattern, GlyphRamp,
  GlyphRampKind } from "./skin.js";
import { borderGlyphs, defaultControlMarks, glyph as checkedGlyph, glyphPattern, glyphRamp, readGlyph, readPattern,
  readRamp, writeBorder, writeGlyph, writeMarks, writePattern, writeRamp, type BorderGlyphs, type BorderGlyphSet,
  type BorderStyle, type ControlMarks, type Glyph, type GlyphPattern, type GlyphRamp, type GlyphRampKind } from "./skin.js";
import { writeTint } from "./native.js";
import { nonzero, readPointerDevice, writeEvent, type PointerDeviceInput } from "./native.js";
import { Fingers, fingerWheelValue, readFingerWheel, type FingersOptions, type FingerWheel, type PressYield } from "./fingers.js";
import { clipboardKey, clipboardSequence, readLinks, readText, readTruth, type ClipboardKey, type CopyStatus } from "./clipboard.js";
import { keyHoldValue, noKeysDown, readKeyHold, readKeysDown, type KeyHold, type KeysDown } from "./keys_down.js";
import { boolSlot, cellPointSlot, colorAt, copyNativeValue, enumSlot, floatSlot, nativeBounds, nativeCellPoint, nativeField, nativeSize, packedColor, paintColorSlot, pointerSlot, readCellStyle, readPaintColor, readRGBA, rgbaSlot, setNativeField, setRealField, setTextField, sizeSlot, timeSlot, toI32, toI64, toU32, toU64, valueArray, writeCellPoint, writeCellStyle, writeNativeBounds, writeNativeSize, writePaintColor } from "./native.js";
import { spatialGeometry, type SpatialGeometry } from "./spatial.js";
import { geometryArray, spatialMeshBindings, spatialShade, writeLight, writeSampleOptions as writeSpatialSampleOptions,
  type SpatialCellSampling, type SpatialCellHit, type SpatialLight, type SpatialLines, type SpatialMesh, type SpatialMeshes,
  type SpatialPoints, type SpatialRaster, type SpatialSampling, type SpatialShade, type SpatialTexture } from "./spatial_mesh.js";
import { flowSimulation, type FlowSimulation } from "./simulation_flow.js";
import { surfaceTransportSimulation, type SurfaceTransportSimulation } from "./simulation_transport.js";
import { bodySimulation, type BodySimulation } from "./simulation_body.js";

export { RawAPI, type RawArena, type RawArgument, type RawCallback, type RawCallbackFrame,
  type RawCallbacks, type RawField, type RawSignature } from "./raw.js";
export type { SpatialCamera, SpatialClippedSegment, SpatialClipVertex, SpatialGeometry, SpatialHit, SpatialPath,
  SpatialPathOptions, SpatialPathSample, SpatialPickTriangle, SpatialProjected, SpatialProjection, SpatialScreen,
  SpatialTransform, SpatialTransformOptions, SpatialTriangle, SpatialContact, SpatialSurfaceMotion, SpatialSurfaceSample,
  SpatialSweepTriangle } from "./spatial.js";
export type { Flow, FlowInput, FlowPort, FlowSample, FlowStage, SprayBatch, SprayOptions, SpraySample } from "./simulation_flow.js";
export type { TransportBudget, TransportCell, TransportCellOptions, TransportEdge, TransportOptions,
  TransportStep } from "./simulation_transport.js";
export type { AngularPair, AngularStore, BodyLoad, Buoyancy, DragResult, FloatingBody, Hull, HullGeometry,
  HullImmersion, HullTriangle, LinearPair, LinearStore, WaterPlane, WaterTriangle } from "./simulation_body.js";
export type { SpatialCellHit, SpatialCellSampling, SpatialFace, SpatialFragment, SpatialLight, SpatialLines, SpatialMesh,
  SpatialMeshData, SpatialMeshInstance, SpatialMeshes, SpatialObjOptions, SpatialPoints, SpatialRaster, SpatialRasterOptions,
  SpatialRasterSample, SpatialSampling, SpatialShade, SpatialTexture, SpatialVertex } from "./spatial_mesh.js";
import { cameraPointer, transformPointer, writeProjection, type SpatialCamera, type SpatialProjection,
  type SpatialTransform } from "./spatial.js";

type NativeWasm = WebAssembly.Exports & RawExports & {
  memory: WebAssembly.Memory;
  _initialize(): void;
  argand_wasm_abi_version(): number;
  argand_wasm_result_name(code: number): number;
  argand_wasm_allocate(count: number): number;
  argand_wasm_release(address: number): void;
  argand_wasm_tween_sample?: (from: number, to: number, duration: bigint, delay: bigint,
    easing: number, repeat: number, elapsed: bigint, out: number) => number;
  argand_wasm_text_create(data: number, count: number, out: number): number;
  argand_wasm_text_destroy(handle: number): void;
  argand_wasm_text_value(handle: number, out: number): void;
  argand_wasm_text_count(handle: number): number;
  argand_wasm_text_cluster(handle: number, index: number, out: number): number;
  argand_wasm_text_replace(handle: number, begin: number, end: number, data: number, count: number): number;
  argand_wasm_tree_create(out: number): number;
  argand_wasm_tree_destroy(tree: number): void;
  argand_wasm_tree_mount_box(tree: number, slot: number, generation: number, flags: number,
    kind: number, gap: number, out: number): number;
  argand_wasm_tree_mount_component(tree: number, slot: number, generation: number,
    flags: number, handle: number, out: number): number;
  argand_wasm_tree_mount_panel_content?: (tree: number, slot: number, generation: number,
    flags: number, handle: number, columns: number, rows: number, hasUpdate: number, hasEvent: number,
    out: number) => number;
  argand_wasm_tree_mount_label(tree: number, slot: number, generation: number, flags: number,
    data: number, count: number, foreground: number, background: number, out: number): number;
  argand_wasm_tree_set_label(tree: number, slot: number, generation: number, data: number, count: number,
    foreground: number, background: number): number;
  argand_wasm_tree_mount_graph?: (tree: number, slot: number, generation: number, flags: number,
    graph: number, out: number) => number;
  argand_wasm_tree_set_graph?: (tree: number, slot: number, generation: number, graph: number) => number;
  argand_wasm_vector_cross?: (ax: number, ay: number, az: number, bx: number, by: number, bz: number,
    out: number) => number;
  argand_wasm_vector_normalize?: (x: number, y: number, z: number, out: number) => number;
  argand_wasm_water_sample?: (waves: number, count: number, x: number, z: number, seconds: number,
    out: number) => number;
  argand_wasm_tree_remove(tree: number, slot: number, generation: number): number;
  argand_wasm_tree_publish(tree: number, columns: number, rows: number): number;
  argand_wasm_tree_has_frame(tree: number): number;
  argand_wasm_tree_frame_size(tree: number, out: number): void;
  argand_wasm_tree_frame_cell(tree: number, x: number, y: number, out: number): number;
  argand_wasm_tree_tick(tree: number, now: bigint, motion: number): number;
  argand_wasm_tree_time(tree: number): bigint;
  argand_wasm_tree_next_update(tree: number, scheduled: number): bigint;
  argand_wasm_tree_set_focus(tree: number, slot: number, generation: number): number;
  argand_wasm_measure_count(context: number): number;
  argand_wasm_measure_child(context: number, index: number, minColumns: number, maxColumns: number,
    columnsBounded: number, minRows: number, maxRows: number, rowsBounded: number, out: number): number;
  argand_wasm_layout_count(context: number): number;
  argand_wasm_layout_size(context: number, index: number, out: number): number;
  argand_wasm_layout_place(context: number, index: number, x: number, y: number,
    columns: number, rows: number, depth: number): number;
  argand_wasm_update_reply(out: number, invalidate: number, scheduled: number, next: bigint): void;
  argand_wasm_paint_glyph(context: number, x: number, y: number, data: number, count: number,
    columns: number, foreground: number, background: number): number;
  argand_wasm_paint_fill(context: number, x: number, y: number, columns: number, rows: number, fill: number): number;
  argand_wasm_tree_dispatch(tree: number, input: number, text: number, count: number, reserved: number,
    reservedCount: number, traverse: number, clipboard: number, delivery: number): number;
  argand_wasm_event_key(input: number, out: number): void;
  argand_wasm_event_text(input: number, out: number): void;
  argand_wasm_event_local(context: number, out: number): number;
  argand_wasm_event_emit(context: number, kind: number, bytes: number, count: number): number;
  argand_wasm_event_consume(reply: number): void;
  argand_wasm_event_invalidate(reply: number, flags: number): void;
  argand_wasm_event_capture(reply: number, capture: number): void;
  argand_wasm_event_yield(reply: number, yields: number): void;
  argand_wasm_event_wake(reply: number, scheduled: number, next: bigint): void;
  argand_wasm_tree_focus(tree: number, out: number): void;
  argand_wasm_tree_capture(tree: number, pointer: bigint, out: number): void;
  argand_wasm_tree_intent(tree: number, out: number): number;
  argand_wasm_tree_pop_intent(tree: number): void;
  argand_wasm_scene_op_size(): number;
  argand_wasm_scene_op_trampoline(kind: number): number;
  argand_wasm_scene_project_prepare(): number;
};

const encoder = new TextEncoder();
const decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });

export class NativeError extends Error {
  constructor(public readonly code: number, public readonly nativeName: string | null) {
    super(`${nativeName ?? "unknown Argand result"} (${code})`);
    this.name = "NativeError";
  }
}

export type Utf8 = string | Uint8Array;

export const Easing = Object.freeze({
  linear: 0, easeIn: 1, easeOut: 2, easeInOut: 3, smooth: 4,
  smoother: 5, sine: 6, stepStart: 7, stepEnd: 8,
  cubicInOut: 9, bounceOut: 10, spring: 11,
} as const);
export const Repeat = Object.freeze({ once: 0, loop: 1, pingPong: 2 } as const);
export const AnimationPhase = Object.freeze({ delayed: 0, running: 1, finished: 2 } as const);

export interface Tween {
  readonly from: number;
  readonly to: number;
  readonly durationUs: bigint;
  readonly delayUs?: bigint;
  readonly easing?: typeof Easing[keyof typeof Easing];
  readonly repeat?: typeof Repeat[keyof typeof Repeat];
}

export interface AnimationSample {
  readonly value: number;
  readonly progress: number;
  readonly iteration: bigint;
  readonly phase: typeof AnimationPhase[keyof typeof AnimationPhase];
  readonly direction: 1 | -1;
}

export interface Keyframe {
  readonly atUs: bigint;
  readonly value: number;
  /** Easing for the segment starting at this key. */
  readonly easing?: typeof Easing[keyof typeof Easing];
}

export interface KeyframeTrack {
  readonly keys: readonly Keyframe[];
  readonly delayUs?: bigint;
  readonly repeat?: typeof Repeat[keyof typeof Repeat];
}

export const PlaybackState = Object.freeze({ playing: 0, paused: 1, cancelled: 2 } as const);

/** A snapshot that maps the caller's host time to local microseconds. */
export interface Playback {
  readonly state: typeof PlaybackState[keyof typeof PlaybackState];
  elapsed(nowUs: bigint): bigint;
  /** Transitions return a new snapshot. */
  pause(nowUs: bigint): Playback;
  resume(nowUs: bigint): Playback;
  seek(nowUs: bigint, elapsedUs: bigint): Playback;
  cancel(nowUs: bigint): Playback;
}

export const RetargetPolicy = Object.freeze({ keepVelocity: 0, resetVelocity: 1, settle: 2 } as const);

export interface SpringTuning {
  readonly responseUs: bigint;
  readonly positionTolerance: number;
  readonly velocityTolerance: number;
}

export interface SpringOptions {
  readonly tuning: SpringTuning;
  readonly value: number;
  readonly velocity?: number;
  readonly target: number;
  readonly startUs: bigint;
}

export interface SpringSample {
  readonly value: number;
  readonly velocity: number;
  readonly phase: AnimationSample["phase"];
}

/** A critically damped scalar segment. Retargeting returns a new segment. */
export interface Spring {
  sample(nowUs: bigint, reducedMotion?: boolean): SpringSample;
  retarget(nowUs: bigint, target: number, policy: typeof RetargetPolicy[keyof typeof RetargetPolicy]): Spring;
}

export interface Path {
  readonly points: readonly Point[];
  readonly closed?: boolean;
  readonly boundary?: typeof Repeat[keyof typeof Repeat];
}

export interface PathSample {
  readonly position: Point;
  readonly tangent: Point;
  readonly distance: number;
  readonly length: number;
}

/** Scale and rotate about the anchor, then translate by the offset. */
export interface PanelPose {
  readonly anchor: Point;
  readonly offset: Point;
  readonly scale: Point;
  readonly turns: number;
  readonly opacity: number;
}

export interface PanelTransition {
  readonly from: PanelPose;
  readonly to: PanelPose;
  readonly delayUs?: bigint;
  readonly durationUs: bigint;
  readonly easing?: typeof Easing[keyof typeof Easing];
}

export type SurfaceMask =
  | { readonly kind: "rectangle" | "ellipse" | "diamond"; readonly bounds: Bounds }
  | { readonly kind: "roundedRectangle"; readonly bounds: Bounds; readonly radius: number }
  | { readonly kind: "alpha"; readonly bounds: Bounds; readonly alpha: Uint8Array; readonly stride: number };

export interface PanelSample {
  readonly destination: Point;
  readonly source: Point;
  readonly viewportSize: Size;
  readonly regionSize: Size;
  readonly elapsedUs: bigint;
}

export interface PanelPixel {
  readonly source: Point;
  readonly opacity: number;
}

export interface PanelLayer {
  readonly source: Frame;
  readonly region: Bounds;
  readonly viewport: Bounds;
  readonly pose: PanelPose;
  readonly elapsedUs?: bigint;
  readonly mask?: SurfaceMask;
  readonly remap?: (sample: PanelSample) => PanelPixel;
}

export type SurfaceOwners = "clear" | "shared" | { readonly map: (owner: bigint) => bigint };

export interface SurfaceLayer {
  readonly source: Frame;
  readonly region: Bounds;
  readonly position: Point;
  readonly opacity?: number;
  readonly mask?: SurfaceMask;
  readonly owners?: SurfaceOwners;
  /** How the layer lies on what is beneath. Without it, source over in linear light, in which a character over another
   * replaces it. */
  readonly composite?: CompositeOptions;
}

export interface SurfacePanelLayer extends PanelLayer {
  readonly owners?: SurfaceOwners;
}

export interface TimelineClip {
  readonly channel: bigint;
  readonly spanUs: bigint;
  readonly delayUs?: bigint;
  readonly tween: Tween;
}

export interface TimelineOptions {
  readonly delayUs?: bigint;
  readonly repeat?: typeof Repeat[keyof typeof Repeat];
  readonly reverse?: boolean;
  readonly layout?: "sequence" | "parallel";
}

/** A nonnegative rational rate. Zero numerator and denominator select unit rate. */
export interface TrackRate {
  readonly numerator: number;
  readonly denominator: number;
}

export interface TrackEdit {
  readonly kind: "dwell" | "skip";
  readonly atUs: bigint;
  readonly lengthUs: bigint;
}

export interface TrackTime {
  readonly rate?: TrackRate;
  readonly edits?: readonly TrackEdit[];
  readonly quantumUs?: bigint;
}

export interface RandomTrack {
  readonly from: number;
  readonly to: number;
  readonly intervalUs: bigint;
  readonly seed?: bigint;
  readonly stream?: bigint;
  readonly smooth?: boolean;
}

export interface TrackSchedule {
  readonly staggerUs?: bigint;
  readonly jitterUs?: bigint;
  readonly durationVariationUs?: bigint;
  readonly batchSize?: bigint;
  readonly seed?: bigint;
}

export interface TrackSlot {
  readonly delayUs: bigint;
  readonly spanUs: bigint;
}

export type TimelineSource =
  | { readonly kind: "tween"; readonly tween: Tween }
  | { readonly kind: "keyframes"; readonly keyframes: KeyframeTrack }
  | { readonly kind: "random"; readonly random: RandomTrack };

export type TimelineNode =
  | { readonly kind: "clip"; readonly delayUs?: bigint; readonly channel: bigint; readonly spanUs: bigint;
      readonly timing?: TrackTime; readonly source: TimelineSource }
  | { readonly kind: "sequence" | "parallel"; readonly delayUs?: bigint; readonly children: readonly TimelineNode[] };

export interface TimelineSample {
  readonly value: number;
  readonly playheadUs: bigint;
  readonly sourceUs: bigint;
  readonly iteration: bigint;
  readonly phase: typeof AnimationPhase[keyof typeof AnimationPhase];
  readonly clipPhase: typeof AnimationPhase[keyof typeof AnimationPhase];
  readonly direction: 1 | -1;
}

export interface Timeline {
  readonly durationUs: bigint;
  readonly channelCount: number;
  channelAt(index: number): bigint;
  sample(channel: bigint, elapsedUs: bigint): TimelineSample;
  close(): void;
}

export interface Cluster {
  readonly id: bigint;
  readonly begin: number;
  readonly end: number;
}

export interface Text {
  readonly value: string;
  readonly count: number;
  cluster(index: number): Cluster;
  replace(begin: number, end: number, value: Utf8): void;
  close(): void;
}

export interface LineBreak {
  readonly offset: number;
  readonly mandatory: boolean;
}

export interface ScriptRun {
  readonly begin: number;
  readonly end: number;
  /** Four-letter ISO 15924 script code. */
  readonly script: string;
}

export type Direction = "auto" | "ltr" | "rtl";

/** The logical level of a scalar omitted from visual order by rule X9. */
export const BidiRemovedLevel = 255;

export interface BidiScalar {
  readonly begin: number;
  readonly end: number;
  readonly scalar: number;
  readonly level: number;
  readonly paragraphLevel: number;
  readonly paragraphSeparator: boolean;
}

export interface BidiVisual {
  readonly logicalIndex: number;
  readonly begin: number;
  readonly end: number;
  readonly displayScalar: number;
  readonly level: number;
}

/** An owned analysis with UTF-8 byte offsets into the original input. */
export interface Bidi {
  readonly count: number;
  scalar(index: number): BidiScalar;
  /** Reorder a half-open byte range within one paragraph on scalar boundaries. */
  reorderLine(begin: number, end: number): readonly BidiVisual[];
  close(): void;
}

export interface WidthPolicy {
  /** Omission or zero selects one cell. */
  readonly ambiguous?: 0 | 1 | 2;
  /** Omission or zero selects two cells. */
  readonly emoji?: 0 | 1 | 2;
}

export const GlyphPresentation = Object.freeze({
  text: 0, emoji: 1, isolatedMark: 2, replacement: 3, invisible: 4, tab: 5, lineBreak: 6,
} as const);

export interface GlyphMetrics {
  readonly presentation: typeof GlyphPresentation[keyof typeof GlyphPresentation];
  readonly columns: number;
}

export type WrapMode = "none" | "word" | "cluster" | "group";
export type TextAlign = "start" | "center" | "end";

export interface TextLayoutOptions {
  readonly width?: WidthPolicy;
  readonly bounds?: Constraints;
  readonly wrap?: WrapMode;
  readonly align?: TextAlign;
  readonly baseDirection?: Direction;
  /** Tab stop in columns. Omission or zero selects four columns. */
  readonly tabStop?: number;
  readonly ellipsis?: boolean;
}

export interface LayoutCluster extends Cluster {
  /** Display glyph, which may differ from the source bytes. */
  readonly glyph: string;
  readonly position: Point;
  readonly columns: number;
  readonly bidiLevel: number;
}

/** Immutable snapshot of source, cluster IDs, and cell geometry. */
export interface TextLayout {
  readonly source: string;
  readonly size: Size;
  readonly count: number;
  cluster(index: number): LayoutCluster;
  /** Map a visual grid edge to its canonical logical caret. */
  hit(edge: Point): Caret;
  caretPosition(caret: Caret): Point;
  close(): void;
}

export interface EditorOptions {
  readonly singleLine?: boolean;
  readonly readOnly?: boolean;
}

/** A grapheme boundary expressed as a UTF-8 byte offset. */
export interface Caret {
  readonly offset: number;
  readonly affinity: "leading" | "trailing";
}

export interface Selection {
  readonly anchor: Caret;
  readonly active: Caret;
}

/** Where a caret goes. An editor takes `previousCluster` to `documentEnd`, `wordNext` and `wordPrevious`, and refuses the rest. */
export type TextMove = "previousCluster" | "nextCluster" | "lineStart" | "lineEnd" | "documentStart" | "documentEnd"
  | "rowUp" | "rowDown" | "lineFirst" | "lineLast" | "wordNext" | "wordPrevious" | "wordEnd";

export const EditorAction = Object.freeze({
  move: 0, deletePrevious: 1, deleteNext: 2, newline: 3, undo: 4, redo: 5,
  historyOlder: 6, historyNewer: 7, registerCopy: 8, registerPaste: 9,
  deleteWordPrevious: 10, deleteWordNext: 11,
} as const);

export interface EditorBinding {
  readonly chord: KeyChord;
  readonly action: typeof EditorAction[keyof typeof EditorAction];
  readonly move?: TextMove;
  readonly slot?: number;
  readonly extend?: boolean;
  readonly repeat?: boolean;
}

export interface EditorKeyMap {
  readonly bindings: readonly EditorBinding[];
  readonly registers?: EditorRegisters;
}

export interface EditorRegisterValue {
  readonly text: string;
  readonly occupied: boolean;
}

export interface EditorRegisters {
  read(slot: number): EditorRegisterValue;
  write(slot: number, value: Utf8): void;
  close(): void;
}

export interface EditorUndoState {
  readonly undoCount: number;
  readonly redoCount: number;
}

export interface Editor {
  readonly value: string;
  readonly selection: Selection;
  readonly selectedText: string;
  /** Whether the text is kept from being copied or cut, as a password's. */
  private: boolean;
  readonly undoState: EditorUndoState;
  readonly historyCount: number;
  setSelection(selection: Selection): void;
  move(direction: TextMove, extend?: boolean): void;
  selectAt(layout: TextLayout, cell: Point, extend?: boolean): void;
  caretPosition(layout: TextLayout): Point;
  replaceSelection(value: Utf8): void;
  delete(backward: boolean): void;
  setUndoLimit(count: number): void;
  undo(): boolean;
  redo(): boolean;
  setHistoryLimit(count: number): void;
  addHistory(value: Utf8): void;
  historyEntry(index: number): string;
  stepHistory(older: boolean): boolean;
  handleKey(key: KeyInput, keymap?: EditorKeyMap): boolean;
  close(): void;
}

export interface EditorViewOptions {
  readonly editor: Editor;
  readonly keys?: EditorKeyMap;
  readonly style?: ControlStyle;
  readonly wrap?: WrapMode;
  readonly followCaret?: boolean;
  readonly showCaret?: boolean;
  readonly submitOnEnter?: boolean;
  readonly scrollKeys?: boolean;
}

export interface Size {
  readonly columns: number;
  readonly rows: number;
}

export interface Point {
  readonly x: number;
  readonly y: number;
}

export type Color = readonly [number, number, number, number];

const terminalColors = { mono: 0, indexed: 1, truecolor: 2, sixteen: 3 } as const;
export type TerminalColorMode = keyof typeof terminalColors;

export interface TerminalCapabilities {
  readonly color?: TerminalColorMode;
  readonly interactive?: boolean;
  readonly utf8?: boolean;
  readonly halfBlocks?: boolean;
  readonly braille?: boolean;
  readonly pointer?: boolean;
  readonly bracketedPaste?: boolean;
  readonly width?: WidthPolicy;
  /** Say where linked text leads (OSC 8). */
  readonly links?: boolean;
  /** The longest address that is sent; zero, or absent, is 2083. */
  readonly linkBytes?: number;
  /** The marks the terminal shows, Letters together. They are sent without colors too; a mark not named here is not
   * sent. */
  readonly letters?: number;
  /** How an AnsiDiff sends pictures; as characters where nothing is said. */
  readonly pictures?: TerminalPictures;
}

/** The ways pictures go to a terminal: characters, which every one shows, the kitty graphics protocol with placeholders,
 * the inline images of iTerm2, and sixels, which need a cell. "ask" is for a host that asks: InputDecoder.askPictures. */
export const pictureWays = ["characters", "ask", "kitty", "iterm", "sixel"] as const;
export type PictureWay = typeof pictureWays[number];

/** Zero, or absent, is stock: characters, 65,536 pixels with a frame, 4,194,304 pixels to a picture and 128 MiB in the
 * terminal, 256 colors and images of 1,000 by 1,000 pixels for sixels. */
export interface TerminalPictures {
  readonly way?: PictureWay;
  /** The pixels of a cell. */
  readonly cell?: Size;
  readonly stepPixels?: number;
  readonly mostPixels?: number;
  readonly terminalBytes?: number;
  readonly firstId?: number;
  /** Wrap what kitty gets for tmux to pass on, which needs its option allow-passthrough. */
  readonly tmux?: boolean;
  readonly colors?: number;
  readonly imagePixels?: Size;
}

export type TerminalAnswer = "unasked" | "waiting" | "answered" | "silent";

/** What an AnsiDiff wrote since it was made. pictureWay is how pictures went out with the last frame. */
export interface AnsiDiffStats {
  readonly frames: bigint;
  readonly bytes: bigint;
  readonly cellsChanged: bigint;
  readonly lastBytes: number;
  readonly lastCellsChanged: number;
  readonly pictures: bigint;
  readonly pictureBytes: bigint;
  readonly pictureWay: PictureWay;
}

/** Writes frames to a terminal and remembers what it shows, so that only the cells that changed are written. With a way
 * in capabilities.pictures it sends the pixels of pictures too. */
export interface AnsiDiff {
  /** Write what changed since the last frame. With synchronized the terminal is asked to show it all at once. */
  present(frame: Frame, options: AnsiOptions, write: (bytes: Uint8Array) => void, synchronized?: boolean): void;
  /** Some of a picture is still on its way: present again soon, the same frame if there is no newer one. */
  readonly pending: boolean;
  readonly stats: AnsiDiffStats;
  /** The next present writes every cell: after a resize, or when something else wrote to the terminal. */
  invalidate(): void;
  /** Leave a color that is this near to what is shown, in levels of 255, where that saves a write. Zero is exact. */
  setTolerance(levels: number): void;
  /** Take back the pictures the terminal was given: when the program leaves it, before the alternate screen is left. */
  dropPictures(options: AnsiOptions, write: (bytes: Uint8Array) => void): void;
  close(): void;
}

export interface AnsiOptions {
  readonly capabilities: TerminalCapabilities;
  readonly matte?: Color;
  readonly palette?: readonly Color[];
}

export interface Style {
  readonly foreground: Color;
  readonly background: Color;
}

export const ColorSpace = Object.freeze({
  srgb: 0, linearSrgb: 1, hsl: 2, hsv: 3, oklab: 4, oklch: 5, cmyk: 6,
  /** No space of a color. In options it stands for oklab, or oklch where a direction of hue is named. */
  default: 7,
} as const);
export type ColorSpace = typeof ColorSpace[keyof typeof ColorSpace];
export const GamutPolicy = Object.freeze({ clip: 0, reduceChroma: 1, reject: 2, /** reduceChroma. */ default: 3 } as const);
export type GamutPolicy = typeof GamutPolicy[keyof typeof GamutPolicy];
export const HueInterpolation = Object.freeze({ shorter: 0, longer: 1, increasing: 2, decreasing: 3 } as const);
export type HueInterpolation = typeof HueInterpolation[keyof typeof HueInterpolation];
export const AlphaInterpolation = Object.freeze({ premultiplied: 0, straight: 1 } as const);
export type AlphaInterpolation = typeof AlphaInterpolation[keyof typeof AlphaInterpolation];

/** Unquantized color in a named space. Only CMYK uses the fourth channel. */
export interface PaintColor {
  readonly space: ColorSpace;
  readonly channels: readonly [number, number, number, number?];
  readonly alpha: number;
}

export interface RgbaConversion {
  readonly gamut?: GamutPolicy;
  /** Round in encoded sRGB, or to the byte nearest in linear light. */
  readonly quantize?: "encoded" | "linear";
  readonly chromaSteps?: number;
  readonly math?: MathSource;
}

export interface ColorInterpolation {
  readonly space?: ColorSpace;
  readonly gamut?: GamutPolicy;
  readonly hue?: HueInterpolation;
  readonly alpha?: AlphaInterpolation;
}

export const PaintAddress = Object.freeze({ pad: 0, repeat: 1, reflect: 2 } as const);
export type PaintAddress = typeof PaintAddress[keyof typeof PaintAddress];

export interface ContentCell {
  readonly position: Point;
  readonly columns: 0 | 1 | 2;
  readonly glyph?: Utf8;
  readonly style: Style;
  readonly owner?: bigint;
}

export const ImageFilter = Object.freeze({ nearest: 0, bilinear: 1 } as const);
export type ImageFilter = typeof ImageFilter[keyof typeof ImageFilter];

export interface ImageSampling {
  readonly filter?: ImageFilter;
  readonly horizontal?: PaintAddress;
  readonly vertical?: PaintAddress;
}

export interface ImageView {
  readonly pixels: readonly Color[];
  readonly size: Size;
  /** Row stride measured in pixels. */
  readonly stride: number;
}

export interface ImageRasterOptions extends ImageSampling {
  readonly sampling?: GlyphStyle;
  readonly owner?: bigint;
}

export interface GradientStop {
  readonly position: number;
  readonly color: PaintColor;
  readonly easing?: Keyframe["easing"];
}

export interface Gradient {
  readonly stops: readonly GradientStop[];
  readonly address?: PaintAddress;
  readonly interpolation?: ColorInterpolation;
}

export const BlendMode = Object.freeze({
  normal: 0, multiply: 1, screen: 2, overlay: 3, darken: 4,
  lighten: 5, colorDodge: 6, colorBurn: 7, hardLight: 8, softLight: 9,
  difference: 10, exclusion: 11, hue: 12, saturation: 13, color: 14,
  luminosity: 15, add: 16, subtract: 17, divide: 18, linearBurn: 19,
  linearLight: 20, vividLight: 21, pinLight: 22, hardMix: 23, darkerColor: 24,
  lighterColor: 25, dissolve: 26,
} as const);
export type BlendMode = typeof BlendMode[keyof typeof BlendMode];

export const CompositeOperator = Object.freeze({
  sourceOver: 0, source: 1, destination: 2, clear: 3,
  sourceIn: 4, sourceOut: 5, sourceAtop: 6, destinationOver: 7,
  destinationIn: 8, destinationOut: 9, destinationAtop: 10, xor: 11,
  lighter: 12,
} as const);
export type CompositeOperator = typeof CompositeOperator[keyof typeof CompositeOperator];

export interface CompositeOptions {
  readonly blend?: BlendMode;
  readonly operation?: CompositeOperator;
  readonly space?: ColorSpace;
  readonly gamut?: GamutPolicy;
  readonly hue?: HueInterpolation;
  readonly seed?: bigint;
  readonly sampleIndex?: bigint;
  readonly method?: CompositeMethod;
  /** "subcell": the characters it may use. */
  readonly glyphs?: readonly CellGlyphs[];
}

/** One adjustment of a color (<argand/color.h>). invert, opacity, grayscale and threshold take 0 to 1;
 * exposure is in photographic stops; contrast, saturate and brightness are not negative (1 is unchanged); gamma
 * is positive; posterize is 2 to 256 levels; hue is degrees in OKLCH. Only opacity changes alpha. */
export const ColorEffectKind = Object.freeze({
  invert: 0, opacity: 1, grayscale: 2, exposure: 3, contrast: 4, gamma: 5, posterize: 6, threshold: 7, hue: 8,
  saturate: 9, brightness: 10,
} as const);
export type ColorEffectKind = typeof ColorEffectKind[keyof typeof ColorEffectKind];

/** One effect and its amount; a list applies in order. */
export interface ColorEffect {
  readonly kind: ColorEffectKind;
  readonly amount: number;
}

/** A channel that moves with time and index: initial plus step per index plus rate per second, bounded by
 * minimum and maximum through boundary (0 clamp, 1 loop, 2 bounce, 3 random, 4 smooth random). Equal minimum
 * and maximum (see paintTrackConstant) is a fixed value. */
export interface PaintTrack {
  readonly initial?: number;
  readonly step?: number;
  readonly rate?: number;
  readonly minimum?: number;
  readonly maximum?: number;
  readonly periodUs?: bigint;
  readonly boundary?: number;
  readonly easing?: number;
  readonly seed?: number;
}

/** A fixed track value. */
export const paintTrackConstant = (value: number): PaintTrack => ({ initial: value, minimum: value, maximum: value });

/** Channel tracks in a color space. With perIndex the tracks advance by the sample index, and hueStep turns the
 * hue by that many degrees per index, so a material's index step walks a hue along a label. */
export interface PaintChannels {
  readonly space: ColorSpace;
  readonly channel: readonly [PaintTrack, PaintTrack, PaintTrack, PaintTrack];
  readonly alpha?: PaintTrack;
  readonly perIndex?: boolean;
  readonly hueStep?: number;
}

export const PaletteFilter = Object.freeze({ linear: 0, step: 1 } as const);
export type PaletteFilter = typeof PaletteFilter[keyof typeof PaletteFilter];

export interface PaletteRamp {
  readonly palette: readonly Color[];
  readonly filter?: PaletteFilter;
  readonly address?: PaintAddress;
  readonly interpolation?: ColorInterpolation;
  readonly easing?: Keyframe["easing"];
}

export const OpticalFalloff = Object.freeze({ linear: 0, gaussian: 1, inverseQuadratic: 2 } as const);
export type OpticalFalloff = typeof OpticalFalloff[keyof typeof OpticalFalloff];

export interface RippleField {
  readonly kind: "ripple";
  readonly origin: Point;
  readonly aspect: Point;
  readonly firstRadius: number;
  readonly lastRadius: number;
  readonly width: number;
  readonly peak: number;
  readonly startUs: bigint;
  readonly lifetimeUs: bigint;
  readonly spacingUs: bigint;
  readonly rings: number;
  readonly falloff: OpticalFalloff;
  readonly fade: Keyframe["easing"];
  /** The most rings; absent or zero: 32. Each ring costs every sample. */
  readonly maxRings?: number;
}

export interface WaveField {
  readonly kind: "wave";
  readonly origin: Point;
  readonly cyclesPerUnit: Point;
  readonly phaseTurns: number;
  readonly startUs: bigint;
  readonly periodUs: bigint;
}

export type Field = RippleField | WaveField;
export interface FieldQuery {
  readonly position: Point;
  readonly now: bigint;
  readonly motion?: Motion;
}
export interface FieldSample {
  readonly value: number;
  readonly coverage: number;
}
export interface FieldInk {
  readonly color: Color;
  readonly palette?: PaletteRamp;
  readonly opacity: number;
}

export const PaintPattern = Object.freeze({
  linear: 0, radial: 1, conic: 2, wave: 3, plasma: 4, moire: 5, aurora: 6,
  interference: 7, chevrons: 8, diamond: 9, checker: 10, uniform: 11,
} as const);
export type PaintPattern = typeof PaintPattern[keyof typeof PaintPattern];
export const PaintRotation = Object.freeze({ fixed: 0, spin: 1, swing: 2 } as const);
export type PaintRotation = typeof PaintRotation[keyof typeof PaintRotation];

export interface PaintField {
  readonly pattern?: PaintPattern;
  readonly origin?: Point;
  /** Positive scale on each axis. */
  readonly scale: Point;
  readonly angleDegrees?: number;
  readonly rotation?: PaintRotation;
  readonly rotationPeriodUs?: bigint;
  readonly swingDegrees?: number;
  readonly reverseRotation?: boolean;
  readonly phase?: number;
  readonly waveAmplitude?: number;
  readonly phaseTrack?: Tween;
}

export interface PaintSample {
  readonly position: Point;
  readonly elapsedUs?: bigint;
  readonly motion?: Motion;
}

export type PaintSource = {
  /** Straight-alpha multiplier in [0,1]. Use one for full opacity. */
  readonly opacity: number;
  readonly opacityTrack?: KeyframeTrack;
} & (
  | { readonly kind: "solid"; readonly color: PaintColor }
  | { readonly kind: "gradient"; readonly gradient: Gradient; readonly field: PaintField }
  | { readonly kind: "palette"; readonly palette: PaletteRamp; readonly field: PaintField }
  | { readonly kind: "channels"; readonly channels: PaintChannels; readonly field?: PaintField }
);

/** Paint a mounted node's colors from paint samples (<argand/material.h>): ink recolors every glyph the node
 * writes, fill fills its area beneath its own output. origin is where the node's local (0, 0) lies in the paint's
 * space; each cell samples at origin + local (plus a half with centers). indexStep walks the ink's sample index
 * along the node's glyphs (glyph n samples at index + indexStep * n) and fillIndexStep the fill's along its cells
 * in row order. inkComposite and fillComposite set how the node's ink and fills combine with what is beneath (a
 * partial options object defaults as compositeRGBA's does); a glyph beneath a composited fill shows through the
 * same composite. inkEffects and fillEffects apply in order to every glyph's ink and every fill color. */
export interface Material {
  readonly ink?: PaintSource;
  readonly fill?: PaintSource;
  readonly origin?: Point;
  readonly centers?: boolean;
  readonly index?: number;
  readonly inkOpacity?: number;
  readonly fillOpacity?: number;
  readonly repaintUs?: bigint;
  readonly indexStep?: number;
  readonly fillIndexStep?: number;
  readonly inkComposite?: CompositeOptions;
  readonly fillComposite?: CompositeOptions;
  readonly inkEffects?: readonly ColorEffect[];
  readonly fillEffects?: readonly ColorEffect[];
}

export interface TextPaintStyle {
  readonly color: Style;
  readonly owner?: bigint;
  readonly foreground?: PaintSource;
  readonly background?: PaintSource;
  /** The address the text leads to: printable ASCII without spaces. */
  readonly link?: Utf8;
  /** Letters, beside those of the view's writing. */
  readonly letters?: number;
}

/** A half-open UTF-8 byte range matched against a cluster's first byte. */
export interface TextPaintSpan {
  readonly begin: number;
  readonly end: number;
  readonly style: TextPaintStyle;
}

export interface TextPaintOptions {
  readonly base: TextPaintStyle;
  readonly spans?: readonly TextPaintSpan[];
  readonly elapsedUs?: bigint;
  readonly motion?: Motion;
  readonly gamut?: GamutPolicy;
}

export const TextEffectOrder = Object.freeze({ logical: 0, reverseLogical: 1, visual: 2, reverseVisual: 3,
  rows: 4, columns: 5, diagonals: 6, rings: 7, spiral: 8, random: 9, spread: 10 } as const);
export type TextEffectOrder = typeof TextEffectOrder[keyof typeof TextEffectOrder];
export const TextVisibility = Object.freeze({ reveal: 0, hide: 1, visible: 2 } as const);
export type TextVisibility = typeof TextVisibility[keyof typeof TextVisibility];
export const TextGlyphEffectKind = Object.freeze({ original: 0, scramble: 1, flipboard: 2 } as const);
export type TextGlyphEffectKind = typeof TextGlyphEffectKind[keyof typeof TextGlyphEffectKind];

export interface TextGlyphEffect {
  readonly kind: TextGlyphEffectKind;
  readonly alphabet?: readonly Utf8[];
  readonly intervalUs?: bigint;
  readonly rotations?: number;
}

export interface TextTrails {
  readonly count: number;
  readonly spacingUs: bigint;
  readonly decay: number;
  /** History samples earlier times; echo draws layers at the current time just before each cluster. */
  readonly mode?: "history" | "echo";
}

export interface TextPose {
  readonly glyph: Utf8;
  readonly offset: Point;
  readonly opacity: number;
  readonly hueDegrees: number;
}

/** Owned sample data, including the original cluster and its exact local clock. */
export interface TextEffectSample {
  readonly cluster: LayoutCluster;
  readonly visualIndex: number;
  readonly logicalIndex: number;
  readonly rank: number;
  readonly count: number;
  readonly lineBegin: number;
  readonly lineEnd: number;
  readonly elapsedUs: bigint;
  readonly localUs: bigint;
  readonly durationUs: bigint;
  readonly progress: number;
  readonly travel: number;
  readonly seed: bigint;
  readonly identity: bigint;
  /** The cluster's phase: 0 before, 1 running, 2 finished. Reduced motion reports finished. */
  readonly phase: number;
  /** The cluster slot and the evaluation time minus its start, unquantized. */
  readonly startUs: number;
  readonly spanUs: number;
  readonly ageUs: number;
  /** Zero for the current pose, n for trail layer n. */
  readonly trail: number;
}

export interface TextMotion {
  readonly travel?: Point;
  readonly orbit?: Point;
  readonly phaseTurns?: number;
  readonly cycles?: number;
  readonly rankTurns?: number;
  readonly hueDegrees?: number;
  readonly easing?: Keyframe["easing"];
  readonly seededPhase?: boolean;
}

/** Return a pose, leave it unchanged, or return an explicit signed native status. */
export type TextTransform = (sample: TextEffectSample, pose: TextPose) => TextPose | number | void;
/** A cluster's slot, in unquantized microseconds. Return a new one, or nothing to keep it. */
export type TextSchedule = (sample: TextEffectSample, slot: { readonly startUs: number; readonly durationUs: number }) =>
  { readonly startUs: number; readonly durationUs: number } | undefined | void;

/** Where a waypoint is on one axis: the letter's own cell, a share of the text's box, a circle around its middle,
 * where the leg begins, the cell of another letter, or the row of another line. */
export type TextPlace = "home" | "box" | "ring" | "here" | "other" | "otherRow";

/** One point of a way; an empty one is the letter's own cell. */
export interface TextWaypoint {
  readonly across?: TextPlace;
  readonly down?: TextPlace;
  readonly share?: Point;
  readonly offset?: Point;
  /** Cells at most to either side by chance, one chance for each of the path's groups. */
  readonly scatter?: Point;
  /** The same with a chance for each letter. */
  readonly stray?: Point;
  readonly radius?: number;
  readonly angleDegrees?: number;
  readonly angleScatterDegrees?: number;
}

/** One leg of a letter's way, over its points in `durationUs` or at `speed` columns a second. `glyphs` stand in for the
 * letter and `colors` are laid over its own, along the way or in steps of `glyphUs` and `colorUs`. */
export interface TextLeg {
  readonly points?: readonly TextWaypoint[];
  readonly way?: "straight" | "curved" | "around";
  readonly turns?: number;
  readonly turnsStep?: number;
  readonly counter?: boolean;
  readonly waitUs?: bigint;
  readonly durationUs?: bigint;
  readonly speed?: number;
  readonly easing?: Keyframe["easing"];
  readonly repeat?: number;
  readonly glyphs?: readonly Utf8[];
  readonly glyphUs?: bigint;
  readonly colors?: readonly Color[];
  readonly colorUs?: bigint;
  readonly dim?: number;
}

/** Letters that leave their place: each sets out from `start`, follows its `legs` and ends on its own cell. */
export interface TextPath {
  readonly start?: TextWaypoint;
  readonly legs?: readonly TextLeg[];
  readonly group?: "letter" | "word" | "row" | "column" | "all";
  readonly rings?: number;
  /** The letters stand at the start before they set out. */
  readonly shown?: boolean;
  /** The share of the way on which a letter appears. */
  readonly fade?: number;
}

/** Lights that wander over the text and show what they fall on, and flashes that light all of it. */
export interface TextLight {
  readonly count?: number;
  readonly radius?: number;
  readonly soft?: number;
  readonly rest?: number;
  readonly color?: Color;
  readonly wanderUs?: bigint;
  readonly durationUs?: bigint;
  readonly openUs?: bigint;
  readonly flashEveryUs?: bigint;
  readonly flashUs?: bigint;
}

/** Sparks thrown where a letter arrives. */
export interface TextSparks {
  readonly count: number;
  readonly every?: number;
  readonly lifeUs?: bigint;
  readonly speed?: number;
  readonly spreadDegrees?: number;
  readonly gravity?: number;
  readonly glyphs?: readonly Utf8[];
  readonly colors?: readonly Color[];
}

/** Characters that are not in the text: `count` copies on a `path` of their own or, with `writes`, on the letter that
 * set out last. */
export interface TextExtra {
  readonly glyphs: readonly Utf8[];
  readonly glyphUs?: bigint;
  readonly count?: number;
  readonly writes?: boolean;
  readonly path?: TextPath;
  readonly startUs?: bigint;
  readonly stepUs?: bigint;
  readonly jitterUs?: bigint;
  readonly offset?: Point;
  readonly colors?: readonly Color[];
  readonly dim?: number;
}

export interface TextEffect {
  readonly delayUs?: bigint;
  readonly durationUs?: bigint;
  readonly schedule?: TrackSchedule;
  readonly order?: TextEffectOrder;
  readonly visibility?: TextVisibility;
  readonly opacityEasing?: Keyframe["easing"];
  readonly glyphs?: TextGlyphEffect;
  readonly seed?: bigint;
  readonly trails?: TextTrails;
  readonly transform?: TextTransform;
  /** Replace each cluster's slot before painting; it arrives holding the stock schedule. */
  readonly scheduleHook?: TextSchedule;
  /** Offer every cluster in every phase to the transform, not only running ones. */
  readonly transformAll?: boolean;
  /** Hue rotation of the painted foreground. */
  readonly hue?: "hsl" | "oklab";
  readonly quantize?: "encoded" | "linear";
  /** Flatten writes opaque ink mixed from the color beneath. */
  readonly ink?: "over" | "flatten";
  readonly rounding?: "nearest" | "halfUp" | "floor";
  /** The flatten and mix of flatten ink. */
  readonly mix?: MixRules;
  /** Where rings, spirals and spreads begin, in shares of the way from the text's middle to its edges. */
  readonly orderFrom?: Point;
  readonly orderReverse?: boolean;
  /** The time from the first beginning to the last, in place of the schedule's stagger. */
  readonly orderSpanUs?: bigint;
  readonly path?: TextPath;
  readonly light?: TextLight;
  readonly sparks?: TextSparks;
  readonly extras?: readonly TextExtra[];
}

/** Cells side by side that lead to one address. */
export interface LinkRun {
  readonly at: Point;
  readonly columns: number;
  readonly address: string;
}

/** How the letters of a glyph look, beside its two colors: any of these together, Letters.bold | Letters.underline, and
 * zero for plain. A terminal shows those it knows, a window and a page draw them. A mark that is none of these is
 * refused. */
export const Letters = { plain: 0, bold: 1, italic: 2, underline: 4, strike: 8, all: 15 } as const;

export interface Cell {
  readonly owner: bigint;
  readonly glyph: string;
  readonly lead: Point;
  readonly columns: number;
  readonly style: Style;
  /** The address the glyph leads to, "" for none. */
  readonly link: string;
  /** How the glyph's letters look, Letters together. */
  readonly letters: number;
}

export interface Frame {
  readonly size: Size;
  cell(at: Point): Cell;
  /** The frame's links, in reading order. A host that opens an address should take only the kinds it knows, such as
   * https: a program may link what somebody else wrote. */
  links(): readonly LinkRun[];
  /** The picture a cell is a part of. A page or host of your own that has pixels puts them there in place of the
   * character. */
  picture(at: Point): PicturePlace | undefined;
  /** A frame of its own that stays when this one is replaced, with its links and its pictures. */
  copy(): OffscreenFrame;
}

export interface CellBackground {
  readonly color: Color;
  readonly owner: bigint;
}

/** A mutable frame whose read operations see its current cells. */
export interface OffscreenFrame extends Frame {
  background(at: Point): CellBackground;
  resize(size: Size): void;
  /** What is written from here on leads to an address, until the next call; "" ends it. */
  link(address: Utf8): void;
  /** What is written from here on has these Letters, until the next call; zero is plain again. */
  letters(letters: number): void;
  setGlyph(at: Point, glyph: Utf8, columns: number, style: Style, owner?: bigint): void;
  clearGlyph(at: Point): void;
  surface(): Surface;
  /** Rewrite every glyph foreground and cell background through map; a thrown cause leaves the frame as it was. */
  mapColors(map: FrameColorMap): void;
  close(): void;
}

/** A view which keeps its captured bounds until the owned frame closes. */
export interface Surface {
  child(placement: Bounds, mask?: SurfaceMask): Surface;
  readonly clip: Bounds;
  coverage(at: Point): number;
  fill(bounds: Bounds, color: Color, owner?: bigint): void;
  glyph(at: Point, glyph: Utf8, columns: number, style: Style, owner?: bigint): void;
  eraseGlyph(at: Point): void;
  /** What is written into the frame from here on leads to an address, until the next call; "" ends it. */
  link(address: Utf8): void;
  /** What is written into the frame from here on has these Letters, until the next call; zero is plain again. */
  letters(letters: number): void;
  /** Draw a picture over bounds. Where it is clear, what is beneath stays. */
  picture(bounds: Bounds, picture: Picture, paint?: PicturePaint, owner?: bigint): void;
  /** Color the rectangle. What is refused changes nothing. */
  fillGradient(bounds: Bounds, fill: GradientFill): void;
  /** Lay a pane of glass over the rectangle. With the owner zero each cell keeps the one it has. */
  glass(bounds: Bounds, glass: Glass, owner?: bigint): void;
  /** Lay one color over the rectangle; without `composite`, normal in linear light. */
  blendFill(bounds: Bounds, color: Color, composite?: CompositeOptions, owner?: bigint): void;
  /** Lay cells, row by row, over the rectangle. The cell after a wide character gives only its background. */
  blendCells(bounds: Bounds, cells: readonly BlendedCell[], composite?: CompositeOptions, owner?: bigint): void;
  /** Paint a layout atomically, with the last matching byte span winning. */
  paintText(at: Point, layout: TextLayout, options: TextPaintOptions): void;
  paintStyledText(at: Point, layout: TextLayout, options: TextPaintOptions, styles: TextStyles): void;
  paintTextEffect(at: Point, layout: TextLayout, options: TextPaintOptions, effect: TextEffect): void;
  compose(layers: readonly SurfaceLayer[]): void;
  projectPanels(layers: readonly SurfacePanelLayer[]): void;
  /** The same view with a tap that is offered every glyph and fill written through it or its children. */
  withTap(tap: SurfaceTap): TappedSurface;
  /** Rewrite every visible cell of a view-local region from what is already drawn there. */
  shade(bounds: Bounds, shade: CellShade, now?: bigint, motion?: Motion, owner?: bigint): void;
}

/** A tapped view. Close it to release the tap; the view and its children then report a stale reference. */
export interface TappedSurface extends Surface {
  close(): void;
}

interface TapState {
  live: boolean;
  readonly causes: CallbackFailure[];
}

export interface Node {
  readonly slot: number;
  readonly generation: number;
}

export interface MountOptions {
  readonly parent?: Node;
  readonly enabled?: boolean;
  readonly focusable?: boolean;
  readonly hitTestable?: boolean;
}

export interface ControlStyle {
  readonly normal: Style;
  readonly focused: Style;
  readonly engaged: Style;
  readonly ambiguousWidth?: 1 | 2;
  readonly emojiWidth?: 1 | 2;
  /** Draw these marks instead of the stock ones. Omitted keys keep the stock mark; "" draws none. */
  readonly marks?: ControlMarks;
  /** Button, item and checkbox labels wrap over the assigned rows. */
  readonly wrap?: "none" | "word" | "cluster";
}

export interface NotificationAction {
  readonly id: bigint;
  readonly label: Utf8;
  readonly disabled?: boolean;
}

export interface NotificationOptions {
  readonly id: bigint;
  readonly title?: Utf8;
  readonly message?: Utf8;
  readonly dismissLabel?: Utf8;
  readonly actions?: readonly NotificationAction[];
  /** Absolute tree time in microseconds. Zero persists. */
  readonly expiresAt?: bigint;
  readonly columns?: number;
  readonly messageRows?: number;
  readonly style?: ControlStyle;
  readonly dismissible?: boolean;
  readonly dismissOnAction?: boolean;
  /** The most actions it takes; absent or zero: 8. */
  readonly maxActions?: number;
}

export const NotificationStatus = Object.freeze({ active: 0, expired: 1, dismissed: 2 } as const);
export type NotificationStatus = typeof NotificationStatus[keyof typeof NotificationStatus];

export interface NotificationState {
  readonly id: bigint;
  readonly selectedAction: bigint;
  readonly expiresAt: bigint;
  readonly status: NotificationStatus;
}

export const NotificationIntentKind = 0x4e4e0001;
export const NotificationEventKind = Object.freeze({ performed: 1, dismissed: 2 } as const);
export type NotificationEventKind = typeof NotificationEventKind[keyof typeof NotificationEventKind];

export interface NotificationEvent {
  readonly kind: NotificationEventKind;
  readonly notification: bigint;
  readonly action: bigint;
}

const choiceKinds = ["list", "radio", "select"] as const;
const choiceNone = 0xffffffff;

export interface ChoiceEntry {
  readonly label: Utf8;
  readonly disabled?: boolean;
}

export interface ChoiceOptions {
  readonly kind: typeof choiceKinds[number];
  readonly entries: readonly ChoiceEntry[];
  readonly selected?: number;
  readonly visibleRows?: number;
  readonly style?: ControlStyle;
}

export interface ChoiceState {
  readonly selected: number | undefined;
  readonly expanded: boolean;
}

export const menuIntentKind = 0x4e550001;

/** One item of a menu. The items are an outline: `depth` 0 is on the bar, and an item's list is the items after it
 * one deeper. `id` is the program's own number, given back when it is chosen. */
export interface MenuItem {
  readonly label?: Utf8;
  readonly shortcut?: Utf8;
  readonly depth?: number;
  readonly id?: number | bigint;
  readonly separator?: boolean;
  readonly disabled?: boolean;
  readonly checked?: boolean;
}

/** A menu's items and look. No style draws the stock palette. */
export interface MenuOptions {
  readonly items: readonly MenuItem[];
  readonly hideBar?: boolean;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** Lists open, the highlighted item, and whether the menu takes keys. */
export interface MenuState {
  readonly open: number;
  readonly highlighted: number | undefined;
  readonly active: boolean;
}

/** A command palette's commands, given as a menu's items (each item without a list is a command, named by its path),
 * the placeholder drawn while the query is empty, and the look. No style draws the stock palette. */
export interface PaletteCommandOptions {
  readonly items: readonly MenuItem[];
  readonly placeholder?: Utf8;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** The commands, those that match the query, and the highlighted item. */
export interface PaletteCommandState {
  readonly commands: number;
  readonly matches: number;
  readonly highlighted: number | undefined;
}

export interface MenuChosen {
  readonly id: bigint;
  readonly index: number;
}

export const tabsIntentKind = 0x4e550002;

/** Tabs' names, one per page, the selected page and the look. The pages are the children mounted on the tabs, in the
 * order of the names. No style draws the stock palette. */
export interface TabsOptions {
  readonly names: readonly string[];
  readonly selected?: number;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** The selected page, the first name that does not fit, and the lit name in the open list of those that do not. */
export interface TabsState {
  readonly selected: number;
  readonly hidden: number;
  readonly highlighted: number | undefined;
  readonly open: boolean;
}

/** Where toasts stack their cards; zero is the bottom end. */
export const ToastsCorner = {
  bottomEnd: 0, bottomStart: 1, bottomCenter: 2, topEnd: 3, topStart: 4, topCenter: 5,
} as const;

/** The corner the cards stack in, the most shown at once (zero is three), the rows between two cards and the cells
 * between the cards and the edges. */
export interface ToastsOptions {
  readonly corner?: number;
  readonly shown?: number;
  readonly gap?: number;
  readonly margin?: number;
}

/** The cards in the stack and those waiting for room. */
export interface ToastsState {
  readonly shown: number;
  readonly waiting: number;
}

export const pagesIntentKind = 0x4e550007;

/** How many pages, the page shown (counted from zero; past the last is the last) and the look. No style draws the
 * stock palette. */
export interface PagesOptions {
  readonly count: number;
  readonly current?: number;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** The page shown and the number of pages. */
export interface PagesState {
  readonly current: number;
  readonly count: number;
}

export const breadcrumbIntentKind = 0x4e550006;

/** A breadcrumb's parts, first to last, and the look. The content is the children mounted on it. No style draws the
 * stock palette. */
export interface BreadcrumbOptions {
  readonly parts: readonly string[];
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** The part the keys are on, the parts folded into the ellipsis at the published width (from `hiddenFrom` up to
 * `hiddenTo`, equal when every part shows), the lit part of the open list, and whether that list is open. */
export interface BreadcrumbState {
  readonly current: number;
  readonly hiddenFrom: number;
  readonly hiddenTo: number;
  readonly highlighted: number | undefined;
  readonly open: boolean;
}

export const accordionIntentKind = 0x4e550005;

/** An accordion's titles, one per section, the sections open (counted from zero) and the look. The bodies are the
 * children mounted on it, in the order of the titles. With `single` at most one section is open; with `fill` the open
 * bodies share the rows the titles leave. No style draws the stock palette. */
export interface AccordionOptions {
  readonly titles: readonly string[];
  readonly open?: readonly number[];
  readonly single?: boolean;
  readonly fill?: boolean;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** The title the keys act on, and how many sections are open. */
export interface AccordionState {
  readonly current: number;
  readonly opened: number;
}

/** What a person did on an accordion: the section, and whether it is now open. */
export interface AccordionToggle {
  readonly index: number;
  readonly open: boolean;
}

export const sliderIntentKind = 0x4e550003;

/** A slider: one value, or with `range` a low and a high end that never cross, between `minimum` and `maximum` (both
 * zero: 0 to 1), on whole steps from the minimum when `step` is not zero. `page` is what PageUp and PageDown move
 * (zero: a tenth of the range, at least a step). No style draws the stock palette. */
export interface SliderOptions {
  readonly minimum?: number;
  readonly maximum?: number;
  readonly step?: number;
  readonly page?: number;
  readonly value?: number;
  readonly high?: number;
  readonly range?: boolean;
  readonly vertical?: boolean;
  readonly showValue?: boolean;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** Both ends, the thumb the keys move, the thumbs held by a pointer (bit 0 the low, bit 1 the high) and whether a
 * number is being typed. */
export interface SliderState {
  readonly value: number;
  readonly high: number;
  readonly thumb: number;
  readonly held: number;
  readonly typing: boolean;
}

/** What a person changed: both ends after the change, the thumb that moved, and whether the change is finished (a
 * release, a cancel, a key or a typed number), so one drag can be one undo step. */
export interface SliderChange {
  readonly value: number;
  readonly high: number;
  readonly thumb: number;
  readonly done: boolean;
}

export const splitIntentKind = 0x4e550004;

/** A split: its children are its parts, side by side, or one above another when `stacked`, each given its share of
 * the room and never less than its least size in cells. A part past `shares` has share 1, and one past `least` least
 * size 1; a second press on an edge within `doublePressUs` (zero: 400 ms) puts it back. No style draws the stock
 * palette. */
export interface SplitOptions {
  readonly shares?: readonly number[];
  readonly least?: readonly number[];
  readonly doublePressUs?: bigint;
  readonly stacked?: boolean;
  readonly ascii?: boolean;
  readonly style?: ControlStyle;
}

/** Its parts, the edge the keys move, and the edge a pointer holds. */
export interface SplitState {
  readonly parts: number;
  readonly edge: number;
  readonly held: number | undefined;
}

/** An edge a person moved: which, the cell it stands on counted from the split's start, and whether the move is
 * finished (a release, a cancel, a key or a double press), so one drag can be one undo step. */
/** How a tooltip host shows its tips. Absent is stock: a 500 ms rest, 40 columns, above its node. */
export interface TooltipOptions {
  /** How long the pointer rests on a node before its tip shows, in microseconds; 0 is 500 ms. */
  readonly delayUs?: bigint;
  /** The most columns of a tip's text before it wraps; 0 is 40. */
  readonly width?: number;
  /** Below its node when it fits there; otherwise above. */
  readonly below?: boolean;
  /** The look; the tips take its focused colours. */
  readonly style?: ControlStyle;
}

/** What a tooltip host shows. */
export interface TooltipState {
  /** The node whose tip shows. */
  readonly showing: Node | undefined;
  /** The node whose tip waits for the delay. */
  readonly waiting: Node | undefined;
  /** How many nodes have a tip. */
  readonly tips: number;
}

export interface SplitMove {
  readonly edge: number;
  readonly at: number;
  readonly done: boolean;
}

export const placeSides = ["below", "above", "right", "left"] as const;
export const placeAligns = ["start", "center", "end"] as const;

export interface CellRect {
  readonly x: number;
  readonly y: number;
  readonly columns: number;
  readonly rows: number;
}

/** Where the placement rule put a box. */
export interface Placed {
  readonly rect: CellRect;
  readonly side: typeof placeSides[number];
  readonly moved: boolean;
  readonly smaller: boolean;
}

const tableOrders = ["unsorted", "ascending", "descending"] as const;
const tableKinds = ["text", "number", "time", "bar", "sparkline", "state"] as const;
const tableEvents = ["selected", "scrolled", "sorted", "resized", "movedSideways"] as const;

/** A state that a cell of a "state" column can name. */
export interface TableStateMark {
  readonly name: Utf8;
  /** Before the name, one glyph. It stands alone where there is no room for both. */
  readonly mark?: Utf8;
  /** Left out: as the column. */
  readonly ink?: Color;
}

export interface TableColumn {
  readonly title: Utf8;
  /** Zero shares the width left by the fixed columns. */
  readonly width?: number;
  readonly unsortable?: boolean;
  /** Where the title and the cells sit. Numbers go at the end. */
  readonly align?: typeof placeAligns[number];
  /** Cells kept after the decimal point of a column aligned to the end, so that points stand under one another. */
  readonly decimals?: number;
  /** Literal rows sort by the number in the cell. Cells without one come last. */
  readonly numeric?: boolean;
  /** What the cells hold, and so how they look and sort: a "time" is a count of seconds, a "sparkline" numbers with spaces
   * between, a "state" the name of one of the table's states. A cell that holds anything else is shown as the text it is. */
  readonly kind?: typeof tableKinds[number];
  /** What an empty and a full bar stand for, and the lowest and highest small column. Both left out: 0 and 1 for a bar, the
   * least and greatest number of the cell for a sparkline. */
  readonly minimum?: number;
  readonly maximum?: number;
  /** Of its cells, unless a cell has its own. Left out: as the row. */
  readonly ink?: Color;
  /** A column that shares the width left over gets at least so many cells. */
  readonly least?: number;
  /** Left out: always there. When the columns do not fit, the one with the greatest number is left out first. */
  readonly hide?: number;
}

export interface TableSort {
  readonly order: typeof tableOrders[number];
  readonly column?: number;
}

export interface TableState {
  readonly selected?: number;
  readonly firstRow?: number;
  readonly sort?: TableSort;
  /** With selectCells: of the selected cell. */
  readonly column?: number;
  /** With sideways: how many columns after the pinned ones are scrolled off. */
  readonly firstColumn?: number;
}

export interface TableOptions {
  readonly columns: readonly TableColumn[];
  readonly rows?: readonly (readonly Utf8[])[];
  /** Where each cell leads, in the shape of rows; "" for nowhere. */
  readonly links?: readonly (readonly Utf8[])[];
  readonly page?: { readonly rowCount: number; readonly start?: number };
  readonly state?: TableState;
  /** Focused supplies the header colors; engaged supplies selected rows. */
  readonly style?: ControlStyle;
  readonly preferredRows?: number;
  readonly maxColumns?: number;
  readonly maxLoadedRows?: number;
  readonly maxCellBytes?: number;
  /** "^" and "v" by the sorted title and "|" for the position, for want of finer marks. */
  readonly ascii?: boolean;
  /** A mark at the right edge says which rows are in view. */
  readonly position?: boolean;
  /** Text of a cell that leads somewhere, outside the selected row. Left out: as its row. */
  readonly linkForeground?: Color;
  /** How the letters of the headings look, Letters together. */
  readonly headerLetters?: number;
  /** Gives the rows in place of rows, links and page. The table shows its first columns, and none once it is closed. */
  readonly source?: RowSource;
  /** With source: when the last row is in view and rows are added, so are they. */
  readonly follow?: boolean;
  /** What the state columns name. */
  readonly states?: readonly TableStateMark[];
  /** One cell of a row is selected, and Left and Right go to the next column. */
  readonly selectCells?: boolean;
  /** Columns that do not fit keep their width and are scrolled, but the first pinnedColumns. */
  readonly sideways?: boolean;
  readonly pinnedColumns?: number;
  /** A drag on the end of a heading changes the width of its column. */
  readonly resizable?: boolean;
  /** No headings: one column, a source and follow make a list or a log. */
  readonly bare?: boolean;
}

export const TableIntent = 0x4e540001;

export interface TableEvent {
  /** "movedSideways": index is how many columns are scrolled off. */
  readonly kind: typeof tableEvents[number];
  /** A row for select or scroll, a column for sort and resize. */
  readonly index: number;
  readonly order: typeof tableOrders[number];
  /** Of the cell that was selected, with selectCells. */
  readonly column: number;
  /** Of a column that was resized. */
  readonly width: number;
}

/** A language as far as its colors go: lists of words and marks with spaces between, and pairs of what opens and what
 * closes. */
export interface CodeLanguage {
  /** What it is called, in any case: "c h". */
  readonly names: Utf8;
  readonly keywords?: Utf8;
  readonly types?: Utf8;
  readonly constants?: Utf8;
  /** What begins a comment that ends with its line. */
  readonly comments?: Utf8;
  readonly commentPairs?: Utf8;
  /** Pairs around a string of one line, in which a backslash takes the next character with it. */
  readonly strings?: Utf8;
  /** The same over many lines. */
  readonly longStrings?: Utf8;
  /** Over many lines, and a backslash is only itself. */
  readonly rawStrings?: Utf8;
  /** Marks around one character. */
  readonly characters?: Utf8;
  /** A word right after one of these is a name: "@" or "$". */
  readonly marks?: Utf8;
  readonly nestedComments?: boolean;
  readonly capitalTypes?: boolean;
  /** A string before a colon is a name. */
  readonly keys?: boolean;
  readonly anyCase?: boolean;
}

/** The colors of code. What is left out has the stock color. */
export interface CodeStyle {
  readonly plain?: Color;
  readonly comment?: Color;
  readonly keyword?: Color;
  readonly type?: Color;
  readonly constant?: Color;
  readonly string?: Color;
  readonly number?: Color;
  readonly name?: Color;
  readonly function?: Color;
  readonly background?: Color;
  readonly numbers?: Color;
  readonly ambiguousWidth?: 1 | 2;
  readonly emojiWidth?: 1 | 2;
}

export interface CodeOptions {
  readonly text: Utf8;
  /** Plain text without it. A name that nobody has is refused. */
  readonly language?: Utf8;
  /** Yours, asked before the stock ones. */
  readonly languages?: readonly CodeLanguage[];
  readonly style?: CodeStyle;
  /** A line that is too long goes on in the next row. Otherwise it ends in an ellipsis. */
  readonly wrap?: boolean;
  readonly numbers?: boolean;
  readonly firstNumber?: number;
  readonly tabStop?: number;
  readonly maxBytes?: number;
}

/** The colors of Markdown. What is left out has the stock color; without a background, what is there stays. */
export interface MarkdownStyle {
  readonly text?: Color;
  readonly marks?: Color;
  /** Up to six, from the largest heading down. */
  readonly headings?: readonly Color[];
  readonly strong?: Color;
  readonly emphasis?: Color;
  readonly strike?: Color;
  readonly link?: Color;
  readonly code?: Color;
  readonly codeBackground?: Color;
  readonly background?: Color;
  readonly blocks?: CodeStyle;
  readonly ambiguousWidth?: 1 | 2;
  readonly emojiWidth?: 1 | 2;
}

export interface MarkdownOptions {
  readonly text?: Utf8;
  /** More of it is on its way: what is begun at its end is shown as if it were finished. */
  readonly open?: boolean;
  readonly style?: MarkdownStyle;
  readonly languages?: readonly CodeLanguage[];
  /** - + | in place of bullets, lines and bars. */
  readonly ascii?: boolean;
  readonly tabStop?: number;
  readonly maxBytes?: number;
  readonly maxDepth?: number;
  readonly maxColumns?: number;
  /** Emphasis as colors alone: nothing bold, slanted, underlined or struck. */
  readonly plain?: boolean;
}

/** How much text has come, in how many blocks. */
export interface MarkdownView {
  readonly bytes: number;
  readonly blocks: number;
  readonly open: boolean;
}

export interface TableView {
  readonly state: TableState;
  readonly firstRow: number;
  readonly visibleRows: number;
  /** How many there are now. */
  readonly rows: number;
  /** The rows of the source are still being put in order: they stand as before. */
  readonly sorting: boolean;
}

export interface ProgressOptions {
  readonly value: number;
  readonly maximum: number;
  readonly filled: Style;
  readonly remaining: Style;
  readonly vertical?: boolean;
  /** Fill from the far end. */
  readonly reversed?: boolean;
  /** The ASCII '-' and '#' bar. */
  readonly ascii?: boolean;
  /** The boundary cell's coverage steps; the stock ramp is eighth blocks. */
  readonly ramp?: GlyphRamp;
}

export interface CursorOptions {
  readonly style: Style;
  readonly phaseUs?: bigint;
  readonly visible: boolean;
  /** The cursor glyph; the stock glyph is a full block. */
  readonly glyph?: Glyph;
}

export interface WaitOptions {
  readonly style: Style;
  readonly phaseUs?: bigint;
  readonly ascii?: boolean;
  /** Up to eight frames, one per phase. Offset and step are unused. */
  readonly frames?: GlyphPattern;
  /** Any number of frames, one grapheme cluster each; takes precedence over frames. */
  readonly sequence?: Utf8;
  /** With a positive inkAlpha, mix this ink over the cell beneath instead of the style colors. */
  readonly ink?: Color;
  readonly inkAlpha?: number;
}

export interface ScrollbarOptions {
  readonly content: number;
  readonly viewport: number;
  readonly offset: number;
  readonly thumb: Style;
  readonly track: Style;
  readonly vertical?: boolean;
  /** The ASCII '.', '#' and focused '@' strokes. */
  readonly ascii?: boolean;
  readonly thumbGlyph?: Glyph;
  readonly trackGlyph?: Glyph;
  readonly focusedThumbGlyph?: Glyph;
  readonly focusedTrackGlyph?: Glyph;
}

export interface PanelOptions {
  readonly fill?: Color;
  readonly padding?: { readonly left?: number; readonly top?: number; readonly right?: number; readonly bottom?: number };
  readonly framed?: boolean;
  readonly ascii?: boolean;
  readonly border?: Style;
  readonly title?: Utf8;
  readonly titleStyle?: Style;
  /** Frame strokes: a preset or single strokes. The stock frame is light square corners. */
  readonly glyphs?: BorderGlyphs;
  /** Drawn over the fill and beneath the frame; sees every cell already drawn under the panel. */
  readonly background?: CellShade;
  /** Columns from the frame's left edge to the title; zero is one. */
  readonly titleInset?: number;
}

export interface ViewportOptions {
  readonly scrollColumns?: boolean;
  readonly scrollRows?: boolean;
  readonly requested?: Size;
}

export interface ViewportState {
  readonly placed: boolean;
  readonly child?: Node;
  readonly viewport: Size;
  readonly content: Size;
  readonly effective: Size;
}

const windowModes = ["normal", "minimized", "maximized"] as const;
const windowDocks = ["float", "left", "right", "top", "bottom"] as const;

export interface WindowPlacement {
  readonly floating: Bounds;
  readonly mode?: typeof windowModes[number];
  readonly dock?: typeof windowDocks[number];
  readonly dockExtent?: number;
}

export interface WindowOptions {
  readonly placement?: WindowPlacement;
  readonly panel?: PanelOptions;
  readonly title?: Utf8;
  readonly disableDrag?: boolean;
  readonly disableResize?: boolean;
}

export interface WindowAnimation {
  readonly destination: Bounds;
  readonly startUs: bigint;
  readonly durationUs: bigint;
  readonly easing?: typeof Easing[keyof typeof Easing];
}

export interface WindowState {
  readonly requested: WindowPlacement;
  readonly published: Geometry;
  readonly animating: boolean;
}

/** Why a publish changed every cell, or "partial" when only its rectangles changed; by the number of their
 * ARGAND_DAMAGE_ constant. */
export const damageReasons = ["partial", "first", "resize", "layout", "unnamed", "explicit", "postProcess", "motion", "glyphs",
  "colors", "hook", "overlap", "beneath", "many", "replan", "gap"] as const;
export type DamageReason = typeof damageReasons[number];
/** What a publish changed. With "partial" every cell outside `rects` is the generation before's; with any other reason
 * every cell may differ. */
export interface Damage {
  readonly generation: bigint;
  readonly reason: DamageReason;
  readonly rects: readonly Bounds[];
}

const plotKinds = ["bars", "pie", "donut", "scatter", "line", "edges"] as const;

/** A set of characters that fitCell may choose from; finest is every set but the octants, which many fonts lack. Half
 * blocks and Braille are for fitCellFor and a gradient. */
export type CellGlyphs = "quadrants" | "sextants" | "octants" | "eighths" | "wedges" | "finest" | "shapes" | "shades" | "shapesSextants" | "glow" |
  "halfBlocks" | "braille";

export interface CanvasPixel {
  readonly color: Color;
  readonly owner: bigint;
  readonly covered: boolean;
  /** Draw order: the canvas numbers each sample write from one. */
  readonly stamp?: bigint;
}

/** A sampling mode with the rule that combines the colors behind one cell. */
export interface SampleOptions {
  readonly mode: GlyphStyle;
  readonly average?: SampleAverage;
}

export interface CanvasRenderOptions {
  readonly sample: GlyphStyle | SampleOptions;
  /** Contrast counts only covered samples that differ from the canvas background. */
  readonly coverage?: "geometric" | "contrast";
}

export interface FragmentBlend {
  readonly sample: Point;
  readonly backdrop: Color;
  readonly source: Color;
  readonly depth: number;
  readonly storedDepth: number;
  readonly opacity: number;
  readonly opacityScale: number;
}

/** Omitted members are the zero rule: nearer is smaller, composite by ink alpha, always write depth. */
export interface DepthRule {
  readonly compare?: "less" | "lessEqual" | "greater" | "greaterEqual" | "always";
  /** "stock" composites ink through its compositor; any other rounding mixes by opacity over opacityScale. */
  readonly mix?: MixRounding;
  readonly opacityScale?: number;
  readonly writeThreshold?: number;
  /** Replace the mix and return the new sample color. */
  blend?(fragment: FragmentBlend): Color;
}

export interface CanvasFragment {
  readonly sample: Point;
  readonly depth: number;
  readonly ink: CanvasInk;
  /** Numerator over the rule's opacityScale. */
  readonly opacity?: number;
}

export interface CanvasInk {
  readonly color: Color;
  readonly owner?: bigint;
  readonly composite?: CompositeOptions;
}

export interface SampledCell {
  readonly glyph: string;
  readonly style: Style;
  readonly owner: bigint;
}

export interface Canvas {
  /** Dimensions in samples. Each output cell covers up to two by four samples. */
  readonly size: Size;
  clear(background: Color): void;
  pixel(at: Point): CanvasPixel;
  point(at: Point, ink: CanvasInk): void;
  line(from: Point, to: Point, ink: CanvasInk): void;
  triangle(a: Point, b: Point, c: Point, ink: CanvasInk): void;
  fill(bounds: Bounds, ink: CanvasInk): void;
  border(bounds: Bounds, ink: CanvasInk): void;
  render(mode: GlyphStyle | CanvasRenderOptions): OffscreenFrame;
  /** A line under a sample-choice rule. */
  lineWith(from: Point, to: Point, ink: CanvasInk, rule: LineRule): void;
  /** Give the canvas a depth plane if needed and set every sample to depth. */
  depthClear(depth: number): void;
  /** WRONG_PHASE until the canvas has a depth plane. */
  depth(at: Point): number;
  /** Draw one sample through a depth test, a mix and a conditional depth write. Returns whether it drew. */
  fragment(fragment: CanvasFragment, rule?: DepthRule): boolean;
  /** Reduce the tile of one cell without building a frame. */
  cell(at: Point, options: CanvasRenderOptions): SampledCell;
  close(): void;
}

export interface PlotDatum {
  readonly x: number;
  readonly y: number;
  readonly color?: Color;
}

export interface PlotDomain {
  readonly min: number;
  readonly max: number;
}

export interface PlotBounds {
  readonly x: PlotDomain;
  readonly y: PlotDomain;
}

export interface PlotViewport {
  readonly domain: PlotBounds;
  readonly cells: Bounds;
  readonly cellAspect?: number;
  readonly equalUnits?: boolean;
}

export interface PlotSegment {
  readonly first: Point;
  readonly last: Point;
}

export interface PlotReveal {
  readonly startUs?: bigint;
  readonly durationUs: bigint;
  readonly easing?: typeof Easing[keyof typeof Easing];
  /** A wipe uncovers from the leading edge; grow raises bars from the baseline. */
  readonly style?: "wipe" | "grow";
}

/** A paint sampled at each lit sample's center, replacing the datum ink. Kept for the life of the options. */
export interface PlotSamplePaint {
  readonly paint: PaintSource;
  /** The node's upper left in paint coordinates, in cells. */
  readonly origin?: Point;
  readonly index?: number;
  readonly repaintUs?: bigint;
}

export interface PlotOptions {
  readonly kind: typeof plotKinds[number];
  readonly data: readonly PlotDatum[];
  readonly dataLimit?: number;
  readonly sampleStride?: number;
  readonly domain?: PlotBounds;
  readonly autoX?: boolean;
  readonly autoY?: boolean;
  readonly baseline?: number;
  readonly holeRatio?: number;
  readonly cellAspect?: number;
  readonly ascii?: boolean;
  readonly equalUnits?: boolean;
  readonly sampleColors?: boolean;
  readonly sampling?: GlyphStyle;
  readonly reveal?: PlotReveal;
  readonly preferred?: Size;
  readonly foreground?: Color;
  readonly background?: Color;
  /** Bars: the centered fraction of a slot each bar covers, in (0, 1]; zero selects 0.8. */
  readonly barFill?: number;
  /** Bars: sample columns cut from the trailing edge of a wider bar. */
  readonly barGap?: number;
  /** Bars: whole-sample slots packed from the leading edge. */
  readonly barSnap?: boolean;
  /** Bars run left to right from the baseline in slots stacked from the top. */
  readonly barHorizontal?: boolean;
  /** Pie and donut: where the first slice begins, clockwise from twelve o'clock. */
  readonly startDegrees?: number;
  /** The arc the slices share; zero selects 360. */
  readonly sweepDegrees?: number;
  /** The arc drawn from the start; zero draws the whole sweep. */
  readonly visibleDegrees?: number;
  readonly counterclockwise?: boolean;
  /** Sample columns cut from the outer radius. */
  readonly rimInset?: number;
  /** Outer radius in sample columns about center; zero fits the box. */
  readonly radius?: number;
  /** With a radius: the circle's center in cells from the upper left. */
  readonly center?: Point;
  /** The turn in [0, 1) of a sample at this offset from the center, x right and y down. */
  readonly turn?: (offset: Point) => number;
  /** Map the domain onto sample centers. */
  readonly sampleCenters?: boolean;
  readonly marker?: "point" | "plus";
  readonly average?: SampleAverage;
  readonly lineRule?: LineRule;
  readonly ground?: PlotGround;
  readonly cellRule?: CellRule;
  readonly ink?: PlotInk;
  readonly samplePaint?: PlotSamplePaint;
}

export interface DigitsOptions {
  readonly value: bigint;
  readonly fractionalDigits?: number;
  readonly ascii?: boolean;
  readonly foreground?: Color;
  readonly background?: Color;
  readonly face?: "strokes" | "segments" | "blocks" | "cells";
  /** Pad the whole part with leading zeros, up to 19. */
  readonly minimumDigits?: number;
  /** Strokes face: the cell glyph. Blocks face: the vertical stroke. */
  readonly glyph?: Glyph;
  /** Segments face: thickness in samples, less where it would close the digit; zero selects 2, and more in large digits. */
  readonly stroke?: number;
  readonly sampling?: GlyphStyle;
  readonly average?: SampleAverage;
  /** Segments and blocks faces. */
  readonly ink?: DigitsInk;
  /** Draw these characters instead of the value, one slot per byte, at most 40. */
  readonly text?: Utf8;
  /** Strokes and blocks faces: each face cell covers scale by scale cells. */
  readonly scale?: number;
  /** Blocks face: the lower- and upper-half strokes. */
  readonly lowGlyph?: Glyph;
  readonly highGlyph?: Glyph;
  /** Cells face. */
  readonly cells?: DigitsCellFace;
  /** Segments face: a wipe from the left. */
  readonly reveal?: PlotReveal;
  readonly ground?: PlotGround;
  readonly cellRule?: CellRule;
  readonly samplePaint?: PlotSamplePaint;
  /** How digits meet a box that is not of their size. keep: in proportion; segments as large as fit, the other faces at
   * their scale or a smaller one, and plain text where no shape fits. grow: the other faces take the largest scale that fits, too.
   * fill: segments are stretched over the whole box, and the other faces are cut off. */
  readonly fit?: "keep" | "grow" | "fill";
  /** Where they stand in what is left over. auto: the middle for segments, for grow and for what had to become smaller,
   * else the start. */
  readonly across?: "auto" | "start" | "middle" | "end";
  readonly down?: "auto" | "start" | "middle" | "end";
}

/**
 * A mounted view of one mesh. Omitted members keep argand_model_view_options: braille sampling, a light that
 * follows the camera from its upper left and a three-quarter orbit that fits the mesh bounds.
 * The view keeps the mesh alive until the node is removed or set again, even if the mesh is closed.
 */
export interface ModelViewOptions {
  readonly mesh: SpatialMesh;
  readonly preferred?: Size;
  readonly transform?: SpatialTransform;
  readonly tint?: Color;
  readonly background?: Color;
  /** Edge and point color for the wire and point modes. */
  readonly wire?: Color;
  readonly draw?: "faces" | "wire" | "facesAndWire" | "points";
  /** A fixed camera with its projection instead of the fitted orbit. */
  readonly camera?: { readonly pose: SpatialCamera; readonly projection: SpatialProjection };
  readonly orthographic?: boolean;
  readonly azimuth?: number;
  readonly elevation?: number;
  readonly distance?: number;
  readonly fieldOfView?: number;
  readonly turnPerSecond?: number;
  readonly frameUs?: bigint;
  /** Flat light; a zero direction leaves colors unlit. */
  readonly light?: SpatialLight;
  readonly pointRadius?: number;
  readonly sample?: SpatialCellSampling;
  readonly lines?: readonly SpatialLines[];
  readonly points?: readonly SpatialPoints[];
  readonly layers?: number;
  readonly composite?: CompositeOptions;
  readonly shade?: SpatialShade;
  readonly mirror?: ModelMirror;
}

/**
 * A surface that shows the stars of the backdrop the model stands in. It follows them by itself as they
 * twinkle, drift and turn.
 */
export interface ModelMirror {
  /** 0 to 1: how much of the surface is mirror. Zero reflects nothing. */
  readonly strength: number;
  /** The backdrop to reflect, wherever it is in the tree. Without one, the nearest beneath the model. */
  readonly backdrop?: Node;
}

/** A color mixed in at alpha. */
export interface Tint {
  readonly color: Color;
  readonly alpha: number;
}

/** A translucent region that shows posted messages. Omitted members are zero: stock text, no fill or frame. */
export interface StatusAreaOptions {
  readonly fill?: Tint;
  readonly framed?: boolean;
  readonly border?: BorderGlyphs;
  readonly borderInk?: Tint;
  readonly padding?: number;
  readonly margin?: number;
  readonly layout?: "ordered" | "queue" | "direct";
  /** Cells per second. */
  readonly speedX?: number;
  readonly speedY?: number;
  readonly fadeUs?: bigint;
  readonly gapUs?: bigint;
  readonly hideEmpty?: boolean;
  readonly text?: Tint;
  /** Override one glyph's ink: message identity, cluster index, node-local cell, time and the ink as given. */
  ink?(message: bigint, cluster: number, cell: Point, now: bigint, ink: Tint): Tint | undefined | void;
  /** The messages the area keeps, finished ones too (a full area forgets the oldest finished one); absent or zero: 48. */
  readonly maxMessages?: number;
  /** The actions a message takes; absent or zero: 4. */
  readonly maxActions?: number;
  /** The bytes of a message's key; absent or zero: 63. */
  readonly maxKeyBytes?: number;
}

export interface StatusAction {
  readonly id: bigint;
  readonly label: Utf8;
  readonly value?: number;
  readonly dismiss?: boolean;
}

export interface StatusMessage {
  /** Omit to take the next free identity. */
  readonly id?: bigint;
  readonly text: Utf8;
  readonly key?: Utf8;
  readonly mode?: "static" | "horizontal" | "vertical" | "fade" | "pop" | "horizontalFade" | "verticalFade";
  readonly priority?: number;
  readonly readyUs?: bigint;
  /** Zero or omission never expires. */
  readonly durationUs?: bigint;
  readonly dwellPerClusterUs?: bigint;
  readonly minDurationUs?: bigint;
  readonly maxDurationUs?: bigint;
  readonly position?: Point;
  readonly coalesce?: "none" | "count" | "replaceQueued";
  readonly important?: boolean;
  readonly actions?: readonly StatusAction[];
}

export interface StatusRecord {
  readonly id: bigint;
  readonly state: "queued" | "shown" | "expired" | "dismissed";
  readonly shownAt: bigint;
  readonly durationUs: bigint;
  readonly occurrences: number;
  readonly replacements: number;
  readonly important: boolean;
  readonly acknowledged: boolean;
}

/**
 * Where a popover stands: beside `anchor`, a node inside its stack, or with none beside `at`, a stack-local
 * rectangle or point. `size` is its content's, a zero dimension taking the content's own; `side` is the side wanted
 * (below when absent) and `align` lines it up with the anchor's start, middle or end. A press outside asks for it to
 * close unless it `stay`s.
 */
export interface PopoverOptions {
  readonly anchor?: Node;
  readonly at?: Bounds;
  readonly size?: Size;
  readonly side?: typeof placeSides[number];
  readonly align?: typeof placeAligns[number];
  readonly stay?: boolean;
}

/** `gap` cells stay free between two pins; with `crowd` they may cover each other. */
export interface PinsOptions {
  readonly gap?: number;
  readonly crowd?: boolean;
}

/**
 * What a pin is tied to and how it stands there. `point` is in the space of a model's vertices, with `world` in the world,
 * and of a graph scene in its world; with `node` the pin stands beside that node's card. The highest `rank` has the first
 * choice of a place, `through` shows a pin also where something is in front of its point, and `over` lays its middle on
 * the point.
 */
export interface Pin {
  readonly point?: Vec3;
  readonly node?: bigint;
  readonly world?: boolean;
  readonly rank?: number;
  readonly through?: boolean;
  readonly over?: boolean;
  readonly side?: typeof placeSides[number];
  readonly align?: typeof placeAligns[number];
}

export const pinStates = ["nowhere", "shown", "outside", "behind", "crowded"] as const;

/** What became of a pin in the last publication; `at`, in the cells of the pins node, and `side` when it is shown. */
export interface PinReport {
  readonly state: typeof pinStates[number];
  readonly at?: Bounds;
  readonly side?: typeof placeSides[number];
  readonly depth: number;
}

export interface ModalLayerOptions {
  /** Stack-local content rectangle; omission or a zero size fills the stack. */
  readonly bounds?: Bounds;
  /** Escape asks a dismissible layer to close with a modal-dismiss intent. */
  readonly dismissible?: boolean;
  /** Drawn over everything beneath the layer, such as a dim. */
  readonly backdrop?: CellShade;
}

/** A prompt over a borrowed editor, which the node keeps alive. Omitted look members keep the stock prompt. */
export interface PromptOptions extends PromptLook {
  readonly editor: Editor;
  /** A key map, or "stock" for argand_editor_stock_keys. Omitted enables no key commands. */
  readonly keys?: EditorKeyMap | "stock";
  /** A modal editor over the same editor takes key, text and paste input. */
  readonly modal?: ModalEditor;
}

/** Host storage for the callbacks and borrowed records of a mount's options. */
interface OptionCallbacks {
  readonly runtime: Runtime;
  readonly host: HookHost;
  keep(registration: Registration): void;
}

const particleRecipes = ["burst", "nova", "glitter", "rain", "snow", "embers", "leaves", "sparks", "firework"] as const;

export type ParticleRecipe = typeof particleRecipes[number];

export interface ParticleEffectOptions {
  readonly recipe: ParticleRecipe;
  readonly seed?: bigint;
  readonly stream?: bigint;
  readonly startUs?: bigint;
  readonly preferred?: Size;
}

export interface ParticleEffectMotion {
  readonly radial: boolean;
  readonly directionTurns: number;
  readonly sweepTurns: number;
  readonly speedMin: number;
  readonly speedMax: number;
  readonly swayAmplitude: Point;
  readonly swayPeriodUs: bigint;
  readonly glitterPeriodUs: bigint;
  readonly glitterMinAlpha: number;
}

export interface ParticleEffect {
  readonly view: ParticleViewOptions;
  readonly motion: ParticleEffectMotion;
}

export interface ParticleRange { readonly min: Point; readonly max: Point }

export interface ParticleEmitterOptions {
  readonly seed?: bigint;
  readonly stream?: bigint;
  readonly startUs?: bigint;
  readonly periodUs?: bigint;
  readonly emissionLimit?: bigint;
  readonly birthsPerTick?: number;
  readonly capacity?: number;
  readonly lifetimeMinUs?: bigint;
  readonly lifetimeMaxUs?: bigint;
  readonly origin?: ParticleRange;
  readonly velocity?: ParticleRange;
  readonly acceleration?: Point;
  readonly birthColor?: Color;
  readonly endColor?: Color;
  readonly colorEasing?: typeof Easing[keyof typeof Easing];
  /** The most birthsPerTick may be; absent or zero: 4096. */
  readonly maxBirthsPerTick?: number;
  /** The most capacity may be; absent or zero: 4096. */
  readonly maxCapacity?: number;
}

export interface ParticleSample {
  readonly id: bigint;
  readonly bornUs: bigint;
  readonly ageUs: bigint;
  readonly lifetimeUs: bigint;
  readonly progress: number;
  readonly position: Point;
  readonly velocity: Point;
  readonly color: Color;
}

/** maxSamples is the most samples may be; absent or zero: 16. */
export interface ParticleTrailOptions { readonly spacingUs: bigint; readonly samples: number; readonly maxSamples?: number }

export interface ParticlePaintOptions {
  readonly glyph?: Utf8;
  readonly width?: WidthPolicy;
  readonly trail?: ParticleTrailOptions;
  readonly trailOpacity?: number;
  /** The most bytes in glyph; absent or zero: 128. */
  readonly maxGlyphBytes?: number;
}

export interface ParticleViewOptions {
  readonly emitter?: ParticleEmitterOptions;
  readonly paint?: ParticlePaintOptions;
  readonly preferred?: Size;
  readonly frameIntervalUs?: bigint;
}

export interface VisualBranchOptions {
  readonly seed?: bigint;
  readonly stream?: bigint;
  readonly start?: Point;
  readonly end?: Point;
  readonly trunkSegments?: number;
  readonly branchCount?: number;
  readonly branchSegments?: number;
  readonly jitterCells?: number;
  readonly branchReachCells?: number;
  readonly startUs?: bigint;
  readonly lifetimeUs?: bigint;
  readonly revealUs?: bigint;
  readonly flickerUs?: bigint;
  readonly color?: Color;
  readonly flickerMinAlpha?: number;
  /** The most segments, trunk and branches together; absent or zero: 256. */
  readonly maxSegments?: number;
}

export const VisualBranchNoParent = 0xffffffff;

export interface VisualBranchSegment {
  readonly id: number;
  readonly parentId: number;
  readonly start: Point;
  readonly end: Point;
  readonly color: Color;
}

export interface ParticleEmitter {
  sample(now: bigint): readonly ParticleSample[];
  particle(id: bigint, now: bigint): ParticleSample | undefined;
  trail(id: bigint, now: bigint, options: ParticleTrailOptions): readonly ParticleSample[];
  deadline(now: bigint, motion?: Motion, frameIntervalUs?: bigint): bigint | undefined;
  close(): void;
}

export type BoxKind = "row" | "column" | "stack";
export type BoxAlign = "start" | "center" | "end";

export interface BoxItem {
  readonly columns?: Extent;
  readonly rows?: Extent;
  readonly growColumns?: boolean;
  readonly growRows?: boolean;
}

export interface BoxLayout {
  readonly kind?: BoxKind;
  readonly padding?: { readonly left?: number; readonly top?: number; readonly right?: number; readonly bottom?: number };
  readonly gap?: number;
  readonly horizontal?: BoxAlign;
  readonly vertical?: BoxAlign;
  readonly fallback?: BoxItem;
  readonly items?: readonly BoxItem[];
  /** Shift every child; content placed before the box is clipped to it. */
  readonly offset?: Point;
}

export interface RuleOptions {
  readonly vertical?: boolean;
  readonly ascii?: boolean;
  readonly style?: Style;
  /** Glyphs repeated along the rule; a step makes them travel. */
  readonly pattern?: GlyphPattern;
}

export type Motion = "full" | "reduced";
export type Invalidation = "none" | "paint" | "layout";

export interface Bounds {
  readonly origin: Point;
  readonly size: Size;
}

export interface Geometry {
  readonly parent?: Node;
  readonly bounds: Bounds;
  readonly clip: Bounds;
  readonly placed: boolean;
  readonly enabled: boolean;
}

export const Property = Object.freeze({ text: 1, value: 2, checked: 3, selected: 4,
  offset: 5, foreground: 6, background: 7 } as const);

export type PropertyValue =
  | { readonly kind: "bool"; readonly value: boolean }
  | { readonly kind: "signed"; readonly value: bigint }
  | { readonly kind: "unsigned"; readonly value: bigint }
  | { readonly kind: "real"; readonly value: number }
  | { readonly kind: "text"; readonly value: string }
  | { readonly kind: "color"; readonly value: Color };

/** Byte offsets into the original counted UTF-8 source. */
export interface ByteSpan {
  readonly begin: number;
  readonly end: number;
}

export interface StyleElement {
  readonly role?: bigint;
  readonly region?: bigint;
  readonly states?: bigint;
}

export interface StyleCondition {
  readonly role?: bigint;
  readonly region?: bigint;
  readonly require?: bigint;
  readonly forbid?: bigint;
}

export interface StyleSelector {
  readonly subject?: StyleCondition;
  readonly ancestor?: StyleCondition;
  readonly relation?: "self" | "parent" | "ancestor";
  readonly textRegion?: bigint;
  readonly clusterId?: bigint;
  readonly bytes?: ByteSpan;
  /** Inclusive Unicode scalar bounds. */
  readonly characters?: { readonly first: number; readonly last: number };
}

export interface StyleRule {
  readonly selector?: StyleSelector;
  readonly property: number;
  readonly value: PropertyValue;
  readonly override?: boolean;
}

export interface StyleSheet {
  /** Release the sheet after any admitted operation has finished. */
  close(): void;
}

export interface StylePath {
  readonly element?: StyleElement;
  /** Immediate parent first. */
  readonly ancestors?: readonly StyleElement[];
}

export interface StyleRegion {
  readonly tag: bigint;
  readonly bytes: ByteSpan;
}

export interface StyleSubject {
  readonly path?: StylePath;
  readonly source?: Utf8;
  readonly text?: ByteSpan;
  readonly clusterId?: bigint;
  readonly regions?: readonly StyleRegion[];
}

export interface StyleMount {
  readonly node: Node;
  readonly element: StyleElement;
}

export interface TextStyles {
  readonly sheets: readonly StyleSheet[];
  readonly path?: StylePath;
  readonly regions?: readonly StyleRegion[];
}

export interface PropertyRef {
  readonly node: Node;
  readonly id: number;
}

export interface PropertyInfo {
  readonly id: number;
  readonly kind: PropertyValue["kind"];
  readonly writable: boolean;
  readonly invalidation: Invalidation;
}

export interface PropertyPreparation {
  readonly prepared: unknown;
}

export interface PropertyDescriptor {
  readonly id: number;
  readonly kind: PropertyValue["kind"];
  readonly invalidation?: Invalidation;
  readonly read: () => PropertyValue | number;
  /** Return an opaque preparation, a native result, or no preparation. */
  readonly prepare?: (value: PropertyValue) => PropertyPreparation | number | undefined;
  /** Commit when commit is true. Otherwise discard any prepared resources. */
  readonly finish?: (value: PropertyValue, prepared: unknown, commit: boolean) => void;
}

export interface PropertyAssignment {
  readonly property: PropertyRef;
  readonly value: PropertyValue;
}

export const StateSchemaVersion = 1;

/** An immutable, encoded property list that can outlive its source tree. */
export interface StateSnapshot {
  /** Each read returns an independent copy of the versioned binary encoding. */
  readonly bytes: Uint8Array;
  close(): void;
}

export type BindingCompute = (inputs: readonly PropertyValue[]) => PropertyValue | number;

export type BindingValue =
  | { readonly kind: PropertyValue["kind"]; readonly source: "input" }
  | { readonly kind: PropertyValue["kind"]; readonly source: "property"; readonly property: PropertyRef }
  | { readonly kind: PropertyValue["kind"]; readonly source: "computed";
      readonly dependencies: readonly number[]; readonly compute: BindingCompute };

export interface BindingTarget {
  readonly property: PropertyRef;
  readonly value: number;
}

export interface BindingGraph {
  /** Supply inputs in declaration order and atomically commit all targets. */
  apply(inputs: readonly PropertyValue[]): void;
  /** Release the graph and its compute functions, including after tree close. */
  close(): void;
}

export interface ScheduleLimits {
  readonly batches: number;
  readonly subscriptions: number;
}

export interface ScheduleRun {
  readonly attempted: number;
  readonly failed: bigint;
}

/** An admitted run consumed the failed batch represented in report. */
/** A refused scene command, advance, render or restore, with the scene's "where: why" explanation. */
export class SceneError extends NativeError {
  constructor(code: number, nativeName: string | null, public readonly explanation: string) {
    super(code, nativeName);
    this.name = "SceneError";
    if (explanation) this.message = `${nativeName ?? "unknown Argand result"} (${code}): ${explanation}`;
  }
}

export class ScheduleError extends NativeError {
  constructor(cause: NativeError, public readonly report: ScheduleRun) {
    super(cause.code, cause.nativeName);
    this.name = "ScheduleError";
  }
}

export interface Extent {
  readonly min: number;
  readonly max?: number;
}

export interface Constraints {
  readonly columns: Extent;
  readonly rows: Extent;
}

export interface Measure {
  readonly childCount: number;
  child(index: number, constraints: Constraints): Size;
}

export interface Layout {
  readonly childCount: number;
  childSize(index: number): Size;
  place(index: number, bounds: Bounds, depth?: number): void;
  placeClipped(index: number, bounds: Bounds, clip: Bounds, depth?: number): void;
}

export interface Paint {
  /** Paintable rectangle in component-local coordinates. */
  readonly clip: Bounds;
  eraseGlyph(at: Point): void;
  /** What is written from here on leads to an address, until the next call; "" ends it. Printable ASCII without spaces.
   * It ends with this paint. */
  link(address: Utf8): void;
  /** What is written from here on has these Letters, however it is written, until the next call; zero is plain again.
   * It ends with this paint. */
  letters(letters: number): void;
  /** Say that there is something to click, for Tab to come to. It holds until the node is painted again. */
  stop(stop: FocusStop): void;
  /** Paint a picture over bounds. Where it is clear, what is beneath stays. */
  picture(bounds: Bounds, picture: Picture, paint?: PicturePaint): void;
  glyph(at: Point, value: Utf8, columns: number, style: Style): void;
  fill(bounds: Bounds, color: Color): void;
  /** Paint a layout into this component's clip, using its mounted owner. */
  paintText(at: Point, layout: TextLayout, options: TextPaintOptions): void;
  paintStyledText(at: Point, layout: TextLayout, options: TextPaintOptions, styles: TextStyles): void;
  paintTextEffect(at: Point, layout: TextLayout, options: TextPaintOptions, effect: TextEffect): void;
  /** Sample field backgrounds at cell centers inside this mount's clip. */
  drawField(bounds: Bounds, field: Field, ink: FieldInk, now: bigint, motion?: Motion): void;
  /** Draw the emitter through this mount's local clip and owner. */
  drawParticles(emitter: ParticleEmitter, now: bigint, options?: ParticlePaintOptions, motion?: Motion): void;
  /** Draw sampled branch segments through this mount's local clip and owner. */
  drawVisualBranch(options: VisualBranchOptions, now: bigint, glyph: Utf8, width?: WidthPolicy, motion?: Motion): void;
  /** Project published frames into this component's paint clip. */
  projectPanels(layers: readonly PanelLayer[]): void;
  /** Draw the samples through this mount's clip and owner. */
  paintRaster(raster: SpatialRaster, origin: Point, mode: SpatialCellSampling): void;
  /** Rewrite every cell of a local region from what is already drawn there. */
  shade(bounds: Bounds, shade: CellShade): void;
  /** The tree time and motion policy of the latest tick. */
  readonly now: bigint;
  readonly motion: Motion;
}

export interface Update {
  readonly now: bigint;
  readonly elapsed: bigint;
  readonly motion: Motion;
  /** The keys that are down, for the component with the focus and those around it. */
  readonly keys: KeysDown;
}

export interface UpdateReply {
  readonly invalidate?: Invalidation;
  readonly next?: bigint;
}

export const EventKind = Object.freeze({
  key: 0, text: 1, paste: 2, pointerDown: 3, pointerMove: 4, pointerUp: 5, wheel: 6,
  pointerCancel: 7, focusGain: 8, focusLoss: 9, hostCancel: 10, resize: 11,
  copy: 12, cut: 13, selectAll: 14,
} as const);

export const EventPhase = Object.freeze({ preview: 0, target: 1, bubble: 2 } as const);
export type EventPhaseValue = typeof EventPhase[keyof typeof EventPhase];
export type EventKindValue = typeof EventKind[keyof typeof EventKind];

export const KeyState = Object.freeze({ press: 0, repeat: 1, release: 2 } as const);
export const NamedKey = Object.freeze({
  escape: 0x110000, enter: 0x110001, tab: 0x110002, backspace: 0x110003, insert: 0x110004, delete: 0x110005,
  home: 0x110006, end: 0x110007, pageUp: 0x110008, pageDown: 0x110009,
  up: 0x11000a, down: 0x11000b, left: 0x11000c, right: 0x11000d,
  f1: 0x11000e, f2: 0x11000f, f3: 0x110010, f4: 0x110011, f5: 0x110012, f6: 0x110013,
  f7: 0x110014, f8: 0x110015, f9: 0x110016, f10: 0x110017, f11: 0x110018, f12: 0x110019,
} as const);
export const KeyModifier = Object.freeze({
  shift: 1, alt: 1 << 1, control: 1 << 2, super: 1 << 3,
  hyper: 1 << 4, meta: 1 << 5, capsLock: 1 << 6, numLock: 1 << 7,
} as const);

export interface KeyChord {
  readonly code: number;
  readonly modifiers?: number;
}

export interface KeyInput extends KeyChord {
  readonly state?: number;
  /** Where the key is, whatever it types: the key that is there on a US keyboard, in lower case. 0: the host does not know. */
  readonly place?: number;
}

export type Input =
  | { readonly kind: typeof EventKind.key; readonly key: KeyInput; readonly text?: Utf8 }
  | { readonly kind: typeof EventKind.text | typeof EventKind.paste; readonly text: Utf8 }
  | { readonly kind: typeof EventKind.pointerDown | typeof EventKind.pointerMove | typeof EventKind.pointerUp;
      readonly pointer: bigint; readonly at?: Point; readonly button?: number; readonly pressed?: number;
      readonly modifiers?: number } & PointerDeviceInput
  | { readonly kind: typeof EventKind.pointerCancel; readonly pointer: bigint; readonly reason?: number }
  | { readonly kind: typeof EventKind.hostCancel; readonly reason?: number }
  | { readonly kind: typeof EventKind.wheel; readonly at: Point; readonly dx: number; readonly dy: number;
      readonly modifiers?: number;
      /** dx and dy are cells to scroll by, as a finger went, and not notches of a wheel. */ readonly cells?: boolean }
  | { readonly kind: typeof EventKind.resize; readonly size: Size }
  /** What a menu asks of the focus. Consumed when something was selected, or could be. */
  | { readonly kind: typeof EventKind.copy | typeof EventKind.cut | typeof EventKind.selectAll };

export interface DispatchPolicy {
  readonly reserved?: readonly KeyChord[];
  readonly traverseFocus?: boolean;
  /** The copy, cut and select-all keys work where no component uses them. */
  readonly clipboard?: boolean;
}

export interface Delivery {
  readonly admitted: boolean;
  readonly target?: Node;
  readonly reserved: boolean;
  readonly consumed: boolean;
  readonly textDelivered: boolean;
  /** Text was copied or cut: the tree's `copied` has it. */
  readonly copied: boolean;
}

export interface Intent {
  readonly source?: Node;
  readonly kind: number;
  readonly payload: Uint8Array;
}

export interface IntentField {
  readonly id: number;
  readonly value: PropertyValue;
}

/** A copy of the native FIFO item, including a possibly removed source. */
export type EventIntent = Intent & (
  | { readonly payloadKind: "bytes" }
  | { readonly payloadKind: "fields"; readonly fields: readonly IntentField[] }
);

export type IntentReceiver = (owner: Node, intent: EventIntent) => void;

export type ObservedInput = Input | { readonly kind: typeof EventKind.focusGain | typeof EventKind.focusLoss };

const keyboardProtocols = { xterm: 0, kitty: 1 } as const;
// Check the typed array brand across realms without invoking a caller-defined tag.
const typedArrayPrototype = Object.getPrototypeOf(Uint8Array.prototype);
const typedArrayTag = Object.getOwnPropertyDescriptor(typedArrayPrototype, Symbol.toStringTag)!.get!;
const typedArrayLength = Object.getOwnPropertyDescriptor(typedArrayPrototype, "length")!.get!;
const typedArrayOffset = Object.getOwnPropertyDescriptor(typedArrayPrototype, "byteOffset")!.get!;
const typedArrayBuffer = Object.getOwnPropertyDescriptor(typedArrayPrototype, "buffer")!.get!;

export interface InputDecoderOptions {
  readonly escapeDelayUs?: bigint;
  readonly pasteLimit?: number;
  readonly keyboard?: keyof typeof keyboardProtocols;
}

export type InputRead =
  | { readonly status: "pending" | "discarded"; readonly consumed: number }
  | { readonly status: "ready"; readonly consumed: number; readonly at: bigint; readonly input: Input };

/** Allocation failure can report an accepted prefix for the caller to retain. */
export class InputReadError extends NativeError {
  constructor(error: NativeError, public readonly partial: InputRead) {
    super(error.code, error.nativeName);
    this.name = "InputReadError";
  }
}

export interface InputDecoder {
  /** Read at most one record. Advance by consumed, including when it is zero. */
  read(bytes: Uint8Array, now: bigint): InputRead;
  deadline(): bigint | undefined;
  expectCursorReport(expected: boolean): void;
  /** Ask the terminal how it shows pictures. Its answers come in with the input and never become events. */
  askPictures(now: bigint, write: (bytes: Uint8Array) => void): void;
  /** How far the question got; call it after reading, for it may ask again. Once it is answered or silent, the way, the
   * cell and the limits of sixels in pictures are the terminal's; before that, and in all else, they are those given. */
  picturesAnswered(now: bigint, write: (bytes: Uint8Array) => void, pictures?: TerminalPictures):
    { readonly answer: TerminalAnswer; readonly pictures: TerminalPictures };
  cancel(now: bigint, reason: number): Input;
  close(): void;
}

export interface RuleEvent {
  readonly input: ObservedInput;
  readonly at: bigint;
  readonly phase: EventPhaseValue;
  readonly localPosition?: Point;
}

export type EventPredicate = (event: RuleEvent, properties: readonly PropertyValue[]) => boolean | number;
export type EventDerive = (event: RuleEvent, properties: readonly PropertyValue[]) => PropertyValue | number;

export interface EventFieldRule {
  readonly id: number;
  readonly kind: PropertyValue["kind"];
  readonly derive: EventDerive;
}

export interface EventRule {
  readonly event: EventKindValue;
  readonly phase: EventPhaseValue;
  readonly properties?: readonly PropertyRef[];
  readonly predicate?: EventPredicate;
  readonly intentKind: number;
  readonly fields?: readonly EventFieldRule[];
}

export const ControlIntentKind = 0x4e430001;
export const ControlEventKind = Object.freeze({
  activated: 0, itemChanged: 1, checkboxChanged: 2, choiceChanged: 3,
  scrollChanged: 4, editorChanged: 5, editorSubmitted: 6,
} as const);

export interface ControlEvent {
  readonly kind: typeof ControlEventKind[keyof typeof ControlEventKind];
  readonly value: bigint;
}

export class DispatchError extends Error {
  constructor(public readonly cause: unknown, public readonly delivery: Delivery) {
    super(cause instanceof Error ? cause.message : "Argand dispatch failed");
    this.name = "DispatchError";
  }
}

export interface Event {
  readonly kind: number;
  readonly at: bigint;
  readonly input: ObservedInput;
  readonly phase: EventPhaseValue;
  readonly key?: KeyInput;
  /** The keys that are down now. */
  readonly keysDown: KeysDown;
  readonly text?: string;
  readonly localPosition?: Point;
  emit(kind: number, value: Utf8): void;
  emitFields(kind: number, fields: readonly IntentField[]): void;
  applyRules(rules: readonly EventRule[]): number;
  /** Answer a copy or cut event with the text; consume the event too. */
  copy(value: Utf8): void;
  /** Press a key in the tree this component is in, as when a hint was pressed in a tree of its own (Tree.takePressedKey). */
  pressKey(key: KeyInput): void;
  consume(): void;
  invalidate(reason?: Invalidation): void;
  /** Hear this pointer until it is let go. `yields` says whether a finger's press gives way when fingers scroll
   * (`Tree.fingerWheel`): not in the beginning, "two" to two fingers, "one" to one as well. */
  capture(request: "keep" | "take" | "release", yields?: PressYield): void;
  /** Have `update` called at this time if nothing calls it sooner; undefined leaves it as it is. */
  wakeAt(time: bigint | undefined): void;
  requestFocus(): void;
}

export interface Component {
  measure?(context: Measure, limits: Constraints): Size;
  layout?(context: Layout, size: Size): void;
  update?(info: Update): UpdateReply | undefined;
  paint?(context: Paint, size: Size): void;
  event?(event: Event): void;
  dispose?(): void;
}

export interface PanelContentProvider {
  readonly preferred: Size;
  readonly paint: NonNullable<Component["paint"]>;
  readonly update?: Component["update"];
  readonly event?: Component["event"];
  readonly dispose?: Component["dispose"];
}

export interface CallbackFailure {
  readonly phase: keyof Component | "bindingCompute" | "eventPredicate" | "eventDerive" | "intentReceive"
    | "propertyRead" | "propertyPrepare" | "propertyFinish" | HookPhase;
  readonly cause: unknown;
}

export class CallError extends Error {
  constructor(public readonly native: NativeError | null, public readonly callbacks: readonly CallbackFailure[]) {
    super(native ? native.message : "Argand callback failed during the native call");
    this.name = "CallError";
  }
}

/** Receiver failures accompany the number of FIFO items already consumed. */
export class IntentDeliveryError extends CallError {
  constructor(public readonly delivered: number, callbacks: readonly CallbackFailure[]) {
    super(null, callbacks);
    this.name = "IntentDeliveryError";
  }
}

export type ArgandModule = "argand" | "graph" | "spatial" | "simulation";

export interface GraphNode {
  readonly id: bigint;
  readonly pinned?: boolean;
  readonly position?: Point;
}

export interface GraphEdge {
  readonly id: bigint;
  readonly source: bigint;
  readonly target: bigint;
  readonly directed?: boolean;
}

export interface GraphLabel {
  readonly node: bigint;
  readonly text: Utf8;
}

/** How one edge looks and what it says; what is absent is as the view has it. */
export interface GraphEdgeLook {
  readonly edge: bigint;
  /** Of the line and its label. */
  readonly color?: Color;
  /** From 2 on the line is heavy; the heavier edge lies on top. */
  readonly weight?: number;
  readonly label?: Utf8;
  /** The time a light takes from source to target, over and over; absent or zero: none. */
  readonly pulseUs?: bigint;
  /** 0 to 1, how far the light is at time zero. */
  readonly pulsePhase?: number;
  readonly pulseColor?: Color;
}

export interface GraphViewColors {
  readonly node?: Color;
  readonly pinned?: Color;
  readonly edge?: Color;
  readonly selected?: Color;
  readonly background?: Color;
}

export interface GraphSnapshot {
  readonly nodes: ReadonlyArray<Required<GraphNode>>;
  readonly edges: ReadonlyArray<Required<GraphEdge>>;
}

const graphHitKinds = ["none", "node", "edge"] as const;

export interface GraphHit {
  readonly kind: typeof graphHitKinds[number];
  readonly id: bigint;
}

export const GraphSelectionIntent = 0x4e470001;

export interface Graph {
  readonly nodes: readonly GraphNode[];
  readonly edges: readonly GraphEdge[];
  readonly layout?: "layered" | "radial" | "force";
  readonly forceIterations?: number;
  readonly preferred?: Size;
  readonly labels?: readonly GraphLabel[];
  readonly edgeLooks?: readonly GraphEdgeLook[];
  readonly width?: WidthPolicy;
  readonly colors?: GraphViewColors;
  /** The most nodes, edges and force iterations it takes; absent or zero: 512, 4096 and 64. */
  readonly maxNodes?: number;
  readonly maxEdges?: number;
  readonly maxIterations?: number;
  /** The longest label in bytes and in columns; absent or zero: 256 and 24. */
  readonly maxLabelBytes?: number;
  readonly maxLabelColumns?: number;
}

export interface Vec3 {
  readonly x: number;
  readonly y: number;
  readonly z: number;
}

export interface WaterWave {
  readonly amplitude: number;
  readonly cyclesPerX: number;
  readonly cyclesPerZ: number;
  readonly cyclesPerSecond: number;
  readonly phase: number;
}

export interface WaterSample {
  readonly height: number;
  readonly gradientX: number;
  readonly gradientZ: number;
  readonly normal: Vec3;
  readonly verticalVelocity: number;
  readonly laplacian: number;
}

export interface Tree {
  readonly frame: Frame | undefined;
  readonly focus: Node | undefined;
  /** The time of the last tick. A tick to an earlier one is refused. */
  readonly time: bigint;
  readonly nextUpdate: bigint | undefined;
  mountBox(kind: BoxKind, options?: MountOptions, gap?: number): Node;
  mountBoxLayout(layout: BoxLayout, options?: MountOptions): Node;
  setBoxLayout(node: Node, layout: BoxLayout): void;
  mountRule(rule: RuleOptions, options?: MountOptions): Node;
  /** A modal stack: children are the base content; pushed layers cover it, capture pointers and scope focus. */
  mountModalStack(options?: MountOptions): Node;
  /** Mount a prompt; it takes focus input as the editor view does and emits the same control intents. */
  mountPrompt(prompt: PromptOptions, options?: MountOptions): Node;
  setPrompt(node: Node, prompt: PromptOptions): void;
  /** Replace the document and place the caret at a byte offset, as an accepted draft. */
  draftPrompt(node: Node, text: Utf8, caret: number): void;
  /** Move the queued input effect records out, oldest first. */
  promptEffects(node: Node): InputEffect[];
  /** Mount the stock simulation scene (simulation module): it steps on the tree clock and paints its raster. */
  mountSimulationView(view: SimulationViewOptions, options?: MountOptions): Node;
  /** Redefine the simulation, now or as of an earlier time. */
  setSimulationView(node: Node, view: SimulationViewOptions, atUs?: bigint): void;
  /** The simulation's step and time. */
  simulationClock(node: Node): { readonly step: bigint; readonly atUs: bigint };
  simulationParticleCount(node: Node): number;
  /** A leaf that measures to its art and draws it; the cells are copied. */
  mountCellArt(art: CellArt, draw?: CellArtOptions, options?: MountOptions): Node;
  updateCellArt(node: Node, art: CellArt, draw?: CellArtOptions): void;
  /** Mount a picture. A moving one wakes the tree when its frame changes. */
  /** A gradient colors all of its rectangle over what lies beneath. */
  mountGradientFill(fill: GradientFill, options?: MountOptions): Node;
  configureGradientFill(node: Node, fill: GradientFill): void;
  mountGradientText(text: GradientText, options?: MountOptions): Node;
  /** Changes all of it: what is left out is gone. */
  configureGradientText(node: Node, text: GradientText): void;
  mountPicture(view: PictureViewOptions, options?: MountOptions): Node;
  configurePicture(node: Node, view: PictureViewOptions): void;
  /** The pixels of a cell where the tree is shown, so that pictures keep their shape. Zero by zero, as it begins, is
   * unknown and counts as eight by sixteen. */
  cellPixels: Size;
  /** What the terminal shows. A gradient with the target "cell" chooses its characters and colors by it; everything
   * else is drawn as in true color, and the presenter reduces it. A terminal host sets it as it opens. */
  get terminalColors(): Required<TerminalColors>;
  set terminalColors(colors: TerminalColors);
  /** A color chosen by key, press or drag, typed, or taken from a palette. A person's change is an intent of the kind
   * ColorPickerIntent, which decodeColorPickerIntent reads. */
  mountColorPicker(color: PaintColor, picker?: ColorPickerOptions, options?: MountOptions): Node;
  /** Other options, with the color and what the person is doing kept. */
  configureColorPicker(node: Node, picker: ColorPickerOptions): void;
  /** The color in the space it is chosen in. */
  pickedColor(node: Node): PaintColor;
  /** Set another color. No intent follows. */
  setPickedColor(node: Node, color: PaintColor): void;
  /** What every picture of the tree is drawn with: 3D views, simulations, plots, big digits, layers, skies and
   * backgrounds. "asDrawn" leaves each its own sampling. The publish after a change paints every node once. */
  glyphStyle: GlyphStyle;
  /** Show the whole tree through a map, or as it is drawn with undefined. The map stays open while it is shown. */
  setColorMap(map?: ColorMap): void;
  /** Have a node keep its colors under a map, with all that is mounted in it: a swatch, whose color is what it is
   * there to show. */
  setOwnColors(node: Node, own: boolean): void;
  mountStatusArea(area: StatusAreaOptions, options?: MountOptions): Node;
  setStatusArea(node: Node, area: StatusAreaOptions): void;
  /** Post at the latest tree time; returns the message identity. */
  postStatus(node: Node, message: StatusMessage): bigint;
  statusRecord(node: Node, id: bigint): StatusRecord;
  acknowledgeStatus(node: Node, id: bigint): void;
  dismissStatus(node: Node, id: bigint): void;
  /** Push a layer and return it; mount the layer's content as its children. */
  pushModal(stack: Node, layer?: ModalLayerOptions): Node;
  setModalLayer(layer: Node, options: ModalLayerOptions): void;
  /** Remove the top layer if dismissible, or regardless when forced; reports whether one was removed. */
  dismissModal(stack: Node, force?: boolean): boolean;
  clearModal(stack: Node): void;
  modalDepth(stack: Node): number;
  /** The most layers the stack takes; zero restores the stock limit of 8. */
  setModalMaxLayers(stack: Node, most: number): void;
  modalTop(stack: Node): Node | undefined;
  /**
   * Push a popover: a modal layer whose content, mounted as its children, stands beside the anchor on the side that
   * has room. Escape and a press outside it (unless it stays) emit a modal-dismiss intent; answer with dismissModal.
   */
  pushPopover(stack: Node, popover?: PopoverOptions): Node;
  /** Replace a popover's anchor, size, side, alignment and stay. */
  setPopover(popover: Node, options: PopoverOptions): void;
  /** Where the last publication put a popover's content, or undefined when it put it nowhere. */
  popoverPlaced(popover: Node): Placed | undefined;
  /** Mount a view of one mesh (spatial module). */
  mountModelView(view: ModelViewOptions, options?: MountOptions): Node;
  setModelView(node: Node, view: ModelViewOptions): void;
  /** The mesh fragment under a component-local cell of the last painted frame. */
  modelViewHit(node: Node, cell: Point): SpatialCellHit | undefined;
  /** Mount a node that holds a model view or a graph scene and, over it, pins that follow points of it (spatial module). */
  mountPins(pins?: PinsOptions, options?: MountOptions): Node;
  setPins(node: Node, pins: PinsOptions): void;
  /** Put a pin in a pins node; what it holds is mounted with the returned node as parent. */
  mountPin(pins: Node, pin: Pin, options?: Omit<MountOptions, "parent">): Node;
  setPin(node: Node, pin: Pin): void;
  pinReport(node: Node): PinReport;
  /** Run process on every painted frame before it is published; undefined clears it. A thrown cause fails the publish. */
  setPostProcess(process?: (frame: LentFrame, now: bigint, motion: Motion) => void): void;
  /** Install, replace or clear (undefined) the paint hook of one node. */
  setPaintHook(node: Node, hook?: PaintHook): void;
  /** Install a material as the node's paint hook, replacing any hook; undefined clears it. The node keeps the
   * paints, composites and effect lists until it is removed or its hook is replaced. */
  setMaterial(node: Node, material?: Material): void;
  /** Mount a backdrop (spatial module): a leaf that renders data-only layers into its own cells at every paint,
   * at the tree's time. The node keeps the palettes, glyph lists and flight plan until it is removed or set. */
  mountBackdrop(backdrop: BackdropOptions, options?: MountOptions): Node;
  setBackdrop(node: Node, backdrop: BackdropOptions): void;
  setRule(node: Node, rule: RuleOptions): void;
  /** A line of text. `link` is the address it leads to, printable ASCII without spaces, and `letters` is how it looks,
   * Letters together. With `keys` it is a line of hints, "n next   esc back", and each can be pressed, by pointer, finger or
   * Tab and Enter, and does what its key does: mount it hitTestable for the pointer and focusable for Tab. */
  mountLabel(value: Utf8, options?: MountOptions, style?: Style, link?: Utf8, letters?: number, keys?: boolean): Node;
  mountButton(label: Utf8, options?: MountOptions, style?: ControlStyle): Node;
  /** Replace a mounted control's label and style, keeping its node, focus, state and any press. */
  configureButton(node: Node, label: Utf8, style?: ControlStyle): void;
  configureItem(node: Node, label: Utf8, style?: ControlStyle): void;
  configureCheckbox(node: Node, label: Utf8, style?: ControlStyle): void;
  buttonPressed(node: Node): boolean;
  mountItem(label: Utf8, selected: boolean, options?: MountOptions, style?: ControlStyle): Node;
  item(node: Node): boolean;
  setItem(node: Node, selected: boolean): void;
  mountCheckbox(label: Utf8, checked: boolean, options?: MountOptions, style?: ControlStyle): Node;
  checkbox(node: Node): boolean;
  setCheckbox(node: Node, checked: boolean): void;
  mountChoice(choice: ChoiceOptions, options?: MountOptions): Node;
  mountTable(table: TableOptions, options?: MountOptions): Node;
  configureTable(node: Node, table: TableOptions): void;
  setTable(node: Node, state: TableState): void;
  table(node: Node): TableView;
  /** Which row of the literal data, or of the source, a display index is now: what an event's index stands for once the
   * table has sorted. */
  tableRow(node: Node, index: number): number;
  /** Give a column a width, as a person's drag does. Zero goes back to what it was configured with. */
  resizeTableColumn(node: Node, column: number, width: number): void;
  /** How wide the first columns are on the last published frame. Zero is one that is not there. */
  tableWidths(node: Node, count: number): readonly number[];
  /** Mount lanes over time: a line for each thing that goes on, marks for when it did, one axis for all of them. */
  mountLanes(lanes: LanesOptions, options?: MountOptions): Node;
  /** Replace everything. With no state what is in view, the cursor and the selection stay. */
  configureLanes(node: Node, lanes: LanesOptions): void;
  /** Write state without an intent. A mark that is newly selected is brought into view. */
  setLanes(node: Node, state: LanesState): void;
  lanes(node: Node): LanesView;
  /** Where a mark stands on the last published frame, in cells of the view; undefined when it is not in it. */
  laneMarkPlace(node: Node, mark: number): CellRect | undefined;
  /** Mount a view of two texts or of a patch: in one column or side by side, with what changed within a line, and with the
   * parts that did not change folded away. */
  mountDiff(diff: DiffViewOptions, options?: MountOptions): Node;
  /** Replace everything. With no state the place and the selection stay as far as they are still there. */
  configureDiff(node: Node, diff: DiffViewOptions): void;
  /** Write state without an intent. What is newly selected is brought into view, and unfolded if it has to be. */
  setDiff(node: Node, state: DiffState): void;
  /** Fold or unfold a section without an intent; undefined does so with all that have a heading. */
  foldDiff(node: Node, section?: number, folded?: boolean): void;
  diffFolded(node: Node, section: number): boolean;
  /** What is shown of the difference. */
  diff(node: Node): DiffShown;
  /** Lines of the difference that is shown: all of them, or count from the line first on. */
  diffLines(node: Node, first?: number, count?: number): readonly DiffLine[];
  diffSections(node: Node): readonly DiffSection[];
  /** Mount a view of a terminal. It takes the keys, text, pastes and the pointer to the program, and lets a person scroll,
   * select and copy. */
  mountTerminal(terminal: TerminalViewOptions, options?: MountOptions): Node;
  /** Replace the options. With the same terminal the place and the selection stay. */
  configureTerminal(node: Node, terminal: TerminalViewOptions): void;
  /** What of the terminal is in view. */
  terminalShown(node: Node): TerminalShown;
  /** Show from this line on, as near as there is, without an intent; undefined follows the screen. */
  scrollTerminal(node: Node, line?: number): void;
  /** Select without an intent and without scrolling, or nothing. */
  selectTerminal(node: Node, range?: TerminalRange): void;
  /** Mount the text of a program, in color. Put it into a viewport to scroll it. */
  mountCode(code: CodeOptions, options?: MountOptions): Node;
  configureCode(node: Node, code: CodeOptions): void;
  /** Mount Markdown, laid out for the width there is. Put it into a viewport to scroll it. */
  mountMarkdown(markdown: MarkdownOptions, options?: MountOptions): Node;
  configureMarkdown(node: Node, markdown: MarkdownOptions): void;
  /** Replace the text. When it begins with the text that is there, only what is new is read. */
  setMarkdown(node: Node, text: Utf8, open?: boolean): void;
  /** Add to the text as it arrives. While it is open it may end within a character. */
  appendMarkdown(node: Node, more: Utf8, open?: boolean): void;
  markdown(node: Node): MarkdownView;
  configureChoice(node: Node, choice: ChoiceOptions): void;
  choice(node: Node): ChoiceState;
  setChoice(node: Node, selected?: number): void;
  /** Mount a bar over the children mounted on it, with dropdowns, menus in menus and a menu at the pointer. */
  mountMenu(menu: MenuOptions, options?: MountOptions): Node;
  /** Replace the items and look; every list closes. */
  configureMenu(node: Node, menu: MenuOptions): void;
  /** Open the bar's items as a list at a point in the menu. */
  openMenuAt(node: Node, x: number, y: number): void;
  closeMenu(node: Node): void;
  menu(node: Node): MenuState;
  /** Mount a command palette: a query over the commands, the best matches first. Choosing one raises the menu's
   * intent, which decodeMenuIntent reads. */
  mountPaletteCommand(palette: PaletteCommandOptions, options?: MountOptions): Node;
  /** Replace the commands and look, keeping the query. */
  configurePaletteCommand(node: Node, palette: PaletteCommandOptions): void;
  /** Replace the query, one line, and match it again. */
  setPaletteQuery(node: Node, query: Utf8): void;
  paletteQuery(node: Node): string;
  paletteCommand(node: Node): PaletteCommandState;
  /** The item indexes of the matches, best first. */
  paletteMatches(node: Node): number[];
  /** Mount a row of names over the page of the selected one; the pages are the children mounted on it, in order. */
  mountTabs(tabs: TabsOptions, options?: MountOptions): Node;
  /** Replace the names, the selection and the look; the list closes. */
  configureTabs(node: Node, tabs: TabsOptions): void;
  /** Select a page from the program: no intent is emitted. */
  selectTab(node: Node, index: number): void;
  tabs(node: Node): TabsState;
  /** Mount notification cards stacked in a corner over the content that is the node's other children, the newest
   * nearest the corner. */
  mountToasts(toasts?: ToastsOptions, options?: MountOptions): Node;
  /** Replace the corner, the number shown, the gap and the margin. */
  configureToasts(node: Node, toasts?: ToastsOptions): void;
  /** Post a card as the newest; a nonzero `lasts` (microseconds) sets it to expire that long after the tree's latest
   * time. The cards that have expired or been dismissed are removed. */
  postToast(node: Node, card: NotificationOptions, lasts?: bigint): Node;
  toasts(node: Node): ToastsState;
  /** Mount page numbers along one row; numbers that do not fit fold into an ellipsis, the first and the last kept. */
  mountPages(pages: PagesOptions, options?: MountOptions): Node;
  /** Replace the count, the page shown and the look. */
  configurePages(node: Node, pages: PagesOptions): void;
  /** Show a page from the program: no intent is emitted. */
  setPage(node: Node, page: number): void;
  pages(node: Node): PagesState;
  /** Mount a path along the top row over the content, the children mounted on it; parts that do not fit fold into an
   * ellipsis that lists them. */
  mountBreadcrumb(breadcrumb: BreadcrumbOptions, options?: MountOptions): Node;
  /** Replace the parts and the look; the keys go to the last part and the list closes. */
  configureBreadcrumb(node: Node, breadcrumb: BreadcrumbOptions): void;
  breadcrumb(node: Node): BreadcrumbState;
  /** Mount titles on rows of their own, each open section's body below its title; the bodies are the children mounted
   * on it, in order. */
  mountAccordion(accordion: AccordionOptions, options?: MountOptions): Node;
  /** Replace the titles, the open sections and the look. */
  configureAccordion(node: Node, accordion: AccordionOptions): void;
  /** Open or close a section from the program: no intent is emitted. */
  setSection(node: Node, index: number, open: boolean): void;
  sectionOpen(node: Node, index: number): boolean;
  accordion(node: Node): AccordionState;
  /** Mount a slider. */
  mountSlider(slider: SliderOptions, options?: MountOptions): Node;
  /** Replace everything, the value included; any drag and typing end without an intent. */
  configureSlider(node: Node, slider: SliderOptions): void;
  /** Set the value, and a range's high end, from the program: no intent is emitted. */
  setSlider(node: Node, value: number, high?: number): void;
  slider(node: Node): SliderState;
  /** Mount a split; its children, mounted under it, are its parts. */
  mountSplit(split: SplitOptions, options?: MountOptions): Node;
  /** Replace everything, the shares included; a drag ends without an intent. */
  configureSplit(node: Node, split: SplitOptions): void;
  /** Set the shares from the program, as a saved arrangement: no intent is emitted, and a double press still puts an
   * edge back where the configured shares place it. */
  setSplit(node: Node, shares: readonly number[]): void;
  split(node: Node): SplitState;
  /** Each part's size in cells along the split at the last publication. */
  splitSizes(node: Node): number[];
  /**
   * Mount a tooltip host: its children fill it, and any node inside it can be given a tip with `setTooltip`.
   * A tip shows beside its node when the pointer rests on it, or on anything inside it, or when a key leaves
   * the focus there. The host never takes the focus and emits nothing; it is hit-testable unless told not to be.
   */
  mountTooltips(tooltips?: TooltipOptions, options?: MountOptions): Node;
  /** Replace the delay, the width, the side and the look; the tips are kept. */
  configureTooltips(node: Node, tooltips: TooltipOptions): void;
  /** Give a node inside the host a tip, change it, or take it away with empty text. A removed node loses its tip. */
  setTooltip(host: Node, node: Node, text: Utf8): void;
  /** The node whose tip shows, the one waiting for the delay and how many tips there are. */
  tooltips(node: Node): TooltipState;
  mountProgress(progress: ProgressOptions, options?: MountOptions): Node;
  setProgress(node: Node, progress: ProgressOptions): void;
  progress(node: Node): ProgressOptions;
  mountCursor(cursor: CursorOptions, options?: MountOptions): Node;
  setCursor(node: Node, cursor: CursorOptions): void;
  mountWait(wait: WaitOptions, options?: MountOptions): Node;
  setWait(node: Node, wait: WaitOptions): void;
  mountScrollbar(bar: ScrollbarOptions, options?: MountOptions): Node;
  setScrollbar(node: Node, bar: ScrollbarOptions): void;
  scrollbar(node: Node): ScrollbarOptions;
  mountEditorView(view: EditorViewOptions, options?: MountOptions): Node;
  scrollEditorView(node: Node, requested: Size): void;
  editorViewOffset(node: Node): Size;
  mountPanel(panel: PanelOptions, options?: MountOptions): Node;
  /** Mount a leaf with a required paint callback and optional update, event and disposal. */
  mountPanelContent(provider: PanelContentProvider, options?: MountOptions): Node;
  setPanel(node: Node, panel: PanelOptions): void;
  /** A panel of glass over what lies beneath it. A fill of the panel lies on the glass. */
  mountGlassPanel(panel: PanelOptions, glass: Glass, options?: MountOptions): Node;
  /** Changes all of it, the panel and its glass. */
  setGlassPanel(node: Node, panel: PanelOptions, glass: Glass): void;
  mountViewport(viewport: ViewportOptions, options?: MountOptions): Node;
  setViewport(node: Node, viewport: ViewportOptions): void;
  viewport(node: Node): ViewportState;
  mountWindowWorkspace(preferred: Size, options?: MountOptions): Node;
  mountWindow(window: WindowOptions, options: MountOptions & { readonly parent: Node }): Node;
  setWindowPlacement(node: Node, placement: WindowPlacement): void;
  setWindowPanel(node: Node, panel: PanelOptions): void;
  /** Raise a published window and focus it or the named descendant. */
  focusWindow(node: Node, target?: Node): void;
  animateWindow(node: Node, animation: WindowAnimation): void;
  window(node: Node): WindowState;
  mountNotification(notification: NotificationOptions, options?: MountOptions): Node;
  setNotification(node: Node, notification: NotificationOptions): void;
  notification(node: Node): NotificationState;
  dismissNotification(node: Node): void;
  mountPlot(plot: PlotOptions, options?: MountOptions): Node;
  setPlot(node: Node, plot: PlotOptions): void;
  mountDigits(digits: DigitsOptions, options?: MountOptions): Node;
  setDigits(node: Node, digits: DigitsOptions): void;
  mountParticleEffect(effect: ParticleEffectOptions | ParticleEffect, options?: MountOptions): Node;
  setParticleEffect(node: Node, effect: ParticleEffectOptions | ParticleEffect): void;
  mountParticleView(view?: ParticleViewOptions, options?: MountOptions): Node;
  setParticleView(node: Node, view: ParticleViewOptions): void;
  mountComponent(component: Component, options?: MountOptions): Node;
  mountGraph(graph: Graph, options?: MountOptions): Node;
  /** Change all of a label: a link or letters that are left out are gone. */
  setLabel(node: Node, value: Utf8, style?: Style, link?: Utf8, letters?: number, keys?: boolean): void;
  setGraph(node: Node, graph: Graph): void;
  graphHitAt(node: Node, at: Point): GraphHit;
  graphSelection(node: Node): GraphHit;
  selectGraph(node: Node, selection: GraphHit): void;
  withNative<T>(call: (tree: RawTree) => T): T;
  remove(node: Node): void;
  move(node: Node, newParent?: Node): void;
  invalidate(node: Node, reason: Invalidation): void;
  geometry(node: Node): Geometry;
  /** What the last successful publish changed. Generation 0n, with "first", before the first publish. */
  damage(): Damage;
  hit(point: Point): Node | undefined;
  /** Compare the identity of two references issued by this tree. */
  sameNode(left: Node | undefined, right: Node | undefined): boolean;
  property(node: Node, id: number): PropertyValue;
  setProperty(node: Node, id: number, value: PropertyValue): void;
  defineProperties(node: Node, descriptors: readonly PropertyDescriptor[]): void;
  properties(node: Node): readonly PropertyInfo[];
  applyProperties(assignments: readonly PropertyAssignment[]): void;
  captureState(properties: readonly PropertyRef[]): StateSnapshot;
  restoreState(properties: readonly PropertyRef[], snapshot: StateSnapshot): void;
  applyStyles(sheets: readonly StyleSheet[], mounts: readonly StyleMount[], targets: readonly PropertyRef[]): void;
  createBindingGraph(values: readonly BindingValue[], targets: readonly BindingTarget[]): BindingGraph;
  configureSchedule(limits: ScheduleLimits): void;
  /** Queue an owned copy. Removing the owner or any target cancels the batch. */
  scheduleBatch(owner: Node, deadline: bigint, assignments: readonly PropertyAssignment[]): bigint;
  cancelSchedule(id: bigint): void;
  readonly nextScheduled: bigint | undefined;
  runSchedule(now: bigint, budget: number): ScheduleRun;
  subscribeIntent(owner: Node, kind: number, receive: IntentReceiver): bigint;
  deliverIntents(budget: number): number;
  tick(now: bigint, motion?: Motion): void;
  setFocus(node?: Node): void;
  focusAdvance(reverse?: boolean): void;
  /** The keys that are down. The tree knows them once `keyReleases` or `keyHold` is set; until then there are none. */
  readonly keysDown: KeysDown;
  /** Whether every key that is pressed is let go in a later event. A component that loses the focus then gets the
   * releases of the keys that are down. */
  keyReleases: boolean;
  /** How a key is let go when the host has no releases. Off in the beginning. */
  get keyHold(): Required<KeyHold>;
  set keyHold(hold: KeyHold);
  /** Let go of every key now, as when the keyboard goes to another window. The focus stays. */
  letGoKeys(now: bigint): void;
  /** Whether fingers scroll and zoom as the wheel does. Off in the beginning: every finger is a pointer of its own.
   * Fingers that are down at a change go on as they began, but scroll no more. */
  get fingerWheel(): Required<FingerWheel>;
  set fingerWheel(wheel: FingerWheel);
  capture(pointer: bigint): Node | undefined;
  dispatch(now: bigint, input: Input, policy?: DispatchPolicy): Delivery;
  /** The text last copied or cut in this tree, "" before the first. */
  readonly copied: string;
  /** Copy text for the program itself, as a Copy button does. The next dispatch reports it as copied. */
  copy(value: Utf8): void;
  /** Whether a paste would go into something now. */
  takesText(): boolean;
  /** What a node does with Tab. */
  setTab(node: Node, use: TabUse): void;
  tab(node: Node): TabUse;
  /** Let Tab reach what a node does not show yet; undefined takes it away. */
  setFocusReveal(node: Node, reveal?: FocusRevealer): void;
  /** The mark, and whether Tab goes out of the tree at its ends. */
  setFocusOptions(options: FocusOptions): void;
  focusOptions(): Required<FocusOptions>;
  /** The stop that has the focus and its node. undefined when none has, or the pointer was used since. */
  focusStop(): FocusedStop | undefined;
  /** What a press at this cell of the tree is on, for a pointer that changes its shape. undefined where nothing can be pressed. */
  stopAt(at: Point): PressedStop | undefined;
  /** The key that a press of a hint has made since the last call, to be given to dispatch. A loop of your own asks after each
   * dispatch, until there is none; the library's hosts do it by themselves. */
  takePressedKey(): PressedKey | undefined;
  /** Make each hint of a key at least this large to press, however small it is drawn (Argand.fingerCells). A host sets it before
   * the events of a finger, and to zero before those of a mouse. */
  setFingerSize(cells: Size): void;
  fingerSize(): Size;
  /** Whether the focus was moved by a key, and not by the pointer since. */
  focusByKey(): boolean;
  /** Whether Tab, or Shift+Tab, would now go out of the tree (FocusOptions.leaves). */
  tabLeaves(reverse?: boolean): boolean;
  /** The focus is elsewhere: the next Tab comes to the first stop, Shift+Tab to the last. */
  focusOutside(): void;
  /** Tell what the tree published last, in the order a person reads it. Refused before the first publish. */
  read(options?: ReadingOptions): Reading;
  /** Say what a component is called, for one that has no words of its own, such as a slider or a drawing, or in place of
   * those it has. An empty name takes it away. */
  setName(node: Node, name: Utf8): void;
  /** The name given with setName, "" for none. */
  name(node: Node): string;
  peekIntent(): Intent | undefined;
  peekEventIntent(): EventIntent | undefined;
  popIntent(): void;
  publish(size: Size): void;
  close(): void;
}

export interface Argand extends FlowSimulation, SurfaceTransportSimulation, BodySimulation, CellLayers, RowSources, Diffs, Terminals, Assets,
  Palettes, ColorPickers, DepositStores, Twinkles {
  readonly abiVersion: number;
  readonly unicodeVersion: string;
  readonly availableComponents: readonly ArgandModule[];
  readonly raw: RawAPI;
  readonly spatial: SpatialGeometry & SpatialMeshes & CameraPoses & SpatialGraphs & LayerRasters & Backdrops;
  /** Bundled deterministic math: the same bits on every host. */
  readonly math: DeterministicMath;
  /** What a key asks for, undefined for any other key and for a release. A program that reads the keys itself gives a
   * key to the tree first, and pastes when nothing used it. */
  clipboardKey(key: KeyInput): ClipboardKey | undefined;
  /** The FocusMark called "calm" or "automatic", "fill", "strong" or "edge", or "none". */
  focusMark(name: string): FocusMark;
  /** The keys that a line such as "n next   ctrl+s save   1-9 palette" names, in order. Between two hints are two spaces, " · " or
   * " | "; what does not begin with a key names none. */
  keyHints(text: Utf8): readonly KeyHint[];
  /** The stop of a hint drawn at these cells, for a paint context's stop. */
  keyHintStop(hint: KeyHint, bounds: Bounds, section?: number): FocusStop;
  /** What a finger takes, 44 pixels unless another number is given, where a cell has these pixels: for setFingerSize. */
  fingerCells(cell: { readonly width: number; readonly height: number }, pixels?: number): Size;
  /** Write text to a terminal's clipboard with OSC 52. The limit, 0 or absent, is 74,994 bytes. */
  copyToTerminal(value: Utf8, write: (bytes: Uint8Array) => void, limit?: number): CopyStatus;
  createText(value: Utf8): Text;
  /** The conventional editor key map (argand_editor_stock_keys), as bindings to pass or change. */
  editorStockKeys(): EditorKeyMap;
  /** Modal editing over an editor; mode tables are copied. Close it before the editor's last use. */
  createModalEditor(editor: Editor, options: ModalEditorOptions): ModalEditor;
  /** A retained scene driven by JSON commands, with the stock vocabulary of every linked library. */
  createScene(options?: SceneOptions): Scene;
  /** Play a program of several screens (docs/PROJECTS.md): JSON text or the object. */
  createSceneProject(document: string | object): SceneProject;
  /** Validate one single-column grapheme cluster; throws INVALID_ARGUMENT otherwise. */
  glyph(value: string): Glyph;
  /** The steps of a stock coverage ramp. */
  glyphRamp(kind: GlyphRampKind): Glyph[];
  /** One glyph per scalar of value, at most eight. */
  glyphPattern(value: string, stepUs?: bigint): GlyphPattern;
  /** The six strokes of a stock frame. */
  borderGlyphs(style: BorderStyle): Required<BorderGlyphSet>;
  /** The stock ASCII control marks, as a starting point to change. */
  defaultControlMarks(): Required<ControlMarks>;
  /** Return opportunities in byte order, ending in a mandatory break. */
  lineBreaks(value: Utf8): readonly LineBreak[];
  scriptRuns(value: Utf8): readonly ScriptRun[];
  createBidi(value: Utf8, direction?: Direction): Bidi;
  measureGlyph(glyph: Utf8, width?: WidthPolicy): GlyphMetrics;
  /** Snapshot owned text and preserve its current cluster identities. */
  createTextLayout(text: Text, options?: TextLayoutOptions): TextLayout;
  layoutText(value: Utf8, options?: TextLayoutOptions): TextLayout;
  createStyleSheet(rules: readonly StyleRule[]): StyleSheet;
  /** Returns a copied property value if a sheet declaration matches. */
  resolveStyle(sheets: readonly StyleSheet[], subject: StyleSubject, property: number): PropertyValue | undefined;
  importStateSnapshot(bytes: Uint8Array): StateSnapshot;
  colorFromRGBA(color: Color): PaintColor;
  colorToRGBA(color: PaintColor, gamut?: GamutPolicy): Color;
  /** Bytes under an explicit conversion: gamut, quantization, chroma bisection steps and a math source. */
  colorToRGBAWith(color: PaintColor, conversion: RgbaConversion): Color;
  convertColor(color: PaintColor, space: ColorSpace, gamut?: GamutPolicy): PaintColor;
  mixColor(a: PaintColor, b: PaintColor, progress: number, interpolation?: ColorInterpolation): PaintColor;
  parseBlendMode(name: string): BlendMode;
  parseCompositeOperator(name: string): CompositeOperator;
  compositeColor(backdrop: PaintColor, source: PaintColor, options?: CompositeOptions): PaintColor;
  compositeRGBA(backdrop: Color, source: Color, options?: CompositeOptions): Color;
  /** The color after every effect in order; an invalid list returns it as given. */
  applyColorEffects(color: Color, effects: readonly ColorEffect[]): Color;
  colorEffectsValid(effects: readonly ColorEffect[]): boolean;
  /** Lowercase names: invert opacity grayscale exposure contrast gamma posterize threshold hue saturate brightness. */
  parseColorEffect(name: string): ColorEffectKind;
  lookupPalette(palette: readonly Color[], index: number): Color;
  nearestPalette(palette: readonly Color[], color: PaintColor, gamut?: GamutPolicy): number;
  sampleGradient(gradient: Gradient, coordinate: number): PaintColor;
  samplePalette(palette: PaletteRamp, coordinate: number): PaintColor;
  opticalFalloff(falloff: OpticalFalloff, distance: number): number;
  defaultRippleField(): RippleField;
  defaultWaveField(): WaveField;
  sampleField(field: Field, query: FieldQuery): FieldSample;
  fieldColor(field: Field, ink: FieldInk, query: FieldQuery): Color;
  /** Return the next boundary or active sample time in microseconds. */
  fieldDeadline(field: Field, now: bigint, frameIntervalUs: bigint, motion?: Motion): bigint | undefined;
  paintCoordinate(field: PaintField, sample: PaintSample): number;
  samplePaint(paint: PaintSource, sample: PaintSample): PaintColor;
  samplePaintRGBA(paint: PaintSource, sample: PaintSample, gamut?: GamutPolicy): Color;
  /** A paint's color at a sample and index (a channel paint per index), as RGBA by the stock conversion. */
  samplePaintIndexRGBA(paint: PaintSource, sample: PaintSample, index: number): Color;
  textPoseMotion(sample: TextEffectSample, pose: TextPose, motion: TextMotion): TextPose;
  textPoseNoise(sample: TextEffectSample, pose: TextPose, extent: Point, intervalUs: bigint, smooth?: boolean): TextPose;
  createEditor(value: Utf8, options?: EditorOptions): Editor;
  createEditorRegisters(slots: number): EditorRegisters;
  createTree(): Tree;
  createInputDecoder(options?: InputDecoderOptions): InputDecoder;
  /** Gestures of the fingers on a component. */
  createFingers(options?: FingersOptions): Fingers;
  resolveScroll(options: ViewportOptions, viewport: Size, content: Size): Size;
  anchorRect(parent: Size, child: Size, horizontal: BoxAlign, vertical: BoxAlign, offset: Point): Bounds;
  xterm256Palette(): readonly Color[];
  /** Present one frame synchronously to a caller-owned byte writer. */
  writeAnsi(frame: Frame, now: bigint, options: AnsiOptions, write: (bytes: Uint8Array) => void): void;
  createAnsiDiff(): AnsiDiff;
  createCanvas(size: Size): Canvas;
  /** Resolve the native name, including "half-block" for the "halfBlock" mode. */
  parseGlyphStyle(name: string): GlyphStyle;
  /** The character and the two colors closest to the samples of a cell, row by row from the upper left on a grid of
   *  2 x 2, 2 x 3, 2 x 4 or 4 x 8. No sets are the finest. */
  fitCell(samples: readonly Color[], grid: Size, glyphs?: readonly CellGlyphs[]): SampledCell;
  /** fitCell for the terminal that shows the cell. */
  fitCellFor(samples: readonly Color[], grid: Size, options?: CellFitOptions): SampledCell;
  /** How much of each pixel of a cell a character covers, row by row from the upper left, 0 to 255: lines, blocks, shades,
   * dots, sextants, octants and wedges, which are geometry and no letters. For a page that draws its own cells. Undefined
   * for a character that a font draws. Give one that is two columns wide the width of both. */
  cellShape(character: string, width: number, height: number): Uint8Array | undefined;
  /** Reduce eight row-major final pixels and their underlying background colors. */
  /** Reduce eight samples to a cell; options choose the average, and a cell rule what a covered tile writes. */
  reduceCellSamples(pixels: readonly CanvasPixel[], background: readonly Color[], mode: GlyphStyle | SampleOptions,
    cellRule?: CellRule): SampledCell;
  createOffscreenFrame(size: Size): OffscreenFrame;
  frameFromCells(size: Size, cells: readonly ContentCell[]): OffscreenFrame;
  sampleImage(image: ImageView, u: number, v: number, sampling?: ImageSampling): Color;
  rasterizeImage(image: ImageView, extent: Size, options?: ImageRasterOptions): OffscreenFrame;
  sampleVisualBranch(options: VisualBranchOptions, now: bigint, motion?: Motion): readonly VisualBranchSegment[];
  visualBranchDeadline(options: VisualBranchOptions, now: bigint, motion?: Motion, frameIntervalUs?: bigint): bigint | undefined;
  /** Read editable defaults for a native effect recipe. */
  particleEffectRecipe(recipe: ParticleRecipe): ParticleEffect;
  /** Create an owned emitter from the effect's emitter and motion settings. */
  createParticleEffectEmitter(effect: ParticleEffect): ParticleEmitter;
  createParticleEmitter(options?: ParticleEmitterOptions): ParticleEmitter;
  createTimeline(clips: readonly TimelineClip[], options?: TimelineOptions): Timeline;
  createTimelineTree(root: TimelineNode, options?: Omit<TimelineOptions, "layout">): Timeline;
  limitTrackRate(requested: TrackRate, minimum: TrackRate, maximum: TrackRate): TrackRate;
  mapTrackTime(timing: TrackTime, elapsedUs: bigint): bigint;
  sampleRandomTrack(track: RandomTrack, atUs: bigint): number;
  scheduleTrack(schedule: TrackSchedule, rank: bigint, item: bigint, spanUs: bigint): TrackSlot;
  /** Evaluate the easing curve at a finite progress in [0, 1]. */
  ease(easing: typeof Easing[keyof typeof Easing], progress: number): number;
  /** Sample a scalar tween at caller-owned local time in microseconds. */
  sampleTween(tween: Tween, elapsedUs: bigint): AnimationSample;
  /** Sample keys starting at zero, in strictly increasing time order. */
  sampleKeyframes(track: KeyframeTrack, elapsedUs: bigint): AnimationSample;
  createPlayback(nowUs: bigint): Playback;
  createSpring(options: SpringOptions): Spring;
  pathLength(path: Path): number;
  /** Resolve a signed distance and return position and travel tangent. */
  samplePath(path: Path, distance: number): PathSample;
  projectPanelPoint(pose: PanelPose, point: Point): Point;
  samplePanelPose(transition: PanelTransition, elapsedUs: bigint, motion?: Motion): PanelPose;
  /** Project a point within an inclusive data domain to continuous cell edges. */
  projectPlot(view: PlotViewport, point: Point): Point;
  /** Clip a directed segment. A hidden segment returns undefined. */
  clipPlotSegment(domain: PlotBounds, segment: PlotSegment): PlotSegment | undefined;
  /** Decode the kind and payload of a queued stock-control intent. */
  decodeControlIntent(intent: Intent): ControlEvent;
  /** Decode the item a menu's user chose. */
  decodeMenuIntent(intent: Intent): MenuChosen;
  /** Decode the page a person selected in tabs. */
  decodeTabsIntent(intent: Intent): number;
  /** Decode the page a person turned to on page numbers. */
  decodePagesIntent(intent: Intent): number;
  /** Decode the part a person chose on a breadcrumb. */
  decodeBreadcrumbIntent(intent: Intent): number;
  /** Decode the section a person opened or closed on an accordion. */
  decodeAccordionIntent(intent: Intent): AccordionToggle;
  /** Decode what a person changed on a slider. */
  decodeSliderIntent(intent: Intent): SliderChange;
  /** Decode the edge a person moved on a split. */
  decodeSplitIntent(intent: Intent): SplitMove;
  /** The one placement rule of tooltips, popovers and menus: a box of a size beside an anchor inside an area, on the
   * wanted side, another side, moved, and only then smaller. */
  place(anchor: CellRect, columns: number, rows: number, area: CellRect, wanted?: typeof placeSides[number],
    align?: typeof placeAligns[number]): Placed;
  /** Decode a typed notification FIFO item. */
  decodeNotificationIntent(intent: EventIntent): NotificationEvent;
  /** What a person did with a table, of a TableIntent. */
  decodeTableIntent(intent: EventIntent): TableEvent;
  /** What a person did with lanes, of a LanesIntent. */
  decodeLanesIntent(intent: EventIntent): LanesEvent;
  /** What a person did with a view of a difference, of a DiffIntent. */
  decodeDiffIntent(intent: EventIntent): DiffEvent;
  /** What a person did with a terminal, of a TerminalIntent. */
  decodeTerminalIntent(intent: EventIntent): TerminalEvent;
  layoutGraph(graph: Graph): GraphSnapshot;
  decodeGraphIntent(intent: EventIntent): GraphHit;
  crossVector(left: Vec3, right: Vec3): Vec3;
  normalizeVector(vector: Vec3): Vec3;
  sampleWater(waves: readonly WaterWave[], x: number, z: number, seconds: number): WaterSample;
  sampleFlowSection(section: FlowSection, rate: number): FlowSectionSample;
  exchangeHeat(stores: ThermalPair, conductance: number, elapsedUs: bigint): ThermalPair;
}

export interface FlowSection {
  readonly width: number;
  readonly speed: number;
  readonly maximumDepth: number;
}

export interface FlowSectionSample {
  readonly depth: number;
  readonly carriedRate: number;
  readonly excessRate: number;
}

export interface ThermalStore {
  readonly heatCapacity: number;
  readonly energy: number;
}

export interface ThermalPair {
  readonly first: ThermalStore;
  readonly second: ThermalStore;
}

/** A synchronous borrow of a managed tree and its native argument storage. */
export interface RawTree {
  readonly arena: RawArena;
  /** A pointer argument slot containing the borrowed ArgandTree. */
  handle(): number;
  /** A slot containing the native value of a managed node. */
  node(node?: Node): number;
  /** Adopt a live native node mounted in the same tree. */
  adopt(address: number): Node;
}

class Runtime {
  readonly #components = new Map<number, {
    component: Component; owner: OwnedTree; save: (failure: CallbackFailure) => void;
  }>();
  #lastComponent = 0;
  #currentContext: symbol | undefined;
  #raw?: RawAPI;
  #spatialMeshes?: ReturnType<typeof spatialMeshBindings>;

  constructor(readonly native: NativeWasm) {}

  get raw(): RawAPI {
    return this.#raw ??= new RawAPI(this.native, code => this.failure(code));
  }

  get spatialMeshes(): ReturnType<typeof spatialMeshBindings> {
    return this.#spatialMeshes ??= spatialMeshBindings(this.raw, code => this.failure(code),
      handle => new OwnedOffscreenFrame(this, handle), { composite: compositePointer,
        callError: (native, failures) => new CallError(native instanceof NativeError ? native : null, failures) });
  }

  view(): DataView {
    return new DataView(this.native.memory.buffer);
  }

  decode(start: number, count: number): string {
    return decoder.decode(new Uint8Array(this.native.memory.buffer, start, count));
  }

  decodeCString(address: number): string | null {
    if (address === 0) return null;
    const tail = new Uint8Array(this.native.memory.buffer, address);
    const count = tail.indexOf(0);
    return count >= 0 ? this.decode(address, count) : null;
  }

  failure(code: number): NativeError {
    return new NativeError(code, this.decodeCString(this.native.argand_wasm_result_name(code) >>> 0));
  }

  check(code: number): void {
    if (code !== 0) throw this.failure(code);
  }

  withBuffer<T>(count: number, call: (address: number) => T): T {
    const address = this.native.argand_wasm_allocate(toU32(Math.max(1, count))) >>> 0;
    if (address === 0) throw this.failure(3);
    try {
      return call(address);
    } finally {
      this.native.argand_wasm_release(address);
    }
  }

  withBytes<T>(input: Utf8, call: (address: number, count: number) => T): T {
    if (typeof input === "string" && /[\uD800-\uDFFF]/u.test(input)) throw this.failure(1);
    const bytes = typeof input === "string" ? encoder.encode(input) : input;
    if (bytes.length === 0) return call(0, 0);
    return this.withBuffer(bytes.length, address => {
      new Uint8Array(this.native.memory.buffer, address, bytes.length).set(bytes);
      return call(address, bytes.length);
    });
  }

  retain(component: Component, owner: OwnedTree, save: (failure: CallbackFailure) => void): number {
    if (this.#lastComponent === 0xffffffff) throw this.failure(3);
    const id = ++this.#lastComponent;
    this.#components.set(id, { component, owner, save });
    return id;
  }

  release(id: number): void {
    this.#components.delete(id >>> 0);
  }

  invoke(id: number, phase: keyof Component,
    call: (component: Component, borrow: () => void, owner: OwnedTree) => void): number {
    const state = this.#components.get(id >>> 0);
    if (!state) return 5;
    const previous = this.#currentContext;
    const current = Symbol();
    this.#currentContext = current;
    let active = true;
    const borrow = () => {
      if (!active) throw this.failure(5);
      if (this.#currentContext !== current) throw this.failure(6);
    };
    try {
      call(state.component, borrow, state.owner);
      return 0;
    } catch (cause) {
      state.save({ phase, cause });
      return 9;
    } finally {
      active = false;
      this.#currentContext = previous;
    }
  }

  withoutComponentContext<T>(call: () => T): T {
    const previous = this.#currentContext;
    this.#currentContext = undefined;
    try {
      return call();
    } finally {
      this.#currentContext = previous;
    }
  }

  sizeCall(call: (out: number) => number): Size {
    return this.withBuffer(8, out => {
      this.check(call(out));
      const data = this.view();
      return { columns: data.getUint32(out, true), rows: data.getUint32(out + 4, true) };
    });
  }
}

const graphLayout = { layered: 0, radial: 1, force: 2 } as const;

function vectorAt(data: DataView, address: number): Vec3 {
  return {
    x: data.getFloat64(address, true),
    y: data.getFloat64(address + 8, true),
    z: data.getFloat64(address + 16, true),
  };
}

class OwnedText implements Text {
  readonly #runtime: Runtime;
  #handle: number;
  #busy = false;

  constructor(runtime: Runtime, handle: number) {
    this.#runtime = runtime;
    this.#handle = handle;
  }

  static handle(runtime: Runtime, text: Text): number {
    if (!text || typeof text !== "object" || !(#handle in text) || text.#runtime !== runtime) {
      throw runtime.failure(1);
    }
    return text.#borrow();
  }

  #borrow(): number {
    if (this.#handle === 0) throw this.#runtime.failure(5);
    return this.#handle;
  }

  get value(): string {
    const handle = this.#borrow();
    return this.#runtime.withBuffer(8, out => {
      this.#runtime.native.argand_wasm_text_value(handle, out);
      const data = this.#runtime.view();
      return this.#runtime.decode(data.getUint32(out, true), data.getUint32(out + 4, true));
    });
  }

  get count(): number {
    return this.#runtime.native.argand_wasm_text_count(this.#borrow()) >>> 0;
  }

  cluster(index: number): Cluster {
    const handle = this.#borrow();
    return this.#runtime.withBuffer(16, out => {
      this.#runtime.check(this.#runtime.native.argand_wasm_text_cluster(handle, toU32(index), out));
      const data = this.#runtime.view();
      return {
        id: data.getBigUint64(out, true),
        begin: data.getUint32(out + 8, true),
        end: data.getUint32(out + 12, true),
      };
    });
  }

  replace(begin: number, end: number, value: Utf8): void {
    const handle = this.#borrow();
    if (this.#busy) throw this.#runtime.failure(6);
    this.#busy = true;
    try {
      this.#runtime.withBytes(value, (address, count) => {
        this.#runtime.check(this.#runtime.native.argand_wasm_text_replace(
          handle, toU32(begin), toU32(end), address, count,
        ));
      });
    } finally {
      this.#busy = false;
    }
  }

  close(): void {
    if (this.#busy) throw this.#runtime.failure(6);
    if (this.#handle !== 0) {
      this.#runtime.native.argand_wasm_text_destroy(this.#handle);
      this.#handle = 0;
    }
  }
}

function createText(runtime: Runtime, value: Utf8): OwnedText {
  return runtime.withBytes(value, (address, count) => runtime.withBuffer(4, out => {
    runtime.check(runtime.native.argand_wasm_text_create(address, count, out));
    return new OwnedText(runtime, runtime.view().getUint32(out, true));
  }));
}

const boxKind = { row: 0, column: 1, stack: 2 } as const;
const motionCode = { full: 0, reduced: 1 } as const;
const invalidationCode = { none: 0, paint: 1, layout: 2 } as const;
const captureCode = { keep: 0, take: 1, release: 2 } as const;
const yieldCode = { keeps: 0, two: 1, one: 2 } as const;
const defaultStyle: Style = { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] };

function mountFlags(options: MountOptions): number {
  return (options.enabled === false ? 0 : 1) | (options.focusable ? 2 : 0) | (options.hitTestable ? 4 : 0);
}

function readNativeRows<Row>(arena: RawArena, name: string, type: string, args: readonly number[],
  decode: (address: number) => Row): Row[] {
  const count = arena.value("size_t");
  const out = pointerSlot(arena, count);
  arena.result(name, ...args, pointerSlot(arena, 0), sizeSlot(arena, 0), out);
  const needed = Number(arena.unsigned(count, arena.api.size("size_t")));
  if (needed === 0) return [];
  const stride = arena.api.size(type);
  const rows = arena.allocate(needed * stride);
  arena.result(name, ...args, pointerSlot(arena, rows), sizeSlot(arena, needed), out);
  return Array.from({ length: Number(arena.unsigned(count, arena.api.size("size_t"))) },
    (_, index) => decode(rows + index * stride));
}

function nativeSourceSpan(arena: RawArena, address: number, type: string): Pick<Cluster, "begin" | "end"> {
  const span = address + arena.api.field(type, "source").offset;
  return { begin: nativeField(arena, span, "ArgandByteSpan", "begin"),
    end: nativeField(arena, span, "ArgandByteSpan", "end") };
}

const bidiDirection = { auto: 0, ltr: 1, rtl: 2 } as const;
const wrapCode = { none: 0, word: 1, cluster: 2, group: 3 } as const;
const textAlignCode = { start: 0, center: 1, end: 2 } as const;

function writeWidthPolicy(arena: RawArena, address: number, width?: WidthPolicy): void {
  const ambiguous = width?.ambiguous ?? 0;
  const emoji = width?.emoji ?? 0;
  setNativeField(arena, address, "ArgandWidthPolicy", "ambiguous", ambiguous === 0 ? 1 : toU32(ambiguous));
  setNativeField(arena, address, "ArgandWidthPolicy", "emoji", emoji === 0 ? 2 : toU32(emoji));
}

function enumCode<Key extends string>(runtime: Runtime, codes: Readonly<Record<Key, number>>, value: Key): number {
  if (typeof value !== "string" || !Object.hasOwn(codes, value)) throw runtime.failure(1);
  return codes[value];
}

function writeExtent(arena: RawArena, address: number, extent?: Extent): void {
  const max = extent?.max;
  setNativeField(arena, address, "ArgandExtentRange", "min", toU32(extent?.min ?? 0));
  setNativeField(arena, address, "ArgandExtentRange", "max", toU32(max ?? 0));
  setNativeField(arena, address, "ArgandExtentRange", "bounded", max === undefined ? 0 : 1);
}

function createTextLayout(runtime: Runtime, text: Text, options: TextLayoutOptions): TextLayout {
  return runtime.raw.withArena(arena => {
    const type = "ArgandTextLayoutOptions";
    const settings = arena.value(type);
    writeWidthPolicy(arena, settings + arena.api.field(type, "width").offset, options.width);
    const bounds = settings + arena.api.field(type, "bounds").offset;
    const constraints = options.bounds;
    writeExtent(arena, bounds + arena.api.field("ArgandConstraints", "columns").offset, constraints?.columns);
    writeExtent(arena, bounds + arena.api.field("ArgandConstraints", "rows").offset, constraints?.rows);
    setNativeField(arena, settings, type, "wrap", enumCode(runtime, wrapCode, options.wrap ?? "none"));
    setNativeField(arena, settings, type, "align", enumCode(runtime, textAlignCode, options.align ?? "start"));
    setNativeField(arena, settings, type, "base_direction", enumCode(runtime, bidiDirection, options.baseDirection ?? "auto"));
    const tabStop = options.tabStop ?? 0;
    setNativeField(arena, settings, type, "tab_stop", tabStop === 0 ? 4 : toU32(tabStop));
    setNativeField(arena, settings, type, "ellipsis", options.ellipsis ? 1 : 0);
    const out = arena.value("pointer");
    const handle = OwnedText.handle(runtime, text);
    arena.result("argand_text_layout_create", pointerSlot(arena, 0), pointerSlot(arena, handle),
      pointerSlot(arena, settings), pointerSlot(arena, out));
    return new OwnedTextLayout(runtime, arena.pointer(out));
  });
}

class OwnedTextLayout implements TextLayout {
  readonly #runtime: Runtime;
  #handle: number;
  #uses = 0;
  #closed = false;

  constructor(runtime: Runtime, handle: number) {
    this.#runtime = runtime;
    this.#handle = handle;
  }

  static use<T>(runtime: Runtime, layout: TextLayout, call: (handle: number) => T): T {
    if (!layout || typeof layout !== "object" || !(#handle in layout) || layout.#runtime !== runtime) {
      throw runtime.failure(1);
    }
    return layout.#use(call);
  }

  #use<T>(call: (handle: number) => T): T {
    if (this.#closed) throw this.#runtime.failure(5);
    this.#uses++;
    try {
      return call(this.#handle);
    } finally {
      this.#uses--;
      this.#destroyIfUnused();
    }
  }

  #call<T>(call: (arena: RawArena, handle: number) => T): T {
    return this.#use(handle => this.#runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle))));
  }

  get source(): string {
    return this.#call((arena, handle) => readByteView(this.#runtime, arena,
      arena.call("argand_text_layout_source", handle)));
  }

  get size(): Size {
    return this.#call((arena, handle) => nativeSize(arena, arena.call("argand_text_layout_size", handle)));
  }

  get count(): number {
    return this.#call((arena, handle) => Number(arena.unsigned(
      arena.call("argand_text_layout_cluster_count", handle), arena.api.size("size_t"))));
  }

  cluster(index: number): LayoutCluster {
    return this.#call((arena, handle) => {
      const type = "ArgandClusterView";
      const out = arena.value(type);
      arena.result("argand_text_layout_cluster", handle, sizeSlot(arena, index), pointerSlot(arena, out));
      return readLayoutCluster(this.#runtime, arena, out);
    });
  }

  hit({ x, y }: Point): Caret {
    return this.#call((arena, handle) => {
      const out = arena.value("ArgandCaret");
      arena.result("argand_text_layout_hit", handle, cellPointSlot(arena, { x, y }), pointerSlot(arena, out));
      return readCaret(arena, out);
    });
  }

  caretPosition({ offset, affinity }: Caret): Point {
    return this.#call((arena, handle) => {
      const caret = arena.value("ArgandCaret");
      writeCaret(arena, caret, { offset, affinity });
      const out = arena.value("ArgandCellPoint");
      arena.result("argand_text_layout_caret_position", handle, caret, pointerSlot(arena, out));
      return nativeCellPoint(arena, out);
    });
  }

  close(): void {
    this.#closed = true;
    this.#destroyIfUnused();
  }

  #destroyIfUnused(): void {
    if (this.#closed && this.#uses === 0 && this.#handle !== 0) {
      this.#runtime.raw.withArena(arena => arena.call("argand_text_layout_destroy", pointerSlot(arena, this.#handle)));
      this.#handle = 0;
    }
  }
}

function readLayoutCluster(runtime: Runtime, arena: RawArena, address: number): LayoutCluster {
  const type = "ArgandClusterView";
  const id = arena.api.field(type, "id");
  return {
    ...nativeSourceSpan(arena, address, type),
    id: arena.unsigned(address + id.offset, id.size),
    glyph: readByteView(runtime, arena, address + arena.api.field(type, "glyph").offset),
    position: nativeCellPoint(arena, address + arena.api.field(type, "position").offset),
    columns: nativeField(arena, address, type, "columns"),
    bidiLevel: nativeField(arena, address, type, "bidi_level"),
  };
}

class OwnedBidi implements Bidi {
  #handle: number;

  constructor(private readonly runtime: Runtime, handle: number) { this.#handle = handle; }

  #call<T>(call: (arena: RawArena, handle: number) => T): T {
    if (this.#handle === 0) throw this.runtime.failure(5);
    return this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, this.#handle)));
  }

  get count(): number {
    return this.#call((arena, handle) => Number(arena.unsigned(
      arena.call("argand_bidi_count", handle), arena.api.size("size_t"))));
  }

  scalar(index: number): BidiScalar {
    return this.#call((arena, handle) => {
      const type = "ArgandBidiScalar";
      const value = arena.value(type);
      arena.result("argand_bidi_scalar", handle, sizeSlot(arena, index), pointerSlot(arena, value));
      return { ...nativeSourceSpan(arena, value, type), scalar: nativeField(arena, value, type, "scalar"),
        level: nativeField(arena, value, type, "level"),
        paragraphLevel: nativeField(arena, value, type, "paragraph_level"),
        paragraphSeparator: nativeField(arena, value, type, "paragraph_separator") !== 0 };
    });
  }

  reorderLine(begin: number, end: number): readonly BidiVisual[] {
    return this.#call((arena, handle) => {
      const line = arena.value("ArgandByteSpan");
      setNativeField(arena, line, "ArgandByteSpan", "begin", toU32(begin));
      setNativeField(arena, line, "ArgandByteSpan", "end", toU32(end));
      const type = "ArgandBidiVisual";
      return readNativeRows(arena, "argand_bidi_reorder_line", type, [handle, line], value =>
        ({ ...nativeSourceSpan(arena, value, type), logicalIndex: nativeField(arena, value, type, "logical_index"),
          displayScalar: nativeField(arena, value, type, "display_scalar"), level: nativeField(arena, value, type, "level") }));
    });
  }

  close(): void {
    if (this.#handle !== 0) {
      this.#call((arena, handle) => arena.call("argand_bidi_destroy", handle));
      this.#handle = 0;
    }
  }
}

function animationCall(runtime: Runtime, arena: RawArena, name: string, ...args: number[]): void {
  const result = arena.call(name, ...args);
  runtime.check(Number(arena.unsigned(result, arena.api.size("ArgandStatus"))) | 0);
}

function withAnimationValue<T>(runtime: Runtime, type: "ArgandPlayback" | "ArgandSpring", bytes: Uint8Array | undefined,
  call: (arena: RawArena, value: number, pointer: number) => T): T {
  return runtime.raw.withArena(arena => {
    const value = arena.value(type);
    if (bytes) arena.write(value, bytes);
    return call(arena, value, pointerSlot(arena, value));
  });
}

function playbackFromNative(runtime: Runtime, arena: RawArena, address: number): Playback {
  const type = "ArgandPlayback";
  const bytes = arena.read(address, arena.api.size(type));
  const transition = (name: string, nowUs: bigint, ...times: bigint[]): Playback =>
    withAnimationValue(runtime, type, bytes, (arena, value, pointer) => {
      animationCall(runtime, arena, name, pointer, timeSlot(arena, nowUs), ...times.map(time => timeSlot(arena, time)));
      return playbackFromNative(runtime, arena, value);
    });
  return Object.freeze<Playback>({
    state: nativeField(arena, address, type, "state") as Playback["state"],
    elapsed(nowUs) {
      return withAnimationValue(runtime, type, bytes, (arena, _value, pointer) => {
        const out = arena.value("uint64_t");
        animationCall(runtime, arena, "argand_playback_elapsed", pointer, timeSlot(arena, nowUs), pointerSlot(arena, out));
        return arena.unsigned(out, arena.api.size("uint64_t"));
      });
    },
    pause: nowUs => transition("argand_playback_pause", nowUs),
    resume: nowUs => transition("argand_playback_resume", nowUs),
    seek: (nowUs, elapsedUs) => transition("argand_playback_seek", nowUs, elapsedUs),
    cancel: nowUs => transition("argand_playback_cancel", nowUs),
  });
}

function springFromNative(runtime: Runtime, arena: RawArena, address: number): Spring {
  const type = "ArgandSpring";
  const bytes = arena.read(address, arena.api.size(type));
  return Object.freeze<Spring>({
    sample(nowUs, reducedMotion = false) {
      return withAnimationValue(runtime, type, bytes, (arena, _value, pointer) => {
        const sample = "ArgandSpringSample";
        const out = arena.value(sample);
        animationCall(runtime, arena, "argand_spring_sample", pointer, timeSlot(arena, nowUs),
          boolSlot(arena, reducedMotion), pointerSlot(arena, out));
        return {
          value: arena.float64(out + arena.api.field(sample, "value").offset),
          velocity: arena.float64(out + arena.api.field(sample, "velocity").offset),
          phase: nativeField(arena, out, sample, "phase") as SpringSample["phase"],
        };
      });
    },
    retarget(nowUs, target, policy) {
      return withAnimationValue(runtime, type, bytes, (arena, value, pointer) => {
        const policySlot = arena.value("ArgandRetargetPolicy");
        arena.setUnsigned(policySlot, arena.api.size("ArgandRetargetPolicy"), BigInt(toU32(policy)));
        animationCall(runtime, arena, "argand_spring_retarget", pointer, timeSlot(arena, nowUs),
          floatSlot(arena, target), policySlot);
        return springFromNative(runtime, arena, value);
      });
    },
  });
}

function thermalStore(arena: RawArena, address: number): ThermalStore {
  const type = "ArgandThermalStore";
  return { heatCapacity: arena.float64(address + arena.api.field(type, "heat_capacity").offset),
    energy: arena.float64(address + arena.api.field(type, "energy").offset) };
}

function nativeNode(scope: RawTree, address: number): Node | undefined {
  return nativeField(scope.arena, address, "ArgandNodeId", "tree") ? scope.adopt(address) : undefined;
}

function nativeGeometry(scope: RawTree, address: number): Geometry {
  const arena = scope.arena;
  const type = "ArgandNodeGeometry";
  return {
    parent: nativeNode(scope, address + arena.api.field(type, "parent").offset),
    bounds: nativeBounds(arena, address + arena.api.field(type, "bounds").offset),
    clip: nativeBounds(arena, address + arena.api.field(type, "clip").offset),
    placed: nativeField(arena, address, type, "placed") !== 0,
    enabled: nativeField(arena, address, type, "enabled") !== 0,
  };
}

const propertyKind = { bool: 0, signed: 1, unsigned: 2, real: 3, text: 4, color: 5 } as const;

type NativeNodes = Pick<RawTree, "arena" | "node">;

function propertyReference(scope: NativeNodes, node: Node, id: number): number {
  const arena = scope.arena;
  const type = "ArgandPropertyRef";
  const reference = arena.value(type);
  const { offset, size } = arena.api.field(type, "node");
  arena.write(reference + offset, arena.read(scope.node(node), size));
  setNativeField(arena, reference, type, "id", toU32(id));
  return reference;
}

function propertyInput(arena: RawArena, input: PropertyValue): number {
  const type = "ArgandValue";
  const address = arena.value(type);
  setNativeField(arena, address, type, "kind", toU32(propertyKind[input.kind]));
  switch (input.kind) {
    case "bool":
      if (typeof input.value !== "boolean") throw new TypeError("Expected a Boolean property value");
      setNativeField(arena, address, type, "as.flag", input.value ? 1 : 0);
      break;
    case "signed": {
      const { offset, size } = arena.api.field(type, "as.i64");
      arena.setUnsigned(address + offset, size, toI64(input.value));
      break;
    }
    case "unsigned": {
      const { offset, size } = arena.api.field(type, "as.u64");
      arena.setUnsigned(address + offset, size, toU64(input.value));
      break;
    }
    case "real":
      arena.setFloat64(address + arena.api.field(type, "as.real").offset, input.value);
      break;
    case "text": {
      const { offset, size } = arena.api.field(type, "as.text");
      arena.write(address + offset, arena.read(arena.byteView(input.value), size));
      break;
    }
    case "color":
      setNativeField(arena, address, type, "as.rgba", packedColor(input.value));
      break;
  }
  return address;
}

function writePropertyRef(scope: NativeNodes, address: number, property: PropertyRef): void {
  copyNativeValue(scope.arena, "ArgandPropertyRef", address, propertyReference(scope, property.node, property.id));
}

function propertyRefArray(scope: NativeNodes, properties: readonly PropertyRef[]): number {
  const arena = scope.arena;
  const type = "ArgandPropertyRef";
  const size = arena.api.size(type);
  const refs = valueArray(arena, type, properties.length);
  for (const [i, property] of properties.entries()) {
    writePropertyRef(scope, refs + i * size, property);
  }
  return refs;
}

function assignmentArray(scope: RawTree, assignments: readonly PropertyAssignment[]): number {
  const arena = scope.arena;
  const type = "ArgandPropertyAssignment";
  const size = arena.api.size(type);
  const property = arena.api.field(type, "property").offset;
  const value = arena.api.field(type, "value").offset;
  const address = valueArray(arena, type, assignments.length);
  for (const [index, assignment] of assignments.entries()) {
    const entry = address + index * size;
    writePropertyRef(scope, entry + property, assignment.property);
    copyNativeValue(arena, "ArgandValue", entry + value, propertyInput(arena, assignment.value));
  }
  return address;
}

function bindingTargetArray(scope: RawTree, targets: readonly BindingTarget[]): number {
  const arena = scope.arena;
  const type = "ArgandBindingTarget";
  const size = arena.api.size(type);
  const property = arena.api.field(type, "property").offset;
  const address = valueArray(arena, type, targets.length);
  for (const [index, target] of targets.entries()) {
    const entry = address + index * size;
    writePropertyRef(scope, entry + property, target.property);
    setNativeField(arena, entry, type, "value", toU32(target.value));
  }
  return address;
}

const bindingSource = { input: 0, property: 1, computed: 2 } as const;

function bindingValueArray(scope: RawTree, values: readonly BindingValue[],
  retain: (compute: BindingCompute) => RawCallbacks): number {
  const arena = scope.arena;
  const type = "ArgandBindingValue";
  const size = arena.api.size(type);
  const address = valueArray(arena, type, values.length);
  for (const [index, value] of values.entries()) {
    const entry = address + index * size;
    setNativeField(arena, entry, type, "kind", toU32(propertyKind[value.kind]));
    setNativeField(arena, entry, type, "source", toU32(bindingSource[value.source]));
    if (value.source === "property") {
      writePropertyRef(scope, entry + arena.api.field(type, "from.property").offset, value.property);
    } else if (value.source === "computed") {
      const deps = Array.from(value.dependencies);
      const indices = valueArray(arena, "size_t", deps.length);
      const indexSize = arena.api.size("size_t");
      for (const [index, dependency] of deps.entries()) {
        arena.setUnsigned(indices + index * indexSize, indexSize, BigInt(toU32(dependency)));
      }
      const handler = retain(value.compute);
      setNativeField(arena, entry, type, "from.computed.dependencies", indices);
      setNativeField(arena, entry, type, "from.computed.count", deps.length);
      setNativeField(arena, entry, type, "from.computed.evaluate", handler.function("ArgandBindingCompute"));
      setNativeField(arena, entry, type, "from.computed.context", handler.context);
    }
  }
  return address;
}

function callbackProperties(runtime: Runtime, frame: RawCallbackFrame, index: number): PropertyValue[] {
  const arena = frame.arena;
  const args = arena.pointer(frame.argument(index));
  const count = Number(arena.unsigned(frame.argument(index + 1), arena.api.size("size_t")));
  const size = arena.api.size("ArgandValue");
  return Array.from({ length: count }, (_, i) => propertyOutput(runtime, arena, args + i * size));
}

function callbackFailureStatus(runtime: Runtime, frame: RawCallbackFrame, code: number): undefined {
  if (code === 0) throw runtime.failure(1);
  const arena = frame.arena;
  const result = arena.value("ArgandResult");
  arena.setUnsigned(result, arena.api.size("ArgandResult"), BigInt(toI32(code)));
  return frame.returnValue(result);
}

function writeCallbackProperty(frame: RawCallbackFrame, outer: RawArena, index: number, value: PropertyValue): void {
  // The callback frame expires before C copies borrowed text.
  const native = propertyInput(outer, value);
  const arena = frame.arena;
  const out = arena.value("ArgandValue");
  copyNativeValue(arena, "ArgandValue", out, native);
  frame.writeOutput(index, out, arena.api.size("ArgandValue"));
}

function bindingEvaluator(runtime: Runtime, compute: BindingCompute, applicationArena: () => RawArena): RawCallbacks {
  if (typeof compute !== "function") throw runtime.failure(1);
  return runtime.raw.callbacks({
    ArgandBindingCompute(frame) {
      const result = synchronousCompositionValue(compute(callbackProperties(runtime, frame, 0)),
        "Binding compute must return synchronously");
      if (typeof result === "number") return callbackFailureStatus(runtime, frame, result);
      writeCallbackProperty(frame, applicationArena(), 2, result);
    },
  });
}

function propertyOutput(runtime: Runtime, arena: RawArena, address: number): PropertyValue {
  const type = "ArgandValue";
  switch (nativeField(arena, address, type, "kind")) {
    case propertyKind.bool:
      return { kind: "bool", value: nativeField(arena, address, type, "as.flag") !== 0 };
    case propertyKind.signed: {
      const { offset, size } = arena.api.field(type, "as.i64");
      return { kind: "signed", value: BigInt.asIntN(64, arena.unsigned(address + offset, size)) };
    }
    case propertyKind.unsigned: {
      const { offset, size } = arena.api.field(type, "as.u64");
      return { kind: "unsigned", value: arena.unsigned(address + offset, size) };
    }
    case propertyKind.real:
      return { kind: "real", value: arena.float64(address + arena.api.field(type, "as.real").offset) };
    case propertyKind.text: {
      const view = address + arena.api.field(type, "as.text").offset;
      return { kind: "text", value: runtime.decode(nativeField(arena, view, "ArgandByteView", "data"),
        nativeField(arena, view, "ArgandByteView", "count")) };
    }
    case propertyKind.color: {
      const { offset, size } = arena.api.field(type, "as.rgba");
      return { kind: "color", value: colorAt(new DataView(arena.read(address + offset, size).buffer), 0) };
    }
    default:
      throw runtime.failure(7);
  }
}

const propertyKindNames = new Map(Object.entries(propertyKind).map(([kind, code]) => [code as number, kind as PropertyValue["kind"]]));
const propertyInvalidations = new Map(Object.entries(invalidationCode).map(([kind, code]) => [code as number, kind as Invalidation]));

function propertyProvider(runtime: Runtime, descriptors: ReadonlyMap<number, PropertyDescriptor>,
  failure: (phase: CallbackFailure["phase"], cause: unknown) => void): RawCallbacks {
  const pending = new Map<number, unknown>();
  const id = (frame: RawCallbackFrame) =>
    Number(frame.arena.unsigned(frame.argument(0), frame.arena.api.size("ArgandPropertyId")));
  const invoke = (frame: RawCallbackFrame, phase: "propertyRead" | "propertyPrepare" | "propertyFinish",
    work: () => undefined): undefined => {
    try {
      return runtime.withoutComponentContext(work);
    } catch (cause) {
      failure(phase, cause);
      if (phase !== "propertyFinish") return callbackFailureStatus(runtime, frame, 9);
    }
  };
  const handlers = runtime.raw.callbacks({
    ArgandPropertyProviderRead(frame) {
      return invoke(frame, "propertyRead", () => {
        const descriptor = descriptors.get(id(frame))!;
        const value = synchronousCompositionValue(descriptor.read(), "Property read must return synchronously");
        if (typeof value === "number") return callbackFailureStatus(runtime, frame, value);
        const arena = frame.arena;
        return frame.returnValue(arena.call("argand_property_output_set", frame.argument(1), propertyInput(arena, value)));
      });
    },
    ArgandPropertyProviderPrepare(frame) {
      return invoke(frame, "propertyPrepare", () => {
        const prepare = descriptors.get(id(frame))!.prepare;
        if (!prepare) return undefined;
        const arena = frame.arena;
        const result = synchronousCompositionValue(prepare(propertyOutput(runtime, arena, frame.argument(1))),
          "Property preparation must return synchronously");
        if (result === undefined || result === 0) return undefined;
        if (typeof result === "number") return callbackFailureStatus(runtime, frame, result);
        const token = pending.size + 1;
        const prepared = result.prepared;
        frame.writeOutput(2, pointerSlot(arena, token), arena.api.size("pointer"));
        pending.set(token, prepared);
        return undefined;
      });
    },
    ArgandPropertyProviderFinish(frame) {
      return invoke(frame, "propertyFinish", () => {
        const arena = frame.arena;
        const token = arena.pointer(frame.argument(2));
        const prepared = pending.get(token);
        pending.delete(token);
        const value = propertyOutput(runtime, arena, frame.argument(1));
        const commit = arena.unsigned(frame.argument(3), arena.api.size("_Bool")) !== 0n;
        const finish = descriptors.get(id(frame))!.finish!;
        synchronousCompositionValue(finish(value, prepared, commit), "Property finish must return synchronously");
        return undefined;
      });
    },
    ArgandPropertyProviderRelease() {
      pending.clear();
      handlers.close();
    },
  });
  return handlers;
}

class OwnedStateSnapshot implements StateSnapshot {
  readonly #runtime: Runtime;
  #handle: number;
  #uses = 0;
  #closed = false;

  constructor(runtime: Runtime, handle: number) {
    this.#runtime = runtime;
    this.#handle = handle;
  }

  static use<T>(runtime: Runtime, snapshot: StateSnapshot, call: (handle: number) => T): T {
    if (!snapshot || typeof snapshot !== "object" || !(#handle in snapshot) || snapshot.#runtime !== runtime) {
      throw runtime.failure(1);
    }
    return snapshot.#use(call);
  }

  #use<T>(call: (handle: number) => T): T {
    if (this.#closed) throw this.#runtime.failure(5);
    this.#uses++;
    try {
      return call(this.#handle);
    } finally {
      this.#uses--;
      this.#destroyIfUnused();
    }
  }

  get bytes(): Uint8Array {
    return this.#use(handle => this.#runtime.raw.withArena(arena => {
      const view = arena.call("argand_state_snapshot_bytes", pointerSlot(arena, handle));
      return readByteViewBytes(arena, view);
    }));
  }

  #destroyIfUnused(): void {
    if (!this.#closed || this.#uses || !this.#handle) return;
    this.#runtime.raw.withArena(arena => arena.call("argand_state_snapshot_destroy", pointerSlot(arena, this.#handle)));
    this.#handle = 0;
  }

  close(): void {
    this.#closed = true;
    this.#destroyIfUnused();
  }
}

function importStateSnapshot(runtime: Runtime, bytes: Uint8Array): StateSnapshot {
  if (!ArrayBuffer.isView(bytes) || Object.prototype.toString.call(bytes) !== "[object Uint8Array]") {
    throw runtime.failure(1);
  }
  return runtime.raw.withArena(arena => {
    const out = arena.value("pointer");
    arena.result("argand_state_snapshot_import", pointerSlot(arena, 0), arena.byteView(bytes), pointerSlot(arena, out));
    return new OwnedStateSnapshot(runtime, arena.pointer(out));
  });
}

function writeByteSpan(arena: RawArena, address: number, span: ByteSpan): void {
  setNativeField(arena, address, "ArgandByteSpan", "begin", toU32(span.begin));
  setNativeField(arena, address, "ArgandByteSpan", "end", toU32(span.end));
}

function writeStyleTags(arena: RawArena, address: number, type: string,
  value: Pick<StyleElement, "role" | "region">): void {
  setNativeField(arena, address, type, "role", toU64(value.role ?? 0n));
  setNativeField(arena, address, type, "region", toU64(value.region ?? 0n));
}

function writeStyleElement(arena: RawArena, address: number, element: StyleElement): void {
  const type = "ArgandStyleElement";
  writeStyleTags(arena, address, type, element);
  setNativeField(arena, address, type, "states", toU64(element.states ?? 0n));
}

function writeStyleCondition(arena: RawArena, address: number, condition: StyleCondition): void {
  const type = "ArgandStyleCondition";
  writeStyleTags(arena, address, type, condition);
  setNativeField(arena, address, type, "require", toU64(condition.require ?? 0n));
  setNativeField(arena, address, type, "forbid", toU64(condition.forbid ?? 0n));
}

const styleRelation = { self: 0, parent: 1, ancestor: 2 } as const;

function writeStyleSelector(runtime: Runtime, arena: RawArena, address: number, selector: StyleSelector): void {
  const type = "ArgandStyleSelector";
  writeStyleCondition(arena, address + arena.api.field(type, "subject").offset, selector.subject ?? {});
  writeStyleCondition(arena, address + arena.api.field(type, "ancestor").offset, selector.ancestor ?? {});
  setNativeField(arena, address, type, "relation", enumCode(runtime, styleRelation, selector.relation ?? "self"));
  setNativeField(arena, address, type, "text_region", toU64(selector.textRegion ?? 0n));
  setNativeField(arena, address, type, "cluster_id", toU64(selector.clusterId ?? 0n));
  const bytes = selector.bytes;
  if (bytes !== undefined) {
    setNativeField(arena, address, type, "match_bytes", 1);
    writeByteSpan(arena, address + arena.api.field(type, "bytes").offset, bytes);
  }
  const characters = selector.characters;
  if (characters !== undefined) {
    setNativeField(arena, address, type, "match_characters", 1);
    setNativeField(arena, address, type, "first_scalar", toU32(characters.first));
    setNativeField(arena, address, type, "last_scalar", toU32(characters.last));
  }
}

function createStyleSheet(runtime: Runtime, rules: readonly StyleRule[]): StyleSheet {
  return runtime.raw.withArena(arena => {
    const entries = Array.from(rules);
    const type = "ArgandStyleRule";
    const size = arena.api.size(type);
    const selector = arena.api.field(type, "selector").offset;
    const value = arena.api.field(type, "value").offset;
    const data = valueArray(arena, type, entries.length);
    for (const [i, rule] of entries.entries()) {
      const entry = data + i * size;
      writeStyleSelector(runtime, arena, entry + selector, rule.selector ?? {});
      setNativeField(arena, entry, type, "property", toU32(rule.property));
      setNativeField(arena, entry, type, "override", rule.override ? 1 : 0);
      copyNativeValue(arena, "ArgandValue", entry + value, propertyInput(arena, rule.value));
    }
    const out = arena.value("pointer");
    arena.result("argand_style_sheet_create", pointerSlot(arena, 0), pointerSlot(arena, data), sizeSlot(arena, entries.length),
      pointerSlot(arena, out));
    return new OwnedStyleSheet(runtime, arena.pointer(out));
  });
}

class OwnedStyleSheet implements StyleSheet {
  readonly #runtime: Runtime;
  #handle: number;
  #uses = 0;
  #closed = false;

  constructor(runtime: Runtime, handle: number) {
    this.#runtime = runtime;
    this.#handle = handle;
  }

  static acquire(runtime: Runtime, sheet: StyleSheet): { handle: number; release: () => void } {
    if (!sheet || typeof sheet !== "object" || !(#handle in sheet) || sheet.#runtime !== runtime) {
      throw runtime.failure(1);
    }
    if (sheet.#closed) throw runtime.failure(5);
    sheet.#uses++;
    return {
      handle: sheet.#handle,
      release: () => {
        sheet.#uses--;
        sheet.#destroyIfUnused();
      },
    };
  }

  #destroyIfUnused(): void {
    if (!this.#closed || this.#uses || !this.#handle) return;
    this.#runtime.raw.withArena(arena => arena.call("argand_style_sheet_destroy", pointerSlot(arena, this.#handle)));
    this.#handle = 0;
  }

  close(): void {
    this.#closed = true;
    this.#destroyIfUnused();
  }
}

function withStyleSheets<T>(runtime: Runtime, arena: RawArena, address: number,
  sheets: readonly StyleSheet[], call: () => T): T {
  const entries = Array.from(sheets);
  const size = arena.api.size("pointer");
  const items = valueArray(arena, "pointer", entries.length);
  const releases: (() => void)[] = [];
  try {
    for (const [index, sheet] of entries.entries()) {
      const { handle, release } = OwnedStyleSheet.acquire(runtime, sheet);
      releases.push(release);
      arena.setPointer(items + index * size, handle);
    }
    setNativeField(arena, address, "ArgandStyleSheets", "items", items);
    setNativeField(arena, address, "ArgandStyleSheets", "count", entries.length);
    return call();
  } finally {
    for (let index = releases.length - 1; index >= 0; index--) releases[index]();
  }
}

function writeStylePath(arena: RawArena, address: number, path: StylePath): void {
  const type = "ArgandStylePath";
  writeStyleElement(arena, address + arena.api.field(type, "element").offset, path.element ?? {});
  const entries = Array.from(path.ancestors ?? []);
  const size = arena.api.size("ArgandStyleElement");
  const data = valueArray(arena, "ArgandStyleElement", entries.length);
  for (const [i, ancestor] of entries.entries()) writeStyleElement(arena, data + i * size, ancestor);
  setNativeField(arena, address, type, "ancestors", data);
  setNativeField(arena, address, type, "ancestor_count", entries.length);
}

function writeStyleRegions(arena: RawArena, address: number, containerType: string, regions: readonly StyleRegion[]): void {
  const entries = Array.from(regions);
  const type = "ArgandStyleRegion";
  const size = arena.api.size(type);
  const bytes = arena.api.field(type, "bytes").offset;
  const data = valueArray(arena, type, entries.length);
  for (const [i, region] of entries.entries()) {
    const entry = data + i * size;
    setNativeField(arena, entry, type, "tag", toU64(region.tag));
    writeByteSpan(arena, entry + bytes, region.bytes);
  }
  setNativeField(arena, address, containerType, "regions", data);
  setNativeField(arena, address, containerType, "region_count", entries.length);
}

function resolveStyle(runtime: Runtime, sheets: readonly StyleSheet[], subject: StyleSubject,
  property: number): PropertyValue | undefined {
  return runtime.raw.withArena(arena => {
    const type = "ArgandStyleSubject";
    const input = arena.value(type);
    writeStylePath(arena, input + arena.api.field(type, "path").offset, subject.path ?? {});
    copyNativeValue(arena, "ArgandByteView", input + arena.api.field(type, "source").offset,
      arena.byteView(subject.source ?? ""));
    const text = subject.text;
    if (text !== undefined) writeByteSpan(arena, input + arena.api.field(type, "text").offset, text);
    setNativeField(arena, input, type, "cluster_id", toU64(subject.clusterId ?? 0n));
    writeStyleRegions(arena, input, type, subject.regions ?? []);
    const nativeSheets = arena.value("ArgandStyleSheets");
    const propertySlot = enumSlot(arena, "ArgandPropertyId", property);
    const matched = boolSlot(arena, false);
    const out = arena.value("ArgandValue");
    return withStyleSheets(runtime, arena, nativeSheets, sheets, () => {
      arena.result("argand_style_resolve", nativeSheets, pointerSlot(arena, input), propertySlot,
        pointerSlot(arena, matched), pointerSlot(arena, out));
      return arena.unsigned(matched, arena.api.size("_Bool")) !== 0n ? propertyOutput(runtime, arena, out) : undefined;
    });
  });
}

function drawStyledText(runtime: Runtime, arena: RawArena, name: string, view: number, at: Point,
  layout: TextLayout, options: TextPaintOptions, styles: TextStyles, beforeDraw?: () => void): void {
  const type = "ArgandTextStyles";
  const spec = arena.value(type);
  const position = cellPointSlot(arena, at);
  const settings = textPaintOptions(runtime, arena, options);
  writeStylePath(arena, spec + arena.api.field(type, "path").offset, styles.path ?? {});
  writeStyleRegions(arena, spec, type, styles.regions ?? []);
  withStyleSheets(runtime, arena, spec + arena.api.field(type, "sheets").offset, styles.sheets, () => {
    beforeDraw?.();
    OwnedTextLayout.use(runtime, layout, handle =>
      arena.result(name, view, position, pointerSlot(arena, handle), settings, pointerSlot(arena, spec)));
  });
}

function intentFieldArray(arena: RawArena, fields: readonly IntentField[]): number {
  const type = "ArgandIntentField";
  const size = arena.api.size(type);
  const value = arena.api.field(type, "value").offset;
  const address = valueArray(arena, type, fields.length);
  for (const [index, field] of fields.entries()) {
    const out = address + index * size;
    setNativeField(arena, out, type, "id", toU32(field.id));
    copyNativeValue(arena, "ArgandValue", out + value, propertyInput(arena, field.value));
  }
  return address;
}

/** An intent as the tree had it, for a native decoder. */
function eventIntentInput(arena: RawArena, intent: EventIntent): number {
  const type = "ArgandEventIntentView", viewType = "ArgandIntentView", out = arena.value(type);
  const view = out + arena.api.field(type, "intent").offset;
  setNativeField(arena, view, viewType, "kind", toU32(intent.kind));
  setTextField(arena, view, viewType, "payload", intent.payload);
  if (intent.payloadKind === "fields") {
    setNativeField(arena, out, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS")!);
    setNativeField(arena, out, type, "fields", intentFieldArray(arena, intent.fields));
    setNativeField(arena, out, type, "field_count", intent.fields.length);
  }
  return out;
}

function readEventIntent(runtime: Runtime, arena: RawArena, address: number,
  node: (address: number) => Node | undefined): EventIntent {
  const type = "ArgandEventIntentView";
  const viewType = "ArgandIntentView";
  const intent = address + arena.api.field(type, "intent").offset;
  const view = intent + arena.api.field(viewType, "payload").offset;
  const common = {
    source: node(intent + arena.api.field(viewType, "source").offset),
    kind: nativeField(arena, intent, viewType, "kind"),
    payload: readByteViewBytes(arena, view),
  };
  if (nativeField(arena, address, type, "payload_kind") === 0) return { ...common, payloadKind: "bytes" };
  const fieldType = "ArgandIntentField";
  const size = arena.api.size(fieldType);
  const value = arena.api.field(fieldType, "value").offset;
  const data = nativeField(arena, address, type, "fields");
  const count = nativeField(arena, address, type, "field_count");
  const fields = Array.from({ length: count }, (_, i) => {
    const entry = data + i * size;
    return { id: nativeField(arena, entry, fieldType, "id"), value: propertyOutput(runtime, arena, entry + value) };
  });
  return { ...common, payloadKind: "fields", fields };
}

function readObservedInput(runtime: Runtime, arena: RawArena, address: number): ObservedInput {
  const type = "ArgandEvent";
  const kind = nativeField(arena, address, type, "kind") as EventKindValue;
  const at = (field: string) => address + arena.api.field(type, "data." + field).offset;
  switch (kind) {
    case EventKind.key: {
      const key = at("key");
      return { kind, key: { code: nativeField(arena, key, "ArgandKeyInput", "key"),
        modifiers: nativeField(arena, key, "ArgandKeyInput", "modifiers"),
        state: nativeField(arena, key, "ArgandKeyInput", "state"),
        ...nonzero("place", nativeField(arena, key, "ArgandKeyInput", "place")) } };
    }
    case EventKind.text:
    case EventKind.paste:
      return { kind, text: readByteView(runtime, arena, at("text")) };
    case EventKind.pointerDown:
    case EventKind.pointerMove:
    case EventKind.pointerUp: {
      const pointer = at("pointer");
      const pointerType = "ArgandPointerInput";
      const id = arena.api.field(pointerType, "id");
      return { kind, pointer: arena.unsigned(pointer + id.offset, id.size),
        at: nativeField(arena, pointer, pointerType, "has_position")
          ? nativeCellPoint(arena, pointer + arena.api.field(pointerType, "position").offset) : undefined,
        button: nativeField(arena, pointer, pointerType, "button"),
        pressed: nativeField(arena, pointer, pointerType, "pressed"),
        modifiers: nativeField(arena, pointer, pointerType, "modifiers"), ...readPointerDevice(arena, pointer) };
    }
    case EventKind.wheel: {
      const wheel = at("wheel");
      const wheelType = "ArgandWheelInput";
      return { kind, at: nativeCellPoint(arena, wheel + arena.api.field(wheelType, "position").offset),
        dx: nativeField(arena, wheel, wheelType, "dx", true),
        dy: nativeField(arena, wheel, wheelType, "dy", true),
        modifiers: nativeField(arena, wheel, wheelType, "modifiers"),
        ...nativeField(arena, wheel, wheelType, "cells") && { cells: true } };
    }
    case EventKind.pointerCancel: {
      const cancel = at("pointer_cancel");
      const id = arena.api.field("ArgandPointerCancel", "id");
      return { kind, pointer: arena.unsigned(cancel + id.offset, id.size),
        reason: nativeField(arena, cancel, "ArgandPointerCancel", "reason") };
    }
    case EventKind.hostCancel:
      return { kind, reason: nativeField(arena, address, type, "data.reason") };
    case EventKind.resize:
      return { kind, size: nativeSize(arena, at("resize")) };
    case EventKind.focusGain:
    case EventKind.focusLoss:
    case EventKind.copy:
    case EventKind.cut:
    case EventKind.selectAll:
      return { kind };
    default:
      throw runtime.failure(1);
  }
}

interface EventScope {
  readonly context: number;
  observe(): RuleEvent;
  node(arena: RawArena, node: Node): number;
  fail(phase: "eventPredicate" | "eventDerive", cause: unknown): void;
}

function eventRuleHandlers(runtime: Runtime, outer: RawArena, event: EventScope,
  predicate: EventPredicate | undefined, derives: readonly EventDerive[]): RawCallbacks {
  let next = 0;
  const handlers: Record<string, (frame: RawCallbackFrame) => undefined> = {};
  if (predicate) handlers.ArgandEventPredicate = frame => {
    try {
      const matched = synchronousCompositionValue(predicate(event.observe(), callbackProperties(runtime, frame, 1)),
        "Event predicate must return synchronously");
      if (typeof matched === "number") return callbackFailureStatus(runtime, frame, matched);
      if (typeof matched !== "boolean") throw new TypeError("Expected a Boolean event predicate");
      frame.writeOutput(3, boolSlot(frame.arena, matched), frame.arena.api.size("_Bool"));
      return undefined;
    } catch (cause) {
      event.fail("eventPredicate", cause);
      return callbackFailureStatus(runtime, frame, 9);
    }
  };
  if (derives.length) handlers.ArgandEventDerive = frame => {
    try {
      const result = synchronousCompositionValue(derives[next++](event.observe(), callbackProperties(runtime, frame, 1)),
        "Event derivation must return synchronously");
      if (typeof result === "number") return callbackFailureStatus(runtime, frame, result);
      writeCallbackProperty(frame, outer, 3, result);
      return undefined;
    } catch (cause) {
      event.fail("eventDerive", cause);
      return callbackFailureStatus(runtime, frame, 9);
    }
  };
  return runtime.raw.callbacks(handlers);
}

function applyEventRules(runtime: Runtime, event: EventScope, rules: readonly EventRule[]): number {
  const callbacks: RawCallbacks[] = [];
  try {
    return runtime.raw.withArena(arena => {
      const items = Array.from(rules);
      const type = "ArgandEventRule";
      const size = arena.api.size(type);
      const rulesData = valueArray(arena, type, items.length);
      const observed = event.observe();
      for (const [index, rule] of items.entries()) {
        const address = rulesData + index * size;
        const kind = toU32(rule.event);
        const phase = toU32(rule.phase);
        const properties = Array.from(rule.properties ?? []);
        const propertyType = "ArgandPropertyRef";
        const propertySize = arena.api.size(propertyType);
        const propertyData = valueArray(arena, propertyType, properties.length);
        if (kind === observed.input.kind && phase === observed.phase) {
          const nodes = { arena, node: (node: Node) => event.node(arena, node) };
          for (const [i, property] of properties.entries()) {
            writePropertyRef(nodes, propertyData + i * propertySize, property);
          }
        }

        const fields = Array.from(rule.fields ?? []);
        const fieldType = "ArgandEventFieldRule";
        const fieldSize = arena.api.size(fieldType);
        const fieldData = valueArray(arena, fieldType, fields.length);
        const derives = fields.map(field => field.derive);
        const predicate = rule.predicate;
        if (predicate !== undefined && typeof predicate !== "function") throw runtime.failure(1);
        if (predicate || fields.length) {
          const handler = eventRuleHandlers(runtime, arena, event, predicate, derives);
          callbacks.push(handler);
          setNativeField(arena, address, type, "context", handler.context);
          if (predicate) setNativeField(arena, address, type, "predicate", handler.function("ArgandEventPredicate"));
          for (const [i, field] of fields.entries()) {
            const entry = fieldData + i * fieldSize;
            setNativeField(arena, entry, fieldType, "id", toU32(field.id));
            setNativeField(arena, entry, fieldType, "kind", toU32(propertyKind[field.kind]));
            if (typeof derives[i] === "function") {
              setNativeField(arena, entry, fieldType, "derive", handler.function("ArgandEventDerive"));
            }
          }
        }
        setNativeField(arena, address, type, "event", kind);
        setNativeField(arena, address, type, "phase", phase);
        setNativeField(arena, address, type, "properties", propertyData);
        setNativeField(arena, address, type, "property_count", properties.length);
        setNativeField(arena, address, type, "intent_kind", toU32(rule.intentKind));
        setNativeField(arena, address, type, "fields", fieldData);
        setNativeField(arena, address, type, "field_count", fields.length);
      }
      const emitted = sizeSlot(arena, 0);
      arena.result("argand_event_apply_rules", pointerSlot(arena, event.context), pointerSlot(arena, rulesData),
        sizeSlot(arena, items.length), pointerSlot(arena, emitted));
      return Number(arena.unsigned(emitted, arena.api.size("size_t")));
    });
  } finally {
    for (const handler of callbacks) handler.close();
  }
}

function readCaret(arena: RawArena, address: number): Caret {
  return {
    offset: nativeField(arena, address, "ArgandCaret", "offset"),
    affinity: nativeField(arena, address, "ArgandCaret", "affinity") === 0 ? "leading" : "trailing",
  };
}

function writeCaret(arena: RawArena, address: number, caret: Caret): void {
  setNativeField(arena, address, "ArgandCaret", "offset", toU32(caret.offset));
  setNativeField(arena, address, "ArgandCaret", "affinity", toU32(({ leading: 0, trailing: 1 })[caret.affinity]));
}

const editorMove = {
  previousCluster: 0, nextCluster: 1, lineStart: 2, lineEnd: 3, documentStart: 4, documentEnd: 5,
  rowUp: 6, rowDown: 7, lineFirst: 8, lineLast: 9, wordNext: 10, wordPrevious: 11, wordEnd: 12,
} as const;

function readByteViewBytes(arena: RawArena, address: number): Uint8Array {
  return arena.read(nativeField(arena, address, "ArgandByteView", "data"),
    nativeField(arena, address, "ArgandByteView", "count"));
}

function readByteView(runtime: Runtime, arena: RawArena, address: number): string {
  return runtime.decode(nativeField(arena, address, "ArgandByteView", "data"),
    nativeField(arena, address, "ArgandByteView", "count"));
}

function editorKeyMap(arena: RawArena, map: EditorKeyMap, registers: number): number {
  const type = "ArgandEditorKeyMap";
  const address = arena.value(type);
  const data = map.bindings;
  const count = data.length;
  const bindingType = "ArgandEditorBinding";
  const size = arena.api.size(bindingType);
  const entries = count ? arena.allocate(count * size) : 0;
  for (let index = 0; index < count; index++) {
    const binding = data[index];
    const entry = entries + index * size;
    const chord = entry + arena.api.field(bindingType, "chord").offset;
    setNativeField(arena, chord, "ArgandKeyChord", "key", toU32(binding.chord.code));
    setNativeField(arena, chord, "ArgandKeyChord", "modifiers", toU32(binding.chord.modifiers ?? 0));
    setNativeField(arena, entry, bindingType, "action", toU32(binding.action));
    setNativeField(arena, entry, bindingType, "move", toU32(editorMove[binding.move ?? "previousCluster"]));
    setNativeField(arena, entry, bindingType, "slot", toU32(binding.slot ?? 0));
    setNativeField(arena, entry, bindingType, "extend", binding.extend ? 1 : 0);
    setNativeField(arena, entry, bindingType, "repeat", binding.repeat ? 1 : 0);
  }
  setNativeField(arena, address, type, "bindings", entries);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "registers", registers);
  return pointerSlot(arena, address);
}

class EditorResource {
  #handle: number;
  #owner?: object;
  #views = 0;
  #closed = false;

  constructor(readonly runtime: Runtime, handle: number,
              private readonly destroy: "argand_editor_destroy" | "argand_editor_registers_destroy" | "argand_modal_editor_destroy",
              private readonly destroyed?: () => void) {
    this.#handle = handle;
  }

  use<T>(call: (handle: number) => T): T {
    if (this.#closed) throw this.runtime.failure(5);
    this.borrow(this);
    try {
      return call(this.#handle);
    } finally {
      this.release(this);
    }
  }

  borrow(owner: object): void {
    if (this.#owner !== undefined && this.#owner !== owner) throw this.runtime.failure(6);
    if (this.#owner === this) throw this.runtime.failure(6);
    this.#owner = owner;
  }

  release(owner: object): void {
    if (this.#owner === owner) this.#owner = undefined;
  }

  retainView(owner: object): number {
    if (this.#closed) throw this.runtime.failure(5);
    this.borrow(owner);
    this.#views++;
    return this.#handle;
  }

  dropView(): void {
    this.#views--;
    this.#destroyClosedHandle();
  }

  close(): void {
    if (this.#owner === this) throw this.runtime.failure(6);
    this.#closed = true;
    this.#destroyClosedHandle();
  }

  #destroyClosedHandle(): void {
    if (this.#closed && this.#views === 0 && this.#handle) {
      this.runtime.raw.withArena(arena => arena.call(this.destroy, pointerSlot(arena, this.#handle)));
      this.#handle = 0;
      this.destroyed?.();
    }
  }
}

const editorResources = new WeakMap<Editor, EditorResource>();
const modalResources = new WeakMap<ModalEditor, EditorResource>();

/** Vim-style modal editing over an editor, which it keeps alive until closed. */
export interface ModalEditor {
  /** Handle one key, text or paste event; reports whether it was consumed. Refused keys throw and change nothing. */
  input(event: HostEvent, rows?: (caret: number, direction: -1 | 1) => number): boolean;
  readonly mode: number;
  setMode(mode: number): void;
  readonly commandLine: string;
  readonly message: string;
  setMessage(message: Utf8): void;
  /** A register's text and whether it holds whole lines; name is one character. */
  register(name: string): { readonly text: string; readonly linewise: boolean };
  readonly pending: { readonly count: number; readonly register: string; readonly operating: boolean; readonly naming: boolean };
  /** Undo or redo steps with the carets the modal editor recorded. */
  history(redo: boolean, steps?: number): void;
  close(): void;
}

class OwnedModalEditor implements ModalEditor {
  readonly #resource: EditorResource;
  readonly #editor: EditorResource;
  readonly #runtime: Runtime;
  readonly #failures: CallbackFailure[];

  constructor(runtime: Runtime, handle: number, editor: EditorResource, registrations: Registration[],
    failures: CallbackFailure[]) {
    this.#runtime = runtime;
    this.#editor = editor;
    this.#failures = failures;
    this.#resource = new EditorResource(runtime, handle, "argand_modal_editor_destroy", () => {
      for (const registration of registrations) registration.close();
      editor.dropView();
    });
    modalResources.set(this, this.#resource);
  }

  #use<T>(call: (arena: RawArena, modal: number) => T): T {
    return this.#resource.use(handle => {
      this.#editor.borrow(this.#resource);
      try {
        return this.#runtime.raw.withArena(arena => {
          try {
            return call(arena, pointerSlot(arena, handle));
          } catch (cause) {
            const causes = this.#failures.splice(0);
            if (causes.length) throw new CallError(cause instanceof NativeError ? cause : null, causes);
            throw cause;
          }
        });
      } finally {
        this.#editor.release(this.#resource);
      }
    });
  }

  input(event: HostEvent, rows?: (caret: number, direction: -1 | 1) => number): boolean {
    let view: RawCallbacks | undefined;
    try {
      return this.#use((arena, modal) => {
        const native = arena.value("ArgandEvent");
        writeEvent(arena, native, 0n, event);
        let viewSlot = pointerSlot(arena, 0);
        if (rows) {
          view = this.#runtime.raw.callbacks({
            "ArgandModalView.row": frame => {
              const local = frame.arena;
              try {
                const caret = Number(local.unsigned(frame.argument(0), local.api.size("size_t")));
                const direction = Number(BigInt.asIntN(32, local.unsigned(frame.argument(1), 4))) < 0 ? -1 : 1;
                const out = local.value("size_t");
                local.setUnsigned(out, local.api.size("size_t"), BigInt(toU32(rows(caret, direction))));
                frame.writeOutput(2, out, local.api.size("size_t"));
              } catch (cause) {
                this.#failures.push({ phase: "modalExecute", cause });
                const status = local.value("ArgandResult");
                local.setUnsigned(status, local.api.size("ArgandResult"), 9n);
                return frame.returnValue(status);
              }
              return undefined;
            },
          });
          const record = arena.value("ArgandModalView");
          setNativeField(arena, record, "ArgandModalView", "row", view.function("ArgandModalView.row"));
          setNativeField(arena, record, "ArgandModalView", "user", view.context);
          viewSlot = pointerSlot(arena, record);
        }
        const handled = arena.value("_Bool");
        arena.result("argand_modal_editor_input", modal, pointerSlot(arena, native), viewSlot, pointerSlot(arena, handled));
        return arena.unsigned(handled, arena.api.size("_Bool")) !== 0n;
      });
    } finally {
      view?.close();
    }
  }

  get mode(): number {
    return this.#use((arena, modal) => Number(arena.unsigned(arena.call("argand_modal_editor_mode", modal), 4)));
  }

  setMode(mode: number): void {
    this.#use((arena, modal) => {
      const slot = arena.value("uint32_t");
      arena.setUnsigned(slot, 4, BigInt(toU32(mode)));
      arena.result("argand_modal_editor_set_mode", modal, slot);
    });
  }

  get commandLine(): string {
    return this.#use((arena, modal) => readByteView(this.#runtime, arena, arena.call("argand_modal_editor_command_line", modal)));
  }

  get message(): string {
    return this.#use((arena, modal) => readByteView(this.#runtime, arena, arena.call("argand_modal_editor_message", modal)));
  }

  setMessage(message: Utf8): void {
    this.#use((arena, modal) => arena.result("argand_modal_editor_set_message", modal, arena.byteView(message)));
  }

  register(name: string): { readonly text: string; readonly linewise: boolean } {
    return this.#use((arena, modal) => {
      const scalar = name.codePointAt(0);
      if (scalar === undefined || [...name].length !== 1) throw this.#runtime.failure(1);
      const slot = arena.value("uint32_t"), text = arena.value("ArgandByteView"), linewise = arena.value("_Bool");
      arena.setUnsigned(slot, 4, BigInt(scalar));
      arena.result("argand_modal_editor_register", modal, slot, pointerSlot(arena, text), pointerSlot(arena, linewise));
      return { text: readByteView(this.#runtime, arena, text), linewise: arena.unsigned(linewise, arena.api.size("_Bool")) !== 0n };
    });
  }

  get pending() {
    return this.#use((arena, modal) => {
      const type = "ArgandModalPending", out = arena.call("argand_modal_editor_pending", modal);
      const scalar = nativeField(arena, out, type, "register_name");
      return { count: nativeField(arena, out, type, "count"), register: scalar ? String.fromCodePoint(scalar) : "",
        operating: nativeField(arena, out, type, "operating") !== 0, naming: nativeField(arena, out, type, "naming") !== 0 };
    });
  }

  history(redo: boolean, steps = 1): void {
    this.#use((arena, modal) => {
      const count = arena.value("uint32_t");
      arena.setUnsigned(count, 4, BigInt(toU32(steps)));
      arena.result("argand_modal_editor_history", modal, boolSlot(arena, redo), count);
    });
  }

  close(): void {
    this.#resource.close();
  }
}

function createModalEditor(runtime: Runtime, editor: Editor, options: ModalEditorOptions): ModalEditor {
  const resource = sameRuntimeResource(runtime, editorResources.get(editor));
  const registrations: Registration[] = [], failures: CallbackFailure[] = [];
  const host: HookHost = { raw: runtime.raw, fail: (phase, cause) => failures.push({ phase, cause }),
    paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) };
  const lasting = runtime.raw.openArena();
  let retained = false;
  try {
    const token = {};
    const handle = resource.retainView(token);
    resource.release(token);
    retained = true;
    const record = lasting.value("ArgandModalOptions");
    writeModalOptions(host, lasting, record, options, registration => registrations.push(registration), (frame, line, modal) => {
      options.execute!.call(options, line, { setMessage(message) {
        frame.arena.result("argand_modal_editor_set_message", pointerSlot(frame.arena, modal), frame.arena.byteView(message));
      } });
    });
    const out = lasting.value("pointer");
    lasting.result("argand_modal_editor_create", pointerSlot(lasting, 0), pointerSlot(lasting, handle),
      pointerSlot(lasting, record), pointerSlot(lasting, out));
    // Mode tables and bindings are copied; mode labels, the not-found message and the
    // callbacks are borrowed, so they live as long as the modal editor.
    registrations.push(new Registration(undefined, undefined, [], lasting));
    return new OwnedModalEditor(runtime, lasting.pointer(out), resource, registrations, failures);
  } catch (cause) {
    for (const registration of registrations) registration.close();
    if (retained) resource.dropView();
    lasting.close();
    throw cause;
  }
}
const registerResources = new WeakMap<EditorRegisters, EditorResource>();

function sameRuntimeResource(runtime: Runtime, resource: EditorResource | undefined): EditorResource {
  if (!resource || resource.runtime !== runtime) throw runtime.failure(1);
  return resource;
}

class OwnedEditorRegisters implements EditorRegisters {
  readonly #resource: EditorResource;

  constructor(runtime: Runtime, handle: number) {
    this.#resource = new EditorResource(runtime, handle, "argand_editor_registers_destroy");
    registerResources.set(this, this.#resource);
  }

  read(slot: number): EditorRegisterValue {
    const resource = this.#resource;
    return resource.use(handle => resource.runtime.raw.withArena(arena => {
      const type = "ArgandEditorRegisterValue";
      const out = arena.value(type);
      arena.result("argand_editor_register_read", pointerSlot(arena, handle), sizeSlot(arena, slot), pointerSlot(arena, out));
      return {
        text: readByteView(resource.runtime, arena, out + arena.api.field(type, "text").offset),
        occupied: nativeField(arena, out, type, "occupied") !== 0,
      };
    }));
  }

  write(slot: number, value: Utf8): void {
    const resource = this.#resource;
    resource.use(handle => resource.runtime.raw.withArena(arena =>
      arena.result("argand_editor_register_write", pointerSlot(arena, handle), sizeSlot(arena, slot), arena.byteView(value))));
  }

  close(): void { this.#resource.close(); }
}

class OwnedEditor implements Editor {
  readonly #resource: EditorResource;

  constructor(private readonly runtime: Runtime, handle: number) {
    this.#resource = new EditorResource(runtime, handle, "argand_editor_destroy");
    editorResources.set(this, this.#resource);
  }

  #call<T>(call: (arena: RawArena, editor: number) => T): T {
    return this.#resource.use(handle => this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle))));
  }

  get value(): string {
    return this.#call((arena, editor) =>
      readByteView(this.runtime, arena, arena.call("argand_text_bytes", arena.call("argand_editor_text", editor))));
  }

  get selection(): Selection {
    return this.#call((arena, editor) => {
      const result = arena.call("argand_editor_selection", editor);
      return {
        anchor: readCaret(arena, result + arena.api.field("ArgandEditorSelection", "anchor").offset),
        active: readCaret(arena, result + arena.api.field("ArgandEditorSelection", "active").offset),
      };
    });
  }

  get selectedText(): string {
    return this.#call((arena, editor) =>
      readByteView(this.runtime, arena, arena.call("argand_editor_selected_text", editor)));
  }

  setSelection(selection: Selection): void {
    this.#call((arena, editor) => {
      const type = "ArgandEditorSelection";
      const value = arena.value(type);
      writeCaret(arena, value + arena.api.field(type, "anchor").offset, selection.anchor);
      writeCaret(arena, value + arena.api.field(type, "active").offset, selection.active);
      arena.result("argand_editor_set_selection", editor, value);
    });
  }

  move(direction: TextMove, extend = false): void {
    this.#call((arena, editor) => {
      const type = "ArgandTextMove";
      const value = arena.value(type);
      arena.setUnsigned(value, arena.api.size(type), BigInt(toU32(editorMove[direction])));
      arena.result("argand_editor_move", editor, value, boolSlot(arena, extend));
    });
  }

  selectAt(layout: TextLayout, cell: Point, extend = false): void {
    this.#call((arena, editor) => {
      const position = cellPointSlot(arena, cell);
      OwnedTextLayout.use(this.runtime, layout, handle =>
        arena.result("argand_editor_select_at", editor, pointerSlot(arena, handle), position, boolSlot(arena, extend)));
    });
  }

  caretPosition(layout: TextLayout): Point {
    return this.#call((arena, editor) => {
      const out = arena.value("ArgandCellPoint");
      OwnedTextLayout.use(this.runtime, layout, handle =>
        arena.result("argand_editor_caret_position", editor, pointerSlot(arena, handle), pointerSlot(arena, out)));
      return nativeCellPoint(arena, out);
    });
  }

  get private(): boolean {
    return this.#call((arena, editor) => readTruth(arena, arena.call("argand_editor_private", editor)));
  }

  set private(value: boolean) {
    this.#call((arena, editor) => arena.result("argand_editor_set_private", editor, boolSlot(arena, value)));
  }

  replaceSelection(value: Utf8): void {
    this.#call((arena, editor) => arena.result("argand_editor_replace_selection", editor, arena.byteView(value)));
  }

  delete(backward: boolean): void {
    this.#call((arena, editor) => arena.result("argand_editor_delete", editor, boolSlot(arena, backward)));
  }

  setUndoLimit(count: number): void {
    this.#call((arena, editor) => arena.result("argand_editor_set_undo_limit", editor, sizeSlot(arena, count)));
  }

  get undoState(): EditorUndoState {
    return this.#call((arena, editor) => {
      const out = arena.call("argand_editor_undo_state", editor);
      return { undoCount: nativeField(arena, out, "ArgandEditorUndoState", "undo_count"),
        redoCount: nativeField(arena, out, "ArgandEditorUndoState", "redo_count") };
    });
  }

  #journal(name: "argand_editor_undo" | "argand_editor_redo"): boolean {
    return this.#call((arena, editor) => {
      const out = arena.value("_Bool");
      arena.result(name, editor, pointerSlot(arena, out));
      return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
    });
  }

  undo(): boolean { return this.#journal("argand_editor_undo"); }
  redo(): boolean { return this.#journal("argand_editor_redo"); }

  setHistoryLimit(count: number): void {
    this.#call((arena, editor) => arena.result("argand_editor_set_history_limit", editor, sizeSlot(arena, count)));
  }

  addHistory(value: Utf8): void {
    this.#call((arena, editor) => arena.result("argand_editor_history_add", editor, arena.byteView(value)));
  }

  get historyCount(): number {
    return this.#call((arena, editor) =>
      Number(arena.unsigned(arena.call("argand_editor_history_count", editor), arena.api.size("size_t"))));
  }

  historyEntry(index: number): string {
    return this.#call((arena, editor) => {
      const out = arena.value("ArgandByteView");
      arena.result("argand_editor_history_entry", editor, sizeSlot(arena, index), pointerSlot(arena, out));
      return readByteView(this.runtime, arena, out);
    });
  }

  stepHistory(older: boolean): boolean {
    return this.#call((arena, editor) => {
      const changed = arena.value("_Bool");
      arena.result("argand_editor_history_step", editor, boolSlot(arena, older), pointerSlot(arena, changed));
      return arena.unsigned(changed, arena.api.size("_Bool")) !== 0n;
    });
  }

  handleKey(key: KeyInput, keymap?: EditorKeyMap): boolean {
    return this.#call((arena, editor) => {
      const run = (registers: number) => {
        const type = "ArgandEvent";
        const event = arena.value(type);
        const data = event + arena.api.field(type, "data.key").offset;
        setNativeField(arena, event, type, "kind", EventKind.key);
        setNativeField(arena, data, "ArgandKeyInput", "key", toU32(key.code));
        setNativeField(arena, data, "ArgandKeyInput", "modifiers", toU32(key.modifiers ?? 0));
        setNativeField(arena, data, "ArgandKeyInput", "state", toU32(key.state ?? KeyState.press));
        setNativeField(arena, data, "ArgandKeyInput", "place", toU32(key.place ?? 0));
        const map = keymap ? editorKeyMap(arena, keymap, registers) : pointerSlot(arena, 0);
        const out = arena.value("_Bool");
        arena.result("argand_editor_input", editor, pointerSlot(arena, event), map, pointerSlot(arena, out));
        return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
      };
      const registers = keymap?.registers;
      if (registers === undefined) return run(0);
      return sameRuntimeResource(this.runtime, registerResources.get(registers)).use(run);
    });
  }

  close(): void { this.#resource.close(); }
}

function writeTrackRate(arena: RawArena, address: number, rate: TrackRate): void {
  setNativeField(arena, address, "ArgandTrackRate", "numerator", toU32(rate.numerator));
  setNativeField(arena, address, "ArgandTrackRate", "denominator", toU32(rate.denominator));
}

function writeTrackTime(arena: RawArena, address: number, timing: TrackTime): void {
  const type = "ArgandTrackTime";
  const { rate, edits = [], quantumUs = 0n } = timing;
  if (rate) writeTrackRate(arena, address + arena.api.field(type, "rate").offset, rate);
  const count = toU32(edits.length);
  const editType = "ArgandTrackEdit";
  const size = arena.api.size(editType);
  const array = count ? arena.allocate(count * size) : 0;
  const values = Array.from({ length: count }, (_, index) => edits[index]);
  const kinds = { dwell: 0, skip: 1 } as const;
  for (const [index, edit] of values.entries()) {
    const entry = array + index * size;
    setNativeField(arena, entry, editType, "kind", toU32(kinds[edit.kind]));
    setNativeField(arena, entry, editType, "at_us", toU64(edit.atUs));
    setNativeField(arena, entry, editType, "length_us", toU64(edit.lengthUs));
  }
  setNativeField(arena, address, type, "edits", array);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "quantum_us", toU64(quantumUs));
}

function writeRandomTrack(arena: RawArena, address: number, track: RandomTrack): void {
  const type = "ArgandRandomTrack";
  arena.setFloat64(address + arena.api.field(type, "from").offset, track.from);
  arena.setFloat64(address + arena.api.field(type, "to").offset, track.to);
  setNativeField(arena, address, type, "interval_us", toU64(track.intervalUs));
  setNativeField(arena, address, type, "seed", toU64(track.seed ?? 0n));
  setNativeField(arena, address, type, "stream", toU64(track.stream ?? 0n));
  setNativeField(arena, address, type, "smooth", track.smooth ? 1 : 0);
}

function writeKeyframeTrack(arena: RawArena, address: number, track: KeyframeTrack): void {
  const keys = track.keys;
  const count = toU32(keys.length);
  const keyType = "ArgandKeyframe";
  const size = arena.api.size(keyType);
  const array = count ? arena.allocate(count * size) : 0;
  const valueOffset = arena.api.field(keyType, "value").offset;
  const keyframes = Array.from({ length: count }, (_, index) => keys[index]);
  for (const [index, key] of keyframes.entries()) {
    const at = array + index * size;
    setNativeField(arena, at, keyType, "at_us", toU64(key.atUs));
    arena.setFloat64(at + valueOffset, key.value);
    setNativeField(arena, at, keyType, "easing", toU32(key.easing ?? Easing.linear));
  }
  const type = "ArgandKeyframeTrack";
  setNativeField(arena, address, type, "keys", array);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "delay_us", toU64(track.delayUs ?? 0n));
  setNativeField(arena, address, type, "repeat", toU32(track.repeat ?? Repeat.once));
}

function writeTween(arena: RawArena, address: number, tween: Tween): void {
  const type = "ArgandTween";
  arena.setFloat64(address + arena.api.field(type, "from").offset, tween.from);
  arena.setFloat64(address + arena.api.field(type, "to").offset, tween.to);
  setNativeField(arena, address, type, "duration_us", toU64(tween.durationUs));
  setNativeField(arena, address, type, "delay_us", toU64(tween.delayUs ?? 0n));
  setNativeField(arena, address, type, "easing", toU32(tween.easing ?? Easing.linear));
  setNativeField(arena, address, type, "repeat", toU32(tween.repeat ?? Repeat.once));
}

function writeTimelineSource(runtime: Runtime, arena: RawArena, address: number, source: TimelineSource): void {
  const type = "ArgandTimelineClip";
  switch (source.kind) {
    case "tween": {
      const tween = address + arena.api.field(type, "source.tween").offset;
      setNativeField(arena, address, type, "kind", 0);
      writeTween(arena, tween, source.tween);
      break;
    }
    case "keyframes":
      setNativeField(arena, address, type, "kind", 1);
      writeKeyframeTrack(arena, address + arena.api.field(type, "source.keyframes").offset, source.keyframes);
      break;
    case "random":
      setNativeField(arena, address, type, "kind", 2);
      writeRandomTrack(arena, address + arena.api.field(type, "source.random").offset, source.random);
      break;
    default:
      throw runtime.failure(1);
  }
}

function writeTimelineNode(runtime: Runtime, arena: RawArena, address: number, node: TimelineNode, depth: number): void {
  // Match the native depth limit while marshalling, including cyclic descriptions.
  if (depth === 128) throw runtime.failure(2);
  const type = "ArgandTimelineNode";
  setNativeField(arena, address, type, "delay_us", toU64(node.delayUs ?? 0n));
  const kind = node.kind;
  switch (kind) {
    case "clip": {
      const clipType = "ArgandTimelineClip";
      const clip = address + arena.api.field(type, "data.clip").offset;
      setNativeField(arena, address, type, "kind", 0);
      setNativeField(arena, clip, clipType, "channel", toU64(node.channel));
      setNativeField(arena, clip, clipType, "span_us", toU64(node.spanUs));
      const timing = node.timing;
      if (timing) writeTrackTime(arena, clip + arena.api.field(clipType, "timing").offset, timing);
      writeTimelineSource(runtime, arena, clip, node.source);
      break;
    }
    case "sequence":
    case "parallel": {
      const children = node.children;
      const count = toU32(children.length);
      const size = arena.api.size(type);
      const array = count ? arena.allocate(count * size) : 0;
      const values = Array.from({ length: count }, (_, index) => children[index]);
      setNativeField(arena, address, type, "kind", kind === "sequence" ? 1 : 2);
      setNativeField(arena, address, type, "data.group.children", array);
      setNativeField(arena, address, type, "data.group.count", count);
      for (const [index, child] of values.entries()) {
        writeTimelineNode(runtime, arena, array + index * size, child, depth + 1);
      }
      break;
    }
    default:
      throw runtime.failure(1);
  }
}

function compileTimeline(runtime: Runtime, options: Omit<TimelineOptions, "layout">,
  writeRoot: (arena: RawArena, root: number) => void): Timeline {
  return runtime.raw.withArena(arena => {
    const node = arena.value("ArgandTimelineNode");
    writeRoot(arena, node);
    const type = "ArgandTimelineOptions";
    const settings = arena.value(type);
    setNativeField(arena, settings, type, "delay_us", toU64(options.delayUs ?? 0n));
    setNativeField(arena, settings, type, "repeat", toU32(options.repeat ?? Repeat.once));
    setNativeField(arena, settings, type, "reverse", options.reverse ? 1 : 0);
    const out = arena.value("pointer");
    arena.result("argand_timeline_create", pointerSlot(arena, 0), pointerSlot(arena, node),
      pointerSlot(arena, settings), pointerSlot(arena, out));
    return new OwnedTimeline(runtime, arena.pointer(out));
  });
}

class OwnedTimeline implements Timeline {
  #handle: number;

  constructor(private readonly runtime: Runtime, handle: number) { this.#handle = handle; }

  #call<T>(call: (arena: RawArena, handle: number) => T): T {
    if (this.#handle === 0) throw this.runtime.failure(5);
    return this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, this.#handle)));
  }

  get durationUs(): bigint {
    return this.#call((arena, handle) => arena.unsigned(
      arena.call("argand_timeline_duration", handle), arena.api.size("ArgandTimeUs")));
  }

  get channelCount(): number {
    return this.#call((arena, handle) => Number(arena.unsigned(
      arena.call("argand_timeline_channel_count", handle), arena.api.size("size_t"))));
  }

  channelAt(index: number): bigint {
    return this.#call((arena, handle) => {
      const out = arena.value("uint64_t");
      arena.result("argand_timeline_channel_at", handle, sizeSlot(arena, index), pointerSlot(arena, out));
      return arena.unsigned(out, arena.api.size("uint64_t"));
    });
  }

  sample(channel: bigint, elapsedUs: bigint): TimelineSample {
    return this.#call((arena, handle) => {
      const channelSlot = arena.value("uint64_t"), elapsedSlot = arena.value("ArgandTimeUs");
      arena.setUnsigned(channelSlot, 8, toU64(channel));
      arena.setUnsigned(elapsedSlot, 8, toU64(elapsedUs));
      const type = "ArgandTimelineSample";
      const out = arena.value(type);
      arena.result("argand_timeline_sample", handle, channelSlot, elapsedSlot, pointerSlot(arena, out));
      const wide = (name: string) => {
        const field = arena.api.field(type, name);
        return arena.unsigned(out + field.offset, field.size);
      };
      return { value: arena.float64(out + arena.api.field(type, "value").offset),
        playheadUs: wide("playhead_us"), sourceUs: wide("source_us"), iteration: wide("iteration"),
        phase: nativeField(arena, out, type, "phase") as TimelineSample["phase"],
        clipPhase: nativeField(arena, out, type, "clip_phase") as TimelineSample["clipPhase"],
        direction: nativeField(arena, out, type, "direction", true) as TimelineSample["direction"] };
    });
  }

  close(): void {
    if (!this.#handle) return;
    this.#call((arena, handle) => arena.call("argand_timeline_destroy", handle));
    this.#handle = 0;
  }
}

function contentCells(runtime: Runtime, arena: RawArena, cells: readonly ContentCell[], count: number): number {
  const type = "ArgandPlacedGlyph", size = arena.api.size(type);
  const native = valueArray(arena, type, count);
  for (let index = 0; index < count; index++) {
    const address = native + index * size;
    const { position, columns, glyph = "", style, owner = 0n } = cells[index];
    if (columns !== 0 && columns !== 1 && columns !== 2) throw runtime.failure(1);
    writeCellPoint(arena, address + arena.api.field(type, "position").offset, position);
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "glyph").offset, arena.byteView(glyph));
    setNativeField(arena, address, type, "columns", columns);
    writeCellStyle(arena, address + arena.api.field(type, "style").offset, style);
    setNativeField(arena, address, type, "owner", toU64(owner));
  }
  return pointerSlot(arena, native);
}

function imageView(arena: RawArena, image: ImageView): number {
  const type = "ArgandImageView", address = arena.value(type);
  const { pixels, size, stride } = image;
  const count = toU32(pixels.length);
  const data = valueArray(arena, "ArgandRgba", count), step = arena.api.size("ArgandRgba");
  for (let index = 0; index < count; index++) {
    arena.setUnsigned(data + index * step, step, BigInt(packedColor(pixels[index])));
  }
  setNativeField(arena, address, type, "pixels", data);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "stride", toU32(stride));
  writeNativeSize(arena, address + arena.api.field(type, "size").offset, size);
  return pointerSlot(arena, address);
}

function imageSampling(arena: RawArena, sampling: ImageSampling): number {
  const type = "ArgandImageSampling", address = arena.value(type);
  setNativeField(arena, address, type, "filter", toU32(sampling.filter ?? ImageFilter.nearest));
  setNativeField(arena, address, type, "horizontal", toU32(sampling.horizontal ?? PaintAddress.pad));
  setNativeField(arena, address, type, "vertical", toU32(sampling.vertical ?? PaintAddress.pad));
  return address;
}

function parseNativeName(runtime: Runtime, name: string, type: string, operation: string): number {
  if (typeof name !== "string" || name.includes("\0")) throw runtime.failure(1);
  const bytes = encoder.encode(name);
  return runtime.raw.withArena(arena => {
    const input = arena.allocate(bytes.length + 1);
    arena.write(input, bytes);
    const out = arena.value(type);
    arena.result(operation, pointerSlot(arena, input), pointerSlot(arena, out));
    return Number(arena.unsigned(out, arena.api.size(type)));
  });
}

function writePaletteRamp(arena: RawArena, address: number, ramp: PaletteRamp): void {
  const type = "ArgandPaletteRamp";
  writePalette(arena, address + arena.api.field(type, "palette").offset, ramp.palette);
  setNativeField(arena, address, type, "filter", toU32(ramp.filter ?? PaletteFilter.linear));
  setNativeField(arena, address, type, "address", toU32(ramp.address ?? PaintAddress.pad));
  setNativeField(arena, address, type, "easing", toU32(ramp.easing ?? Easing.linear));
  writeColorInterpolation(arena, address + arena.api.field(type, "interpolation").offset, ramp.interpolation);
}

const rippleNumbers = { firstRadius: "first_radius", lastRadius: "last_radius", width: "width", peak: "peak" } as const;
const rippleTimes = { startUs: "start_us", lifetimeUs: "lifetime_us", spacingUs: "spacing_us" } as const;

function readRippleField(arena: RawArena, address: number): RippleField {
  const type = "ArgandRippleField";
  const offset = (name: string) => address + arena.api.field(type, name).offset;
  return {
    kind: "ripple", origin: readContinuousPoint(arena, offset("origin")), aspect: readContinuousPoint(arena, offset("aspect")),
    firstRadius: arena.float64(offset("first_radius")), lastRadius: arena.float64(offset("last_radius")),
    width: arena.float64(offset("width")), peak: arena.float64(offset("peak")),
    startUs: arena.unsigned(offset("start_us"), 8), lifetimeUs: arena.unsigned(offset("lifetime_us"), 8),
    spacingUs: arena.unsigned(offset("spacing_us"), 8), rings: nativeField(arena, address, type, "rings"),
    falloff: nativeField(arena, address, type, "falloff") as OpticalFalloff,
    fade: nativeField(arena, address, type, "fade") as RippleField["fade"],
    maxRings: nativeField(arena, address, type, "max_rings"),
  };
}

function readWaveField(arena: RawArena, address: number): WaveField {
  const type = "ArgandWaveField";
  const offset = (name: string) => address + arena.api.field(type, name).offset;
  return { kind: "wave", origin: readContinuousPoint(arena, offset("origin")),
    cyclesPerUnit: readContinuousPoint(arena, offset("cycles_per_unit")), phaseTurns: arena.float64(offset("phase_turns")),
    startUs: arena.unsigned(offset("start_us"), 8), periodUs: arena.unsigned(offset("period_us"), 8) };
}

function fieldPointer(runtime: Runtime, arena: RawArena, field: Field): number {
  const value = arena.value("ArgandField");
  const kind = field.kind;
  if (kind === "ripple") {
    const type = "ArgandRippleField", address = value + arena.api.field("ArgandField", "as.ripple").offset;
    setNativeField(arena, value, "ArgandField", "kind", Number(arena.api.constant("ARGAND_FIELD_RIPPLE")));
    writeContinuousPoint(arena, address + arena.api.field(type, "origin").offset, field.origin);
    writeContinuousPoint(arena, address + arena.api.field(type, "aspect").offset, field.aspect);
    for (const key of Object.keys(rippleNumbers) as (keyof typeof rippleNumbers)[]) {
      arena.setFloat64(address + arena.api.field(type, rippleNumbers[key]).offset, field[key]);
    }
    for (const key of Object.keys(rippleTimes) as (keyof typeof rippleTimes)[]) {
      setNativeField(arena, address, type, rippleTimes[key], toU64(field[key]));
    }
    setNativeField(arena, address, type, "rings", toU32(field.rings));
    setNativeField(arena, address, type, "max_rings", toU32(field.maxRings ?? 0));
    setNativeField(arena, address, type, "falloff", toU32(field.falloff));
    setNativeField(arena, address, type, "fade", toU32(field.fade ?? Easing.linear));
  } else if (kind === "wave") {
    const type = "ArgandWaveField", address = value + arena.api.field("ArgandField", "as.wave").offset;
    setNativeField(arena, value, "ArgandField", "kind", Number(arena.api.constant("ARGAND_FIELD_WAVE")));
    writeContinuousPoint(arena, address + arena.api.field(type, "origin").offset, field.origin);
    writeContinuousPoint(arena, address + arena.api.field(type, "cycles_per_unit").offset, field.cyclesPerUnit);
    arena.setFloat64(address + arena.api.field(type, "phase_turns").offset, field.phaseTurns);
    setNativeField(arena, address, type, "start_us", toU64(field.startUs));
    setNativeField(arena, address, type, "period_us", toU64(field.periodUs));
  } else throw runtime.failure(1);
  return pointerSlot(arena, value);
}

function fieldQuerySlot(runtime: Runtime, arena: RawArena, query: FieldQuery): number {
  const type = "ArgandFieldQuery", address = arena.value(type);
  writeContinuousPoint(arena, address + arena.api.field(type, "position").offset, query.position);
  setNativeField(arena, address, type, "now", toU64(query.now));
  setNativeField(arena, address, type, "motion", enumCode(runtime, motionCode, query.motion ?? "full"));
  return address;
}

function fieldInkPointer(arena: RawArena, ink: FieldInk): number {
  const type = "ArgandFieldInk", address = arena.value(type);
  const palette = ink.palette;
  const ramp = palette ? arena.value("ArgandPaletteRamp") : 0;
  if (palette) writePaletteRamp(arena, ramp, palette);
  setNativeField(arena, address, type, "palette", ramp);
  setNativeField(arena, address, type, "color", packedColor(ink.color));
  arena.setFloat64(address + arena.api.field(type, "opacity").offset, ink.opacity);
  return pointerSlot(arena, address);
}

function paintSampleSlot(runtime: Runtime, arena: RawArena, sample: PaintSample): number {
  const type = "ArgandPaintSample";
  const address = arena.value(type);
  const { x, y } = sample.position;
  arena.setFloat64(address + arena.api.field(type, "x").offset, x);
  arena.setFloat64(address + arena.api.field(type, "y").offset, y);
  setNativeField(arena, address, type, "elapsed_us", toU64(sample.elapsedUs ?? 0n));
  setNativeField(arena, address, type, "motion", enumCode(runtime, motionCode, sample.motion ?? "full"));
  return address;
}

function writePaintField(arena: RawArena, address: number, field: PaintField): void {
  const type = "ArgandPaintField";
  const { origin, scale, phaseTrack } = field;
  arena.setFloat64(address + arena.api.field(type, "origin_x").offset, origin?.x ?? 0);
  arena.setFloat64(address + arena.api.field(type, "origin_y").offset, origin?.y ?? 0);
  arena.setFloat64(address + arena.api.field(type, "scale_x").offset, scale.x);
  arena.setFloat64(address + arena.api.field(type, "scale_y").offset, scale.y);
  arena.setFloat64(address + arena.api.field(type, "angle_degrees").offset, field.angleDegrees ?? 0);
  arena.setFloat64(address + arena.api.field(type, "swing_degrees").offset, field.swingDegrees ?? 0);
  arena.setFloat64(address + arena.api.field(type, "phase").offset, field.phase ?? 0);
  arena.setFloat64(address + arena.api.field(type, "wave_amplitude").offset, field.waveAmplitude ?? 0);
  setNativeField(arena, address, type, "pattern", toU32(field.pattern ?? PaintPattern.linear));
  setNativeField(arena, address, type, "rotation", toU32(field.rotation ?? PaintRotation.fixed));
  setNativeField(arena, address, type, "rotation_period_us", toU64(field.rotationPeriodUs ?? 0n));
  setNativeField(arena, address, type, "reverse_rotation", field.reverseRotation ? 1 : 0);
  if (phaseTrack !== undefined) {
    const track = arena.value("ArgandTween");
    writeTween(arena, track, phaseTrack);
    setNativeField(arena, address, type, "phase_track", track);
  }
}

function writePaintTrack(arena: RawArena, address: number, track: PaintTrack): void {
  const type = "ArgandPaintTrack";
  for (const name of ["initial", "step", "rate", "minimum", "maximum"] as const) {
    arena.setFloat64(address + arena.api.field(type, name).offset, track[name] ?? 0);
  }
  setNativeField(arena, address, type, "period_us", toU64(track.periodUs ?? 0n));
  setNativeField(arena, address, type, "boundary", toU32(track.boundary ?? 0));
  setNativeField(arena, address, type, "easing", toU32(track.easing ?? 0));
  setNativeField(arena, address, type, "seed", toU32(track.seed ?? 0));
}

function effectsArray(arena: RawArena, effects: readonly ColorEffect[] | undefined): number {
  if (!effects?.length) return 0;
  const type = "ArgandColorEffect", size = arena.api.size(type), base = arena.allocate(size * effects.length);
  effects.forEach((effect, index) => {
    setNativeField(arena, base + index * size, type, "kind", toU32(effect.kind));
    arena.setFloat64(base + index * size + arena.api.field(type, "amount").offset, effect.amount);
  });
  return base;
}

function paintSourceAddress(runtime: Runtime, arena: RawArena, paint: PaintSource): number {
  const type = "ArgandPaint";
  const address = arena.value(type);
  switch (paint.kind) {
    case "solid":
      setNativeField(arena, address, type, "kind", 0);
      writePaintColor(arena, address + arena.api.field(type, "content.solid").offset, paint.color);
      break;
    case "gradient":
      setNativeField(arena, address, type, "kind", 1);
      writeGradient(arena, address + arena.api.field(type, "content.gradient").offset, paint.gradient);
      writePaintField(arena, address + arena.api.field(type, "field").offset, paint.field);
      break;
    case "palette":
      setNativeField(arena, address, type, "kind", 2);
      writePaletteRamp(arena, address + arena.api.field(type, "content.palette").offset, paint.palette);
      writePaintField(arena, address + arena.api.field(type, "field").offset, paint.field);
      break;
    case "channels": {
      setNativeField(arena, address, type, "kind", Number(arena.api.constant("ARGAND_PAINT_CHANNELS")));
      const channels = address + arena.api.field(type, "content.channels").offset, kind = "ArgandPaintChannels";
      const trackSize = arena.api.size("ArgandPaintTrack"), base = channels + arena.api.field(kind, "channel").offset;
      setNativeField(arena, channels, kind, "space", toU32(paint.channels.space));
      paint.channels.channel.forEach((track, index) => writePaintTrack(arena, base + index * trackSize, track));
      if (paint.channels.alpha) {
        const alpha = arena.value("ArgandPaintTrack");
        writePaintTrack(arena, alpha, paint.channels.alpha);
        setNativeField(arena, channels, kind, "alpha", alpha);
      }
      setNativeField(arena, channels, kind, "per_index", paint.channels.perIndex ? 1 : 0);
      arena.setFloat64(channels + arena.api.field(kind, "hue_step").offset, paint.channels.hueStep ?? 0);
      if (paint.field) writePaintField(arena, address + arena.api.field(type, "field").offset, paint.field);
      break;
    }
    default:
      throw runtime.failure(1);
  }
  arena.setFloat64(address + arena.api.field(type, "opacity").offset, paint.opacity);
  const opacityTrack = paint.opacityTrack;
  if (opacityTrack !== undefined) {
    const track = arena.value("ArgandKeyframeTrack");
    writeKeyframeTrack(arena, track, opacityTrack);
    setNativeField(arena, address, type, "opacity_track", track);
  }
  return address;
}

function writeTextPaintStyle(runtime: Runtime, arena: RawArena, address: number, style: TextPaintStyle): void {
  const type = "ArgandTextPaintStyle";
  const { color, foreground, background } = style;
  writeCellStyle(arena, address + arena.api.field(type, "color").offset, color);
  setNativeField(arena, address, type, "owner", toU64(style.owner ?? 0n));
  if (foreground !== undefined) setNativeField(arena, address, type, "foreground", paintSourceAddress(runtime, arena, foreground));
  if (background !== undefined) setNativeField(arena, address, type, "background", paintSourceAddress(runtime, arena, background));
  if (style.link !== undefined) copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "link").offset, arena.byteView(style.link));
  setNativeField(arena, address, type, "letters", toU32(style.letters ?? 0));
}

function textPaintOptions(runtime: Runtime, arena: RawArena, options: TextPaintOptions): number {
  const type = "ArgandTextPaintOptions";
  const address = arena.value(type);
  writeTextPaintStyle(runtime, arena, address + arena.api.field(type, "base").offset, options.base);
  const spans = options.spans ?? [];
  const count = toU32(spans.length);
  const spanType = "ArgandTextPaintSpan";
  const size = arena.api.size(spanType);
  const array = count ? arena.allocate(count * size) : 0;
  for (let index = 0; index < count; index++) {
    const { begin, end, style } = spans[index];
    const at = array + index * size;
    const range = at + arena.api.field(spanType, "source").offset;
    setNativeField(arena, range, "ArgandByteSpan", "begin", toU32(begin));
    setNativeField(arena, range, "ArgandByteSpan", "end", toU32(end));
    writeTextPaintStyle(runtime, arena, at + arena.api.field(spanType, "style").offset, style);
  }
  setNativeField(arena, address, type, "spans", array);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "elapsed_us", toU64(options.elapsedUs ?? 0n));
  setNativeField(arena, address, type, "motion", enumCode(runtime, motionCode, options.motion ?? "full"));
  setNativeField(arena, address, type, "gamut", toU32(options.gamut ?? GamutPolicy.clip));
  return pointerSlot(arena, address);
}

function writeTrackSchedule(arena: RawArena, address: number, schedule: TrackSchedule = {}): void {
  const type = "ArgandTrackSchedule";
  setNativeField(arena, address, type, "stagger_us", toU64(schedule.staggerUs ?? 0n));
  setNativeField(arena, address, type, "jitter_us", toU64(schedule.jitterUs ?? 0n));
  setNativeField(arena, address, type, "duration_variation_us", toU64(schedule.durationVariationUs ?? 0n));
  setNativeField(arena, address, type, "batch_size", toU64(schedule.batchSize ?? 0n));
  setNativeField(arena, address, type, "seed", toU64(schedule.seed ?? 0n));
}

function textEffectAddress(arena: RawArena, effect: TextEffect): number {
  const type = "ArgandTextEffect";
  const out = arena.value(type);
  setNativeField(arena, out, type, "delay_us", toU64(effect.delayUs ?? 0n));
  setNativeField(arena, out, type, "duration_us", toU64(effect.durationUs ?? 0n));
  setNativeField(arena, out, type, "order", toU32(effect.order ?? TextEffectOrder.logical));
  setNativeField(arena, out, type, "visibility", toU32(effect.visibility ?? TextVisibility.reveal));
  setNativeField(arena, out, type, "opacity_easing", toU32(effect.opacityEasing ?? Easing.linear));
  setNativeField(arena, out, type, "seed", toU64(effect.seed ?? 0n));
  writeTrackSchedule(arena, out + arena.api.field(type, "schedule").offset, effect.schedule);
  const glyphs = effect.glyphs;
  if (glyphs !== undefined) {
    const address = out + arena.api.field(type, "glyphs").offset;
    const glyphType = "ArgandTextGlyphEffect";
    const alphabet = glyphs.alphabet ?? [];
    const count = toU32(alphabet.length);
    const size = arena.api.size("ArgandByteView");
    const array = count > 0 ? arena.allocate(count * size) : 0;
    for (let index = 0; index < count; index++) {
      const bytes = arena.byteView(alphabet[index]);
      arena.write(array + index * size, arena.read(bytes, size));
    }
    setNativeField(arena, address, glyphType, "kind", toU32(glyphs.kind));
    setNativeField(arena, address, glyphType, "alphabet", array);
    setNativeField(arena, address, glyphType, "count", count);
    setNativeField(arena, address, glyphType, "interval_us", toU64(glyphs.intervalUs ?? 0n));
    setNativeField(arena, address, glyphType, "rotations", toU32(glyphs.rotations ?? 0));
  }
  const trails = effect.trails;
  if (trails !== undefined) {
    const address = out + arena.api.field(type, "trails").offset;
    const trailType = "ArgandTextTrails";
    setNativeField(arena, address, trailType, "count", toU32(trails.count));
    setNativeField(arena, address, trailType, "spacing_us", toU64(trails.spacingUs));
    arena.setFloat64(address + arena.api.field(trailType, "decay").offset, trails.decay);
    setNativeField(arena, address, trailType, "mode", choiceCode(arena, ["history", "echo"], trails.mode));
  }
  setNativeField(arena, out, type, "transform_all", effect.transformAll ? 1 : 0);
  setNativeField(arena, out, type, "hue", choiceCode(arena, ["hsl", "oklab"], effect.hue));
  setNativeField(arena, out, type, "quantize", choiceCode(arena, ["encoded", "linear"], effect.quantize));
  setNativeField(arena, out, type, "ink", choiceCode(arena, ["over", "flatten"], effect.ink));
  setNativeField(arena, out, type, "rounding", choiceCode(arena, ["nearest", "halfUp", "floor"], effect.rounding));
  writeMixRules(arena, out + arena.api.field(type, "mix").offset, effect.mix);
  if (effect.orderFrom !== undefined) writeContinuousPoint(arena, out + arena.api.field(type, "order_from").offset, effect.orderFrom);
  setNativeField(arena, out, type, "order_reverse", effect.orderReverse ? 1 : 0);
  setNativeField(arena, out, type, "order_span_us", toU64(effect.orderSpanUs ?? 0n));
  if (effect.path !== undefined) writeTextPath(arena, out + arena.api.field(type, "path").offset, effect.path);
  if (effect.light !== undefined) writeTextLight(arena, out + arena.api.field(type, "light").offset, effect.light);
  if (effect.sparks !== undefined) writeTextSparks(arena, out + arena.api.field(type, "sparks").offset, effect.sparks);
  writeRecords(arena, out, type, "extras", "extra_count", "ArgandTextExtra", effect.extras, writeTextExtra);
  return out;
}

/** Writes an array of records and the pointer and count that lead to it. */
function writeRecords<T>(arena: RawArena, address: number, type: string, field: string, countField: string,
  itemType: string, items: readonly T[] | undefined, write: (arena: RawArena, address: number, item: T) => void): void {
  const count = toU32(items?.length ?? 0);
  if (!count) return;
  const size = arena.api.size(itemType);
  const array = arena.allocate(count * size);
  for (let index = 0; index < count; index++) write(arena, array + index * size, items![index]);
  setNativeField(arena, address, type, field, array);
  setNativeField(arena, address, type, countField, count);
}

function writeUtf8(arena: RawArena, address: number, text: Utf8): void {
  copyNativeValue(arena, "ArgandByteView", address, arena.byteView(text));
}

function writeColor(arena: RawArena, address: number, color: Color): void {
  copyNativeValue(arena, "ArgandRgba", address, rgbaSlot(arena, color));
}

function writeNumber(arena: RawArena, address: number, type: string, field: string, value: number | undefined): void {
  arena.setFloat64(address + arena.api.field(type, field).offset, value ?? 0);
}

function writeTextWaypoint(arena: RawArena, address: number, point: TextWaypoint): void {
  const type = "ArgandTextWaypoint";
  const places = ["home", "box", "ring", "here", "other", "otherRow"];
  setNativeField(arena, address, type, "across", choiceCode(arena, places, point.across));
  setNativeField(arena, address, type, "down", choiceCode(arena, places, point.down));
  for (const [field, value] of [["share", point.share], ["offset", point.offset], ["scatter", point.scatter],
    ["stray", point.stray]] as const)
    if (value !== undefined) writeContinuousPoint(arena, address + arena.api.field(type, field).offset, value);
  writeNumber(arena, address, type, "radius", point.radius);
  writeNumber(arena, address, type, "angle_degrees", point.angleDegrees);
  writeNumber(arena, address, type, "angle_scatter_degrees", point.angleScatterDegrees);
}

function writeTextLeg(arena: RawArena, address: number, leg: TextLeg): void {
  const type = "ArgandTextLeg";
  writeRecords(arena, address, type, "points", "count", "ArgandTextWaypoint", leg.points, writeTextWaypoint);
  setNativeField(arena, address, type, "way", choiceCode(arena, ["straight", "curved", "around"], leg.way));
  setNativeField(arena, address, type, "turns", toI32(leg.turns ?? 0));
  setNativeField(arena, address, type, "turns_step", toI32(leg.turnsStep ?? 0));
  setNativeField(arena, address, type, "counter", leg.counter ? 1 : 0);
  setNativeField(arena, address, type, "wait_us", toU64(leg.waitUs ?? 0n));
  setNativeField(arena, address, type, "duration_us", toU64(leg.durationUs ?? 0n));
  writeNumber(arena, address, type, "speed", leg.speed);
  setNativeField(arena, address, type, "easing", toU32(leg.easing ?? Easing.linear));
  setNativeField(arena, address, type, "repeat", toU32(leg.repeat ?? 0));
  writeRecords(arena, address, type, "glyphs", "glyph_count", "ArgandByteView", leg.glyphs, writeUtf8);
  setNativeField(arena, address, type, "glyph_us", toU64(leg.glyphUs ?? 0n));
  writeRecords(arena, address, type, "colors", "color_count", "ArgandRgba", leg.colors, writeColor);
  setNativeField(arena, address, type, "color_us", toU64(leg.colorUs ?? 0n));
  writeNumber(arena, address, type, "dim", leg.dim);
}

function writeTextPath(arena: RawArena, address: number, path: TextPath): void {
  const type = "ArgandTextPath";
  if (path.start !== undefined) writeTextWaypoint(arena, address + arena.api.field(type, "start").offset, path.start);
  writeRecords(arena, address, type, "legs", "count", "ArgandTextLeg", path.legs, writeTextLeg);
  setNativeField(arena, address, type, "group", choiceCode(arena, ["letter", "word", "row", "column", "all"], path.group));
  setNativeField(arena, address, type, "rings", toU32(path.rings ?? 0));
  setNativeField(arena, address, type, "shown", path.shown ? 1 : 0);
  writeNumber(arena, address, type, "fade", path.fade);
}

function writeTextLight(arena: RawArena, address: number, light: TextLight): void {
  const type = "ArgandTextLight";
  setNativeField(arena, address, type, "count", toU32(light.count ?? 0));
  writeNumber(arena, address, type, "radius", light.radius);
  writeNumber(arena, address, type, "soft", light.soft);
  writeNumber(arena, address, type, "rest", light.rest);
  if (light.color !== undefined) writeColor(arena, address + arena.api.field(type, "color").offset, light.color);
  setNativeField(arena, address, type, "wander_us", toU64(light.wanderUs ?? 0n));
  setNativeField(arena, address, type, "duration_us", toU64(light.durationUs ?? 0n));
  setNativeField(arena, address, type, "open_us", toU64(light.openUs ?? 0n));
  setNativeField(arena, address, type, "flash_every_us", toU64(light.flashEveryUs ?? 0n));
  setNativeField(arena, address, type, "flash_us", toU64(light.flashUs ?? 0n));
}

function writeTextSparks(arena: RawArena, address: number, sparks: TextSparks): void {
  const type = "ArgandTextSparks";
  setNativeField(arena, address, type, "count", toU32(sparks.count));
  setNativeField(arena, address, type, "every", toU32(sparks.every ?? 0));
  setNativeField(arena, address, type, "life_us", toU64(sparks.lifeUs ?? 0n));
  writeNumber(arena, address, type, "speed", sparks.speed);
  writeNumber(arena, address, type, "spread_degrees", sparks.spreadDegrees);
  writeNumber(arena, address, type, "gravity", sparks.gravity);
  writeRecords(arena, address, type, "glyphs", "glyph_count", "ArgandByteView", sparks.glyphs, writeUtf8);
  writeRecords(arena, address, type, "colors", "color_count", "ArgandRgba", sparks.colors, writeColor);
}

function writeTextExtra(arena: RawArena, address: number, extra: TextExtra): void {
  const type = "ArgandTextExtra";
  writeRecords(arena, address, type, "glyphs", "glyph_count", "ArgandByteView", extra.glyphs, writeUtf8);
  setNativeField(arena, address, type, "glyph_us", toU64(extra.glyphUs ?? 0n));
  setNativeField(arena, address, type, "count", toU32(extra.count ?? 0));
  setNativeField(arena, address, type, "writes", extra.writes ? 1 : 0);
  if (extra.path !== undefined) writeTextPath(arena, address + arena.api.field(type, "path").offset, extra.path);
  setNativeField(arena, address, type, "start_us", toU64(extra.startUs ?? 0n));
  setNativeField(arena, address, type, "step_us", toU64(extra.stepUs ?? 0n));
  setNativeField(arena, address, type, "jitter_us", toU64(extra.jitterUs ?? 0n));
  if (extra.offset !== undefined) writeContinuousPoint(arena, address + arena.api.field(type, "offset").offset, extra.offset);
  writeRecords(arena, address, type, "colors", "color_count", "ArgandRgba", extra.colors, writeColor);
  writeNumber(arena, address, type, "dim", extra.dim);
}

/** The index of an optional choice name; omission is the zero constant. */
function choiceCode(arena: RawArena, names: readonly string[], value: string | undefined): number {
  if (value === undefined) return 0;
  const index = names.indexOf(value);
  if (index < 0) throw arena.error(1);
  return index;
}

function readTextEffectSample(runtime: Runtime, arena: RawArena, address: number): TextEffectSample {
  const type = "ArgandTextEffectSample";
  const field = (name: string, signed = false) => nativeField(arena, address, type, name, signed);
  const wide = (name: string) => {
    const { offset, size } = arena.api.field(type, name);
    return arena.unsigned(address + offset, size);
  };
  return {
    cluster: readLayoutCluster(runtime, arena, address + arena.api.field(type, "cluster").offset),
    visualIndex: field("visual_index"), logicalIndex: field("logical_index"), rank: field("rank"), count: field("count"),
    lineBegin: field("line_begin", true), lineEnd: field("line_end", true),
    elapsedUs: wide("elapsed_us"), localUs: wide("local_us"), durationUs: wide("duration_us"),
    progress: arena.float64(address + arena.api.field(type, "progress").offset),
    travel: arena.float64(address + arena.api.field(type, "travel").offset),
    seed: wide("seed"), identity: wide("identity"), phase: field("phase"),
    startUs: arena.float64(address + arena.api.field(type, "start_us").offset),
    spanUs: arena.float64(address + arena.api.field(type, "span_us").offset),
    ageUs: arena.float64(address + arena.api.field(type, "age_us").offset), trail: field("trail"),
  };
}

function textEffectClock(arena: RawArena, sample: TextEffectSample): number {
  const type = "ArgandTextEffectSample";
  const out = arena.value(type);
  setNativeField(arena, out, type, "rank", toU32(sample.rank));
  setNativeField(arena, out, type, "local_us", toU64(sample.localUs));
  setNativeField(arena, out, type, "seed", toU64(sample.seed));
  setNativeField(arena, out, type, "identity", toU64(sample.identity));
  arena.setFloat64(out + arena.api.field(type, "progress").offset, sample.progress);
  arena.setFloat64(out + arena.api.field(type, "travel").offset, sample.travel);
  return pointerSlot(arena, out);
}

function readTextPose(arena: RawArena, address: number, glyph: Utf8): TextPose {
  const type = "ArgandTextPose";
  return {
    glyph,
    offset: readContinuousPoint(arena, address + arena.api.field(type, "offset").offset),
    opacity: arena.float64(address + arena.api.field(type, "opacity").offset),
    hueDegrees: arena.float64(address + arena.api.field(type, "hue_degrees").offset),
  };
}

function writeTextPose(arena: RawArena, address: number, pose: TextPose): void {
  const type = "ArgandTextPose";
  writeContinuousPoint(arena, address + arena.api.field(type, "offset").offset, pose.offset);
  arena.setFloat64(address + arena.api.field(type, "opacity").offset, pose.opacity);
  arena.setFloat64(address + arena.api.field(type, "hue_degrees").offset, pose.hueDegrees);
}

function textMotionSlot(arena: RawArena, motion: TextMotion): number {
  const type = "ArgandTextMotion";
  const out = arena.value(type);
  const zero = { x: 0, y: 0 };
  writeContinuousPoint(arena, out + arena.api.field(type, "travel").offset, motion.travel ?? zero);
  writeContinuousPoint(arena, out + arena.api.field(type, "orbit").offset, motion.orbit ?? zero);
  arena.setFloat64(out + arena.api.field(type, "phase_turns").offset, motion.phaseTurns ?? 0);
  arena.setFloat64(out + arena.api.field(type, "cycles").offset, motion.cycles ?? 0);
  arena.setFloat64(out + arena.api.field(type, "rank_turns").offset, motion.rankTurns ?? 0);
  arena.setFloat64(out + arena.api.field(type, "hue_degrees").offset, motion.hueDegrees ?? 0);
  setNativeField(arena, out, type, "easing", toU32(motion.easing ?? Easing.linear));
  setNativeField(arena, out, type, "seeded_phase", motion.seededPhase ? 1 : 0);
  return pointerSlot(arena, out);
}

function transformText(runtime: Runtime, paintArena: RawArena, transform: TextTransform | undefined,
  schedule: TextSchedule | undefined): RawCallbacks {
  const handlers: Record<string, RawCallback> = {};
  if (schedule) handlers.ArgandTextSchedule = frame => {
    const arena = frame.arena;
    const sample = readTextEffectSample(runtime, arena, arena.pointer(frame.argument(0)));
    const slot = arena.pointer(frame.argument(1)), type = "ArgandTextSlot";
    const current = { startUs: arena.float64(slot + arena.api.field(type, "start_us").offset),
      durationUs: arena.float64(slot + arena.api.field(type, "duration_us").offset) };
    const next = synchronousCompositionValue(schedule(sample, current), "Text schedule hooks must return synchronously");
    if (!next) return;
    const out = arena.value(type);
    arena.setFloat64(out + arena.api.field(type, "start_us").offset, next.startUs);
    arena.setFloat64(out + arena.api.field(type, "duration_us").offset, next.durationUs);
    frame.writeOutput(1, out, arena.api.size(type));
  };
  if (transform) handlers.ArgandTextTransform = frame => {
      const arena = frame.arena;
      const sample = readTextEffectSample(runtime, arena, arena.pointer(frame.argument(0)));
      const source = arena.pointer(frame.argument(1));
      const type = "ArgandTextPose";
      const glyphField = arena.api.field(type, "glyph");
      const glyph = readByteView(runtime, arena, source + glyphField.offset);
      const initial = readTextPose(arena, source, glyph);
      const pose = synchronousCompositionValue(transform(sample, initial), "Text transform must return synchronously");
      if (pose === undefined) return;
      if (typeof pose === "number") {
        const result = arena.value("ArgandResult");
        arena.setUnsigned(result, arena.api.size("ArgandResult"), BigInt(toI32(pose)));
        return frame.returnValue(result);
      }
      const out = arena.value(type);
      writeTextPose(arena, out, pose);
      const replacement = pose.glyph;
      // Replacement bytes belong to the outer paint call, including the native
      // validation and any trail batches after this callback returns.
      const bytes = replacement === glyph ? source + glyphField.offset : paintArena.byteView(replacement);
      arena.write(out + glyphField.offset, arena.read(bytes, glyphField.size));
      frame.writeOutput(1, out, arena.api.size(type));
  };
  return runtime.raw.callbacks(handlers);
}

function drawTextEffect(runtime: Runtime, arena: RawArena, name: string, target: number,
  at: Point, layout: TextLayout, options: TextPaintOptions, effect: TextEffect, beforeDraw?: () => void): void {
  const position = cellPointSlot(arena, at);
  const settings = textPaintOptions(runtime, arena, options);
  const native = textEffectAddress(arena, effect);
  const transform = effect.transform, schedule = effect.scheduleHook;
  let callback: RawCallbacks | undefined;
  try {
    if (transform !== undefined || schedule !== undefined) {
      if ((transform !== undefined && typeof transform !== "function") || (schedule !== undefined && typeof schedule !== "function")) {
        throw runtime.failure(1);
      }
      callback = transformText(runtime, arena, transform, schedule);
      if (transform) setNativeField(arena, native, "ArgandTextEffect", "transform", callback.function("ArgandTextTransform"));
      if (schedule) setNativeField(arena, native, "ArgandTextEffect", "schedule_hook", callback.function("ArgandTextSchedule"));
      setNativeField(arena, native, "ArgandTextEffect", "context", callback.context);
    }
    OwnedTextLayout.use(runtime, layout, handle => {
      beforeDraw?.();
      arena.result(name, target, position, pointerSlot(arena, handle), settings, pointerSlot(arena, native));
    });
  } catch (error) {
    const failures = callback?.takeErrors();
    if (failures?.length) {
      throw new CallError(error instanceof NativeError ? error : null,
        failures.map(cause => ({ phase: "paint", cause })));
    }
    throw error;
  } finally {
    callback?.close();
  }
}

function controlStyle(arena: RawArena, style?: ControlStyle): number {
  if (style === undefined) return pointerSlot(arena, 0);
  const type = "ArgandControlStyle";
  const address = arena.value(type);
  for (const name of ["normal", "focused", "engaged"] as const) {
    writeCellStyle(arena, address + arena.api.field(type, name).offset, style[name]);
  }
  const width = address + arena.api.field(type, "width").offset;
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", style.ambiguousWidth ?? 1);
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", style.emojiWidth ?? 2);
  if (style.marks !== undefined) {
    setNativeField(arena, address, type, "custom_marks", 1);
    writeMarks(arena, address + arena.api.field(type, "marks").offset, style.marks);
  }
  if (style.wrap !== undefined) {
    if (!Object.hasOwn(wrapCode, style.wrap)) throw arena.error(1);
    setNativeField(arena, address, type, "wrap", wrapCode[style.wrap]);
  }
  return pointerSlot(arena, address);
}

function notificationOptions(runtime: Runtime, arena: RawArena, notification: NotificationOptions): number {
  const type = "ArgandNotificationOptions";
  const options = arena.call("argand_notification_options_default");
  const { id, title, message, dismissLabel, actions = [], expiresAt = 0n, columns, messageRows,
    style, dismissible, dismissOnAction, maxActions } = notification;
  const count = actions.length;
  if (count > (toU32(maxActions ?? 0) || Number(arena.api.constant("ARGAND_NOTIFICATION_MAX_ACTIONS")))) throw runtime.failure(2);
  setNativeField(arena, options, type, "max_actions", toU32(maxActions ?? 0));
  setNativeField(arena, options, type, "id", toU64(id));
  setNativeField(arena, options, type, "expires_at", toU64(expiresAt));
  for (const [name, text] of [["title", title], ["message", message], ["dismiss_label", dismissLabel]] as const) {
    if (text !== undefined) {
      const field = options + arena.api.field(type, name).offset;
      copyNativeValue(arena, "ArgandByteView", field, arena.byteView(text));
    }
  }
  if (columns !== undefined) setNativeField(arena, options, type, "columns", toU32(columns));
  if (messageRows !== undefined) setNativeField(arena, options, type, "message_rows", toU32(messageRows));
  if (dismissible !== undefined) setNativeField(arena, options, type, "dismissible", Number(dismissible));
  if (dismissOnAction !== undefined) setNativeField(arena, options, type, "dismiss_on_action", Number(dismissOnAction));
  if (style !== undefined) {
    const field = options + arena.api.field(type, "style").offset;
    copyNativeValue(arena, "ArgandControlStyle", field, arena.pointer(controlStyle(arena, style)));
  }
  const actionType = "ArgandNotificationAction";
  const entries = valueArray(arena, actionType, count);
  const size = arena.api.size(actionType);
  const labelOffset = arena.api.field(actionType, "label").offset;
  for (let index = 0; index < count; index++) {
    const action = actions[index];
    const entry = entries + index * size;
    setNativeField(arena, entry, actionType, "id", toU64(action.id));
    setNativeField(arena, entry, actionType, "disabled", action.disabled ? 1 : 0);
    copyNativeValue(arena, "ArgandByteView", entry + labelOffset, arena.byteView(action.label));
  }
  setNativeField(arena, options, type, "actions", entries);
  setNativeField(arena, options, type, "action_count", count);
  return pointerSlot(arena, options);
}

function unsignedNativeField(arena: RawArena, address: number, type: string, name: string): bigint {
  const { offset, size } = arena.api.field(type, name);
  return arena.unsigned(address + offset, size);
}

function choiceIndex(index?: number): number {
  if (index === undefined) return choiceNone;
  if (index === choiceNone) throw new RangeError("The maximum size_t is reserved for no selection");
  return toU32(index);
}

function choiceOptions(arena: RawArena, choice: ChoiceOptions): number {
  const type = "ArgandChoiceOptions";
  const address = arena.value(type);
  const entryType = "ArgandChoiceEntry";
  const entrySize = arena.api.size(entryType);
  const data = choice.entries;
  const count = data.length;
  const entries = count ? arena.allocate(count * entrySize) : 0;
  const label = arena.api.field(entryType, "label");
  for (let index = 0; index < count; index++) {
    const entry = data[index];
    const start = entries + index * entrySize;
    arena.write(start + label.offset, arena.read(arena.byteView(entry.label), label.size));
    setNativeField(arena, start, entryType, "disabled", entry.disabled ? 1 : 0);
  }
  setNativeField(arena, address, type, "kind", toU32(choiceKinds.indexOf(choice.kind)));
  setNativeField(arena, address, type, "entries", entries);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "selected", choiceIndex(choice.selected));
  setNativeField(arena, address, type, "visible_rows", toU32(choice.visibleRows ?? 0));
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, choice.style)));
  return pointerSlot(arena, address);
}

/** A menu's items as the C calls take them, for a menu or a command palette: their address and count. */
function menuItems(arena: RawArena, source: readonly MenuItem[]): [number, number] {
  const itemType = "ArgandMenuItem";
  const itemSize = arena.api.size(itemType);
  const count = source.length;
  const items = count ? arena.allocate(count * itemSize) : 0;
  const label = arena.api.field(itemType, "label"), shortcut = arena.api.field(itemType, "shortcut");
  for (let index = 0; index < count; index++) {
    const item = source[index];
    const start = items + index * itemSize;
    arena.write(start + label.offset, arena.read(arena.byteView(item.label ?? ""), label.size));
    arena.write(start + shortcut.offset, arena.read(arena.byteView(item.shortcut ?? ""), shortcut.size));
    setNativeField(arena, start, itemType, "depth", toU32(item.depth ?? 0));
    setNativeField(arena, start, itemType, "id", BigInt(item.id ?? 0));
    setNativeField(arena, start, itemType, "flags", (item.separator ? 1 : 0) | (item.disabled ? 2 : 0) | (item.checked ? 4 : 0));
  }
  return [items, count];
}

function menuOptions(arena: RawArena, menu: MenuOptions): number {
  const type = "ArgandMenuOptions";
  const address = arena.value(type);
  const [items, count] = menuItems(arena, menu.items);
  setNativeField(arena, address, type, "items", items);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "hide_bar", menu.hideBar ? 1 : 0);
  setNativeField(arena, address, type, "ascii", menu.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, menu.style)));
  return pointerSlot(arena, address);
}

function paletteCommandOptions(arena: RawArena, palette: PaletteCommandOptions): number {
  const type = "ArgandPaletteCommandOptions";
  const address = arena.value(type);
  const [items, count] = menuItems(arena, palette.items);
  setNativeField(arena, address, type, "items", items);
  setNativeField(arena, address, type, "count", count);
  const placeholder = arena.api.field(type, "placeholder");
  arena.write(address + placeholder.offset, arena.read(arena.byteView(palette.placeholder ?? ""), placeholder.size));
  setNativeField(arena, address, type, "ascii", palette.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, palette.style)));
  return pointerSlot(arena, address);
}

function tabsOptions(arena: RawArena, tabs: TabsOptions): number {
  const type = "ArgandTabsOptions";
  const address = arena.value(type);
  const viewSize = arena.api.size("ArgandByteView");
  const count = tabs.names.length;
  const names = count ? arena.allocate(count * viewSize) : 0;
  for (let index = 0; index < count; index++)
    arena.write(names + index * viewSize, arena.read(arena.byteView(tabs.names[index]), viewSize));
  setNativeField(arena, address, type, "names", names);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "selected", toU32(tabs.selected ?? 0));
  setNativeField(arena, address, type, "ascii", tabs.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, tabs.style)));
  return pointerSlot(arena, address);
}

function toastsOptions(arena: RawArena, toasts: ToastsOptions): number {
  const type = "ArgandToastsOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "corner", toU32(toasts.corner ?? 0));
  setNativeField(arena, address, type, "shown", toU32(toasts.shown ?? 0));
  setNativeField(arena, address, type, "gap", toU32(toasts.gap ?? 0));
  setNativeField(arena, address, type, "margin", toU32(toasts.margin ?? 0));
  return pointerSlot(arena, address);
}

function pagesOptions(arena: RawArena, pages: PagesOptions): number {
  const type = "ArgandPagesOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "count", toU32(pages.count));
  setNativeField(arena, address, type, "current", toU32(pages.current ?? 0));
  setNativeField(arena, address, type, "ascii", pages.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, pages.style)));
  return pointerSlot(arena, address);
}

function breadcrumbOptions(arena: RawArena, breadcrumb: BreadcrumbOptions): number {
  const type = "ArgandBreadcrumbOptions";
  const address = arena.value(type);
  const viewSize = arena.api.size("ArgandByteView");
  const count = breadcrumb.parts.length;
  const parts = count ? arena.allocate(count * viewSize) : 0;
  for (let index = 0; index < count; index++)
    arena.write(parts + index * viewSize, arena.read(arena.byteView(breadcrumb.parts[index]), viewSize));
  setNativeField(arena, address, type, "parts", parts);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "ascii", breadcrumb.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, breadcrumb.style)));
  return pointerSlot(arena, address);
}

function accordionOptions(arena: RawArena, accordion: AccordionOptions): number {
  const type = "ArgandAccordionOptions";
  const address = arena.value(type);
  const viewSize = arena.api.size("ArgandByteView"), boolSize = arena.api.size("_Bool");
  const count = accordion.titles.length;
  const open = new Set(accordion.open ?? []);
  for (const index of open)
    if (!Number.isInteger(index) || index < 0 || index >= count)
      throw new RangeError("An open section is one of the titles, counted from zero");
  const titles = count ? arena.allocate(count * viewSize) : 0;
  const flags = count ? arena.allocate(count * boolSize) : 0;
  for (let index = 0; index < count; index++) {
    arena.write(titles + index * viewSize, arena.read(arena.byteView(accordion.titles[index]), viewSize));
    arena.setUnsigned(flags + index * boolSize, boolSize, open.has(index) ? 1n : 0n);
  }
  setNativeField(arena, address, type, "titles", titles);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "open", flags);
  setNativeField(arena, address, type, "single", accordion.single ? 1 : 0);
  setNativeField(arena, address, type, "fill", accordion.fill ? 1 : 0);
  setNativeField(arena, address, type, "ascii", accordion.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, accordion.style)));
  return pointerSlot(arena, address);
}

function sliderOptions(arena: RawArena, slider: SliderOptions): number {
  const type = "ArgandSliderOptions";
  const address = arena.value(type);
  for (const [name, value] of [["minimum", slider.minimum], ["maximum", slider.maximum], ["step", slider.step],
    ["page", slider.page], ["value", slider.value], ["high", slider.high]] as const)
    arena.setFloat64(address + arena.api.field(type, name).offset, value ?? 0);
  setNativeField(arena, address, type, "range", slider.range ? 1 : 0);
  setNativeField(arena, address, type, "vertical", slider.vertical ? 1 : 0);
  setNativeField(arena, address, type, "show_value", slider.showValue ? 1 : 0);
  setNativeField(arena, address, type, "ascii", slider.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, slider.style)));
  return pointerSlot(arena, address);
}

function tooltipOptions(arena: RawArena, tooltips: TooltipOptions): number {
  const type = "ArgandTooltipOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "delay_us", toU64(tooltips.delayUs ?? 0n));
  setNativeField(arena, address, type, "width", toU32(tooltips.width ?? 0));
  setNativeField(arena, address, type, "below", tooltips.below ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, tooltips.style)));
  return pointerSlot(arena, address);
}

function splitOptions(arena: RawArena, split: SplitOptions): number {
  const type = "ArgandSplitOptions";
  const address = arena.value(type);
  const shares = split.shares ?? [], least = split.least ?? [];
  const count = Math.max(shares.length, least.length);
  const shareList = count ? arena.allocate(count * 8) : 0, leastList = count ? arena.allocate(count * 4) : 0;
  for (let index = 0; index < count; index++) {
    arena.setFloat64(shareList + index * 8, shares[index] ?? 1);
    arena.setUnsigned(leastList + index * 4, 4, BigInt(toU32(least[index] ?? 1)));
  }
  setNativeField(arena, address, type, "shares", shareList);
  setNativeField(arena, address, type, "least", leastList);
  setNativeField(arena, address, type, "count", count);
  setNativeField(arena, address, type, "double_press_us", toU64(split.doublePressUs ?? 0n));
  setNativeField(arena, address, type, "stacked", split.stacked ? 1 : 0);
  setNativeField(arena, address, type, "ascii", split.ascii ? 1 : 0);
  setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, split.style)));
  return pointerSlot(arena, address);
}

function tableState(arena: RawArena, state: TableState): number {
  const type = "ArgandTableState";
  const address = arena.value(type);
  setNativeField(arena, address, type, "selected", choiceIndex(state.selected));
  setNativeField(arena, address, type, "first_row", toU32(state.firstRow ?? 0));
  setNativeField(arena, address, type, "column", toU32(state.column ?? 0));
  setNativeField(arena, address, type, "first_column", toU32(state.firstColumn ?? 0));
  const sort = address + arena.api.field(type, "sort").offset;
  setNativeField(arena, sort, "ArgandTableSort", "order", toU32(tableOrders.indexOf(state.sort?.order ?? "unsorted")));
  setNativeField(arena, sort, "ArgandTableSort", "column", toU32(state.sort?.column ?? 0));
  return address;
}

/** The binding's label, one unwrapped line, with a link, letters, or keys that can be pressed. */
function labelOptions(arena: RawArena, value: Utf8, style: Style, link: Utf8, letters: number, keys: boolean): number {
  const address = arena.value("ArgandLabelOptions");
  writeLabel(arena, address, value, style, link, letters);
  setNativeField(arena, address, "ArgandLabelOptions", "keys", keys ? 1 : 0);
  return pointerSlot(arena, address);
}

function gradientTextOptions(arena: RawArena, text: GradientText): number {
  return gradientText(arena, text, label =>
    writeLabel(arena, label, text.text, text.style ?? defaultStyle, text.link ?? "", text.letters ?? 0));
}

function writeLabel(arena: RawArena, address: number, value: Utf8, style: Style, link: Utf8, letters: number): void {
  const type = "ArgandLabelOptions", styleType = "ArgandLabelStyle";
  copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "text").offset, arena.byteView(value));
  copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "link").offset, arena.byteView(link));
  setNativeField(arena, address, type, "letters", toU32(letters));
  const native = address + arena.api.field(type, "style").offset;
  const width = native + arena.api.field(styleType, "width").offset;
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", 1);
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", 2);
  setNativeField(arena, native, styleType, "tab_stop", 4);
  writeCellStyle(arena, native + arena.api.field(styleType, "color").offset, style);
}

function codeLanguages(arena: RawArena, languages: readonly CodeLanguage[]): number {
  const type = "ArgandCodeLanguage", size = arena.api.size(type);
  const first = languages.length ? arena.allocate(languages.length * size) : 0;
  languages.forEach((own, index) => {
    const entry = first + index * size;
    for (const [name, list] of [["names", own.names], ["keywords", own.keywords], ["types", own.types], ["constants", own.constants],
                                ["comments", own.comments], ["comment_pairs", own.commentPairs], ["strings", own.strings],
                                ["long_strings", own.longStrings], ["raw_strings", own.rawStrings], ["characters", own.characters],
                                ["marks", own.marks]] as const)
      copyNativeValue(arena, "ArgandByteView", entry + arena.api.field(type, name).offset, arena.byteView(list ?? ""));
    for (const [name, set] of [["nested_comments", own.nestedComments], ["capital_types", own.capitalTypes], ["keys", own.keys],
                               ["any_case", own.anyCase]] as const)
      setNativeField(arena, entry, type, name, set ? 1 : 0);
  });
  return first;
}

function widthPolicy(arena: RawArena, address: number, type: string, style: { readonly ambiguousWidth?: 1 | 2; readonly emojiWidth?: 1 | 2 }): void {
  const width = address + arena.api.field(type, "width").offset;
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", style.ambiguousWidth ?? 1);
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", style.emojiWidth ?? 2);
}

function codeStyle(arena: RawArena, style: CodeStyle): number {
  const type = "ArgandCodeStyle", address = arena.value(type);
  const first = address + arena.api.field(type, "foreground").offset;
  [style.plain, style.comment, style.keyword, style.type, style.constant, style.string, style.number, style.name, style.function].forEach((color, index) => {
    if (color) arena.setUnsigned(first + 4 * index, 4, BigInt(packedColor(color)));
  });
  if (style.background) setNativeField(arena, address, type, "background", packedColor(style.background));
  if (style.numbers) setNativeField(arena, address, type, "numbers", packedColor(style.numbers));
  widthPolicy(arena, address, type, style);
  return address;
}

function codeOptions(arena: RawArena, code: CodeOptions): number {
  const type = "ArgandCodeOptions", address = arena.value(type), languages = code.languages ?? [];
  copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "text").offset, arena.byteView(code.text));
  copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "language").offset, arena.byteView(code.language ?? ""));
  setNativeField(arena, address, type, "languages", codeLanguages(arena, languages));
  setNativeField(arena, address, type, "language_count", languages.length);
  if (code.style) setNativeField(arena, address, type, "style", codeStyle(arena, code.style));
  setNativeField(arena, address, type, "wrap", code.wrap ? 1 : 0);
  setNativeField(arena, address, type, "numbers", code.numbers ? 1 : 0);
  setNativeField(arena, address, type, "first_number", toU32(code.firstNumber ?? 0));
  setNativeField(arena, address, type, "tab_stop", toU32(code.tabStop ?? 0));
  setNativeField(arena, address, type, "max_bytes", toU32(code.maxBytes ?? 0));
  return pointerSlot(arena, address);
}

function markdownStyle(arena: RawArena, style: MarkdownStyle): number {
  const type = "ArgandMarkdownStyle", address = arena.value(type), headings = style.headings ?? [];
  if (headings.length > 6) throw new RangeError("There are six headings");
  for (const [name, color] of [["text", style.text], ["marks", style.marks], ["strong", style.strong], ["emphasis", style.emphasis],
                               ["strike", style.strike], ["link", style.link], ["code", style.code], ["code_background", style.codeBackground],
                               ["background", style.background]] as const)
    if (color) setNativeField(arena, address, type, name, packedColor(color));
  const first = address + arena.api.field(type, "heading").offset;
  headings.forEach((color, index) => arena.setUnsigned(first + 4 * index, 4, BigInt(packedColor(color))));
  if (style.blocks) setNativeField(arena, address, type, "blocks", codeStyle(arena, style.blocks));
  widthPolicy(arena, address, type, style);
  return address;
}

function markdownOptions(arena: RawArena, markdown: MarkdownOptions): number {
  const type = "ArgandMarkdownOptions", address = arena.value(type), languages = markdown.languages ?? [];
  copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "text").offset, arena.byteView(markdown.text ?? ""));
  setNativeField(arena, address, type, "open", markdown.open ? 1 : 0);
  if (markdown.style) setNativeField(arena, address, type, "style", markdownStyle(arena, markdown.style));
  setNativeField(arena, address, type, "languages", codeLanguages(arena, languages));
  setNativeField(arena, address, type, "language_count", languages.length);
  setNativeField(arena, address, type, "ascii", markdown.ascii ? 1 : 0);
  setNativeField(arena, address, type, "tab_stop", toU32(markdown.tabStop ?? 0));
  setNativeField(arena, address, type, "max_bytes", toU32(markdown.maxBytes ?? 0));
  setNativeField(arena, address, type, "max_depth", toU32(markdown.maxDepth ?? 0));
  setNativeField(arena, address, type, "max_columns", toU32(markdown.maxColumns ?? 0));
  setNativeField(arena, address, type, "plain", markdown.plain ? 1 : 0);
  return pointerSlot(arena, address);
}

function tableOptions(arena: RawArena, table: TableOptions): number {
  const type = "ArgandTableOptions";
  const address = arena.value(type);
  const rows = table.rows ?? [];
  const columns = toU32(table.columns.length);
  const count = toU32(columns * rows.length);
  if (rows.some(row => row.length !== columns)) throw new RangeError("Every row needs one cell per column");
  const columnType = "ArgandTableColumn", columnSize = arena.api.size(columnType);
  const specs = columns ? arena.allocate(columns * columnSize) : 0;
  table.columns.forEach((column, index) => {
    const entry = specs + index * columnSize;
    const title = entry + arena.api.field(columnType, "title").offset;
    copyNativeValue(arena, "ArgandByteView", title, arena.byteView(column.title));
    setNativeField(arena, entry, columnType, "columns", toU32(column.width ?? 0));
    setNativeField(arena, entry, columnType, "unsortable", Number(Boolean(column.unsortable)));
    setNativeField(arena, entry, columnType, "align", toU32(placeAligns.indexOf(column.align ?? "start")));
    setNativeField(arena, entry, columnType, "decimals", toU32(column.decimals ?? 0));
    setNativeField(arena, entry, columnType, "numeric", Number(Boolean(column.numeric)));
    setNativeField(arena, entry, columnType, "kind", toU32(tableKinds.indexOf(column.kind ?? "text")));
    setRealField(arena, entry, columnType, "minimum", column.minimum ?? 0);
    setRealField(arena, entry, columnType, "maximum", column.maximum ?? 0);
    if (column.ink) setNativeField(arena, entry, columnType, "ink", packedColor(column.ink));
    setNativeField(arena, entry, columnType, "least", toU32(column.least ?? 0));
    setNativeField(arena, entry, columnType, "hide", toU32(column.hide ?? 0));
  });
  const links = table.links;
  if (links && (links.length !== rows.length || links.some(row => row.length !== columns)))
    throw new RangeError("links has the shape of rows");
  const views = (values: readonly (readonly Utf8[])[]): number => {
    const size = arena.api.size("ArgandByteView"), out = count ? arena.allocate(count * size) : 0;
    let offset = out;
    for (const row of values) for (const value of row) {
      copyNativeValue(arena, "ArgandByteView", offset, arena.byteView(value));
      offset += size;
    }
    return out;
  };
  setNativeField(arena, address, type, "columns", specs);
  setNativeField(arena, address, type, "column_count", columns);
  setNativeField(arena, address, type, "cells", views(rows));
  if (links) setNativeField(arena, address, type, "links", views(links));
  setNativeField(arena, address, type, "cell_count", count);
  setNativeField(arena, address, type, "row_count", toU32(table.page?.rowCount ?? rows.length));
  setNativeField(arena, address, type, "page_start", toU32(table.page?.start ?? 0));
  setNativeField(arena, address, type, "paged", Number(table.page !== undefined));
  setNativeField(arena, address, type, "preferred_rows", toU32(table.preferredRows ?? 0));
  setNativeField(arena, address, type, "max_columns", toU32(table.maxColumns ?? 0));
  setNativeField(arena, address, type, "max_loaded_rows", toU32(table.maxLoadedRows ?? 0));
  setNativeField(arena, address, type, "max_cell_bytes", toU32(table.maxCellBytes ?? 0));
  setNativeField(arena, address, type, "ascii", table.ascii ? 1 : 0);
  setNativeField(arena, address, type, "position", table.position ? 1 : 0);
  if (table.linkForeground) setNativeField(arena, address, type, "link_foreground", packedColor(table.linkForeground));
  setNativeField(arena, address, type, "header_letters", toU32(table.headerLetters ?? 0));
  if (table.source) setNativeField(arena, address, type, "source", rowSourceHandle(arena, table.source));
  setNativeField(arena, address, type, "follow", table.follow ? 1 : 0);
  const states = table.states ?? [], markType = "ArgandTableStateMark", marks = valueArray(arena, markType, states.length);
  states.forEach((state, index) => {
    const entry = marks + index * arena.api.size(markType);
    setTextField(arena, entry, markType, "name", state.name);
    setTextField(arena, entry, markType, "mark", state.mark ?? "");
    if (state.ink) setNativeField(arena, entry, markType, "ink", packedColor(state.ink));
  });
  setNativeField(arena, address, type, "states", marks);
  setNativeField(arena, address, type, "state_count", states.length);
  setNativeField(arena, address, type, "select_cells", table.selectCells ? 1 : 0);
  setNativeField(arena, address, type, "sideways", table.sideways ? 1 : 0);
  setNativeField(arena, address, type, "pinned_columns", toU32(table.pinnedColumns ?? 0));
  setNativeField(arena, address, type, "resizable", table.resizable ? 1 : 0);
  setNativeField(arena, address, type, "bare", table.bare ? 1 : 0);
  if (table.state !== undefined) setNativeField(arena, address, type, "state", tableState(arena, table.state));
  if (table.style !== undefined) {
    const styleType = "ArgandTableStyle", style = arena.value(styleType);
    for (const [name, colors] of [["header", table.style.focused], ["normal", table.style.normal],
                                  ["selected", table.style.engaged]] as const)
      writeCellStyle(arena, style + arena.api.field(styleType, name).offset, colors);
    const width = style + arena.api.field(styleType, "width").offset;
    setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", table.style.ambiguousWidth ?? 1);
    setNativeField(arena, width, "ArgandWidthPolicy", "emoji", table.style.emojiWidth ?? 2);
    setNativeField(arena, address, type, "style", style);
  }
  return pointerSlot(arena, address);
}

function progressOptions(arena: RawArena, progress: ProgressOptions): number {
  const type = "ArgandProgressOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "value", toU32(progress.value));
  setNativeField(arena, address, type, "maximum", toU32(progress.maximum));
  setNativeField(arena, address, type, "vertical", Number(Boolean(progress.vertical)));
  setNativeField(arena, address, type, "reversed", Number(Boolean(progress.reversed)));
  setNativeField(arena, address, type, "ascii", Number(Boolean(progress.ascii)));
  writeCellStyle(arena, address + arena.api.field(type, "filled").offset, progress.filled);
  writeCellStyle(arena, address + arena.api.field(type, "remaining").offset, progress.remaining);
  writeRamp(arena, address + arena.api.field(type, "ramp").offset, progress.ramp);
  return address;
}

function timedIndicator(arena: RawArena, type: "ArgandCursorOptions" | "ArgandWaitOptions",
                        style: Style, phaseUs: bigint | undefined, flag: "visible" | "ascii", value: boolean): number {
  const address = arena.value(type);
  writeCellStyle(arena, address + arena.api.field(type, "style").offset, style);
  setNativeField(arena, address, type, "phase_us", toU64(phaseUs ?? 0n));
  setNativeField(arena, address, type, flag, value ? 1 : 0);
  return address;
}

function cursorOptions(arena: RawArena, cursor: CursorOptions): number {
  const type = "ArgandCursorOptions";
  const address = timedIndicator(arena, type, cursor.style, cursor.phaseUs, "visible", cursor.visible);
  writeGlyph(arena, address + arena.api.field(type, "glyph").offset, cursor.glyph);
  return address;
}

function waitOptions(arena: RawArena, wait: WaitOptions): number {
  const type = "ArgandWaitOptions";
  const address = timedIndicator(arena, type, wait.style, wait.phaseUs, "ascii", wait.ascii ?? false);
  writePattern(arena, address + arena.api.field(type, "frames").offset, wait.frames);
  if (wait.sequence !== undefined) {
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "sequence").offset, arena.byteView(wait.sequence));
  }
  if (wait.ink !== undefined) setNativeField(arena, address, type, "ink", packedColor(wait.ink));
  if (wait.inkAlpha !== undefined) arena.setFloat64(address + arena.api.field(type, "ink_alpha").offset, wait.inkAlpha);
  return address;
}

function scrollbarOptions(arena: RawArena, bar: ScrollbarOptions): number {
  const type = "ArgandScrollBarOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "content", toU32(bar.content));
  setNativeField(arena, address, type, "viewport", toU32(bar.viewport));
  setNativeField(arena, address, type, "offset", toU32(bar.offset));
  setNativeField(arena, address, type, "vertical", bar.vertical ? 1 : 0);
  setNativeField(arena, address, type, "ascii", bar.ascii ? 1 : 0);
  writeCellStyle(arena, address + arena.api.field(type, "thumb").offset, bar.thumb);
  writeCellStyle(arena, address + arena.api.field(type, "track").offset, bar.track);
  for (const [key, field] of scrollbarGlyphFields) {
    writeGlyph(arena, address + arena.api.field(type, field).offset, bar[key]);
  }
  return address;
}

const scrollbarGlyphFields = [["thumbGlyph", "thumb_glyph"], ["trackGlyph", "track_glyph"],
  ["focusedThumbGlyph", "focused_thumb_glyph"], ["focusedTrackGlyph", "focused_track_glyph"]] as const;

function writeBoxItem(arena: RawArena, address: number, item?: BoxItem): void {
  const type = "ArgandBoxItem";
  writeExtent(arena, address + arena.api.field(type, "columns").offset, item?.columns);
  writeExtent(arena, address + arena.api.field(type, "rows").offset, item?.rows);
  setNativeField(arena, address, type, "grow_columns", item?.growColumns ? 1 : 0);
  setNativeField(arena, address, type, "grow_rows", item?.growRows ? 1 : 0);
}

function boxLayout(runtime: Runtime, arena: RawArena, layout: BoxLayout): number {
  const type = "ArgandBoxLayout", address = arena.value(type);
  setNativeField(arena, address, type, "kind", enumCode(runtime, boxKind, layout.kind ?? "row"));
  setNativeField(arena, address, type, "gap", toU32(layout.gap ?? 0));
  setNativeField(arena, address, type, "horizontal", enumCode(runtime, textAlignCode, layout.horizontal ?? "start"));
  setNativeField(arena, address, type, "vertical", enumCode(runtime, textAlignCode, layout.vertical ?? "start"));
  const padding = address + arena.api.field(type, "padding").offset;
  for (const side of ["left", "top", "right", "bottom"] as const) {
    setNativeField(arena, padding, "ArgandBoxInsets", side, toU32(layout.padding?.[side] ?? 0));
  }
  writeBoxItem(arena, address + arena.api.field(type, "fallback").offset, layout.fallback);
  const items = layout.items ?? [];
  const count = toU32(items.length);
  if (count) {
    const itemType = "ArgandBoxItem", size = arena.api.size(itemType);
    const data = valueArray(arena, itemType, count);
    for (let index = 0; index < count; index++) writeBoxItem(arena, data + index * size, items[index]);
    setNativeField(arena, address, type, "items", data);
    setNativeField(arena, address, type, "item_count", count);
  }
  if (layout.offset) writeCellPoint(arena, address + arena.api.field(type, "offset").offset, layout.offset);
  return address;
}

function ruleOptions(arena: RawArena, rule: RuleOptions): number {
  const type = "ArgandRuleOptions", address = arena.value(type);
  setNativeField(arena, address, type, "vertical", rule.vertical ? 1 : 0);
  setNativeField(arena, address, type, "ascii", rule.ascii ? 1 : 0);
  writeCellStyle(arena, address + arena.api.field(type, "color").offset, rule.style ?? defaultStyle);
  writePattern(arena, address + arena.api.field(type, "pattern").offset, rule.pattern);
  return address;
}

function panelOptions(arena: RawArena, panel: PanelOptions): number {
  const type = "ArgandPanelOptions";
  const address = arena.value(type);
  if (panel.fill) setNativeField(arena, address, type, "fill", packedColor(panel.fill));
  setNativeField(arena, address, type, "framed", Number(Boolean(panel.framed)));
  setNativeField(arena, address, type, "ascii", Number(Boolean(panel.ascii)));
  if (panel.border) writeCellStyle(arena, address + arena.api.field(type, "border").offset, panel.border);
  const padding = address + arena.api.field(type, "padding").offset;
  for (const side of ["left", "top", "right", "bottom"] as const) {
    setNativeField(arena, padding, "ArgandBoxInsets", side, toU32(panel.padding?.[side] ?? 0));
  }
  if (panel.title !== undefined) {
    writePanelTitle(arena, address, panel.title, panel.titleStyle ?? defaultStyle);
  }
  writeBorder(arena, address + arena.api.field(type, "glyphs").offset, panel.glyphs);
  setNativeField(arena, address, type, "title_inset", toU32(panel.titleInset ?? 0));
  return pointerSlot(arena, address);
}

function writePanelTitle(arena: RawArena, panel: number, value: Utf8, palette: Style): void {
  const title = panel + arena.api.field("ArgandPanelOptions", "title").offset;
  const text = arena.byteView(value);
  arena.write(title + arena.api.field("ArgandLabelOptions", "text").offset, arena.read(text, arena.api.size("ArgandByteView")));
  const style = title + arena.api.field("ArgandLabelOptions", "style").offset;
  const width = style + arena.api.field("ArgandLabelStyle", "width").offset;
  setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", 1);
  setNativeField(arena, width, "ArgandWidthPolicy", "emoji", 2);
  setNativeField(arena, style, "ArgandLabelStyle", "tab_stop", 4);
  writeCellStyle(arena, style + arena.api.field("ArgandLabelStyle", "color").offset, palette);
}

function viewportOptions(arena: RawArena, viewport: ViewportOptions): number {
  const type = "ArgandViewportOptions";
  const address = arena.value(type);
  setNativeField(arena, address, type, "scroll_columns", Number(Boolean(viewport.scrollColumns)));
  setNativeField(arena, address, type, "scroll_rows", Number(Boolean(viewport.scrollRows)));
  const offset = address + arena.api.field(type, "requested").offset;
  setNativeField(arena, offset, "ArgandCellSize", "columns", toU32(viewport.requested?.columns ?? 0));
  setNativeField(arena, offset, "ArgandCellSize", "rows", toU32(viewport.requested?.rows ?? 0));
  return address;
}

function writeWindowPlacement(arena: RawArena, address: number, placement: WindowPlacement): void {
  const type = "ArgandWindowPlacement";
  writeNativeBounds(arena, address + arena.api.field(type, "floating").offset, placement.floating);
  setNativeField(arena, address, type, "mode", toU32(windowModes.indexOf(placement.mode ?? "normal")));
  setNativeField(arena, address, type, "dock", toU32(windowDocks.indexOf(placement.dock ?? "float")));
  setNativeField(arena, address, type, "dock_extent", toU32(placement.dockExtent ?? 0));
}

function writePlotBounds(arena: RawArena, address: number, bounds: PlotBounds): void {
  for (const axis of ["x", "y"] as const) {
    const target = address + arena.api.field("ArgandPlotBounds", axis).offset;
    arena.setFloat64(target + arena.api.field("ArgandPlotDomain", "min").offset, bounds[axis].min);
    arena.setFloat64(target + arena.api.field("ArgandPlotDomain", "max").offset, bounds[axis].max);
  }
}

function writeContinuousPoint(arena: RawArena, address: number, point: Point): void {
  arena.setFloat64(address + arena.api.field("ArgandPoint", "x").offset, point.x);
  arena.setFloat64(address + arena.api.field("ArgandPoint", "y").offset, point.y);
}

function readContinuousPoint(arena: RawArena, address: number): Point {
  return { x: arena.float64(address + arena.api.field("ArgandPoint", "x").offset),
    y: arena.float64(address + arena.api.field("ArgandPoint", "y").offset) };
}

function nativePath(arena: RawArena, path: Path): number {
  const points = path.points;
  const count = toU32(points.length);
  const pointSize = arena.api.size("ArgandPoint");
  const array = count ? arena.allocate(count * pointSize) : 0;
  const values = Array.from({ length: count }, (_, index) => points[index]);
  for (const [index, point] of values.entries()) writeContinuousPoint(arena, array + index * pointSize, point);
  const type = "ArgandPath";
  const native = arena.value(type);
  setNativeField(arena, native, type, "points", array);
  setNativeField(arena, native, type, "count", count);
  setNativeField(arena, native, type, "closed", path.closed ? 1 : 0);
  setNativeField(arena, native, type, "boundary", toU32(path.boundary ?? Repeat.once));
  return native;
}

function writePanelPose(arena: RawArena, address: number, pose: PanelPose): void {
  const type = "ArgandPanelPose";
  for (const field of ["anchor", "offset", "scale"] as const) {
    writeContinuousPoint(arena, address + arena.api.field(type, field).offset, pose[field]);
  }
  arena.setFloat64(address + arena.api.field(type, "turns").offset, pose.turns);
  arena.setFloat64(address + arena.api.field(type, "opacity").offset, pose.opacity);
}

function readPanelPose(arena: RawArena, address: number): PanelPose {
  const type = "ArgandPanelPose";
  return {
    anchor: readContinuousPoint(arena, address + arena.api.field(type, "anchor").offset),
    offset: readContinuousPoint(arena, address + arena.api.field(type, "offset").offset),
    scale: readContinuousPoint(arena, address + arena.api.field(type, "scale").offset),
    turns: arena.float64(address + arena.api.field(type, "turns").offset),
    opacity: arena.float64(address + arena.api.field(type, "opacity").offset),
  };
}

function nativeSurfaceMask(arena: RawArena, mask: SurfaceMask): number {
  const type = "ArgandSurfaceMask";
  const out = arena.value(type);
  const kind = mask.kind;
  const names = { rectangle: "RECTANGLE", ellipse: "ELLIPSE", diamond: "DIAMOND", roundedRectangle: "ROUNDED", alpha: "ALPHA" } as const;
  setNativeField(arena, out, type, "kind", toU32(Number(arena.api.constant(`ARGAND_SHAPE_${names[kind]}`))));
  writeNativeBounds(arena, out + arena.api.field(type, "bounds").offset, mask.bounds);
  if (kind === "roundedRectangle") {
    arena.setFloat64(out + arena.api.field(type, "radius").offset, mask.radius);
  }
  if (kind === "alpha") {
    const bytes = mask.alpha;
    const count = bytes.length;
    const alpha = count ? arena.allocate(count) : 0;
    if (count) arena.write(alpha, bytes);
    setNativeField(arena, out, type, "alpha", alpha);
    setNativeField(arena, out, type, "stride", toU32(mask.stride));
    setNativeField(arena, out, type, "count", count);
  }
  return out;
}

function synchronousCompositionValue<T>(value: T, message: string): T {
  if (typeof value === "object" && value !== null && "then" in value && typeof value.then === "function") {
    void Promise.resolve(value).catch(() => {});
    throw new TypeError(message);
  }
  return value;
}

function panelRemapper(runtime: Runtime, remap: NonNullable<PanelLayer["remap"]>): RawCallbacks {
  return runtime.raw.callbacks({
    ArgandPanelRemap(frame) {
      const arena = frame.arena;
      const type = "ArgandPanelSample";
      const sample = arena.pointer(frame.argument(0));
      const time = arena.api.field(type, "elapsed_us");
      const pixel = synchronousCompositionValue(remap({
        destination: readContinuousPoint(arena, sample + arena.api.field(type, "destination").offset),
        source: readContinuousPoint(arena, sample + arena.api.field(type, "source").offset),
        viewportSize: nativeSize(arena, sample + arena.api.field(type, "viewport_size").offset),
        regionSize: nativeSize(arena, sample + arena.api.field(type, "region_size").offset),
        elapsedUs: arena.unsigned(sample + time.offset, time.size),
      }), "Panel remap must return a pixel synchronously");
      const outputType = "ArgandPanelPixel";
      const out = arena.value(outputType);
      writeContinuousPoint(arena, out + arena.api.field(outputType, "source").offset, pixel.source);
      arena.setFloat64(out + arena.api.field(outputType, "opacity").offset, pixel.opacity);
      frame.writeOutput(1, out, arena.api.size(outputType));
    },
  });
}

class FrameArguments {
  readonly #sources = new Map<object, { publication: object; frame: number }>();
  readonly #releases: (() => void)[] = [];
  readonly #callbacks: RawCallbacks[] = [];

  constructor(readonly runtime: Runtime, readonly arena: RawArena, private readonly destination?: OwnedTree) {}

  alreadyBorrowed(owner: OffscreenFrame, frame: number): void {
    this.#sources.set(owner, { publication: owner, frame });
  }

  frame(value: Frame): number {
    const source = frameSources.get(value);
    if (!source || source.runtime !== this.runtime) throw this.runtime.failure(1);
    let held = this.#sources.get(source.owner);
    if (!held) {
      const lease = source.claim(this.destination);
      if (lease.release) this.#releases.push(lease.release);
      const frame = lease.published
        ? this.arena.pointer(this.arena.call("argand_tree_frame", pointerSlot(this.arena, lease.handle)))
        : lease.handle;
      if (!frame) throw this.runtime.failure(5);
      held = { publication: source.publication, frame };
      this.#sources.set(source.owner, held);
    }
    if (held.publication !== source.publication) throw this.runtime.failure(5);
    return held.frame;
  }

  callback(handler: RawCallbacks): RawCallbacks {
    this.#callbacks.push(handler);
    return handler;
  }

  run<T>(name: string, destination: number, type: string, layers: readonly T[], write: (at: number, layer: T) => void): void {
    const arena = this.arena;
    const count = toU32(layers.length);
    const size = arena.api.size(type);
    const array = count ? arena.allocate(count * size) : 0;
    const values = Array.from({ length: count }, (_, index) => layers[index]);
    for (const [index, layer] of values.entries()) write(array + index * size, layer);
    const result = arena.call(name, pointerSlot(arena, destination), pointerSlot(arena, array), sizeSlot(arena, count));
    const status = Number(arena.unsigned(result, arena.api.size("ArgandResult"))) | 0;
    const failures = this.#callbacks.flatMap(callback =>
      callback.takeErrors().map(cause => ({ phase: "paint" as const, cause })));
    if (failures.length) throw new CallError(status ? this.runtime.failure(status) : null, failures);
    this.runtime.check(status);
  }

  close(): void {
    for (const callback of this.#callbacks) callback.close();
    for (const release of this.#releases) release();
  }
}

function writePanelLayer(batch: FrameArguments, out: number, layer: PanelLayer): void {
  const { arena, runtime } = batch;
  const type = "ArgandPanelLayer";
  setNativeField(arena, out, type, "source", batch.frame(layer.source));
  writeNativeBounds(arena, out + arena.api.field(type, "region").offset, layer.region);
  writeNativeBounds(arena, out + arena.api.field(type, "viewport").offset, layer.viewport);
  writePanelPose(arena, out + arena.api.field(type, "pose").offset, layer.pose);
  setNativeField(arena, out, type, "elapsed_us", toU64(layer.elapsedUs ?? 0n));
  const mask = layer.mask;
  if (mask) setNativeField(arena, out, type, "mask", nativeSurfaceMask(arena, mask));
  const remap = layer.remap;
  if (remap) {
    const handler = batch.callback(panelRemapper(runtime, remap));
    setNativeField(arena, out, type, "remap", handler.function("ArgandPanelRemap"));
    setNativeField(arena, out, type, "remap_context", handler.context);
  }
}

function writeSurfaceOwners(batch: FrameArguments, out: number, type: string, owners: SurfaceOwners = "clear"): void {
  const { arena, runtime } = batch;
  const policy = typeof owners === "object" && owners !== null ? 2
    : owners === "shared" ? 1 : owners === "clear" ? 0 : -1;
  if (policy < 0) throw runtime.failure(1);
  setNativeField(arena, out, type, "owners", policy);
  if (typeof owners !== "object" || owners === null) return;
  const map = owners.map;
  if (typeof map !== "function") throw runtime.failure(1);
  const handler = batch.callback(runtime.raw.callbacks({
    ArgandSurfaceMapOwner(frame) {
      const callbackArena = frame.arena;
      const size = callbackArena.api.size("ArgandOwnerToken");
      const owner = callbackArena.unsigned(frame.argument(0), size);
      const mapped = synchronousCompositionValue(map(owner), "Surface owner map must return synchronously");
      const value = callbackArena.value("ArgandOwnerToken");
      callbackArena.setUnsigned(value, size, toU64(mapped));
      frame.writeOutput(1, value, size);
    },
  }));
  setNativeField(arena, out, type, "map_owner", handler.function("ArgandSurfaceMapOwner"));
  setNativeField(arena, out, type, "owner_context", handler.context);
}

function projectPanelLayers(runtime: Runtime, destination: OwnedTree, paint: number, layers: readonly PanelLayer[]): void {
  runtime.raw.withArena(arena => {
    const batch = new FrameArguments(runtime, arena, destination);
    try {
      batch.run("argand_paint_project_panels", paint, "ArgandPanelLayer", layers, (out, layer) => writePanelLayer(batch, out, layer));
    } finally {
      batch.close();
    }
  });
}

function statusAreaOptions(arena: RawArena, area: StatusAreaOptions): number {
  const type = "ArgandStatusAreaOptions", out = arena.value(type);
  const at = (name: string) => out + arena.api.field(type, name).offset;
  writeTint(arena, at("fill"), area.fill);
  setNativeField(arena, out, type, "framed", area.framed ? 1 : 0);
  writeBorder(arena, at("border"), area.border);
  writeTint(arena, at("border_ink"), area.borderInk);
  setNativeField(arena, out, type, "padding", toU32(area.padding ?? 0));
  setNativeField(arena, out, type, "margin", toU32(area.margin ?? 0));
  setNativeField(arena, out, type, "layout", choiceCode(arena, ["ordered", "queue", "direct"], area.layout));
  arena.setFloat64(at("speed_x"), area.speedX ?? 0);
  arena.setFloat64(at("speed_y"), area.speedY ?? 0);
  setNativeField(arena, out, type, "fade_us", toU64(area.fadeUs ?? 0n));
  setNativeField(arena, out, type, "gap_us", toU64(area.gapUs ?? 0n));
  setNativeField(arena, out, type, "hide_empty", area.hideEmpty ? 1 : 0);
  writeTint(arena, at("text"), area.text);
  setNativeField(arena, out, type, "max_messages", toU32(area.maxMessages ?? 0));
  setNativeField(arena, out, type, "max_actions", toU32(area.maxActions ?? 0));
  setNativeField(arena, out, type, "max_key_bytes", toU32(area.maxKeyBytes ?? 0));
  return pointerSlot(arena, out);
}

function statusMessage(arena: RawArena, message: StatusMessage): number {
  const type = "ArgandStatusMessage", out = arena.value(type);
  const at = (name: string) => out + arena.api.field(type, name).offset;
  const time = (name: string, value?: bigint) => setNativeField(arena, out, type, name, toU64(value ?? 0n));
  time("id", message.id);
  copyNativeValue(arena, "ArgandByteView", at("text"), arena.byteView(message.text));
  if (message.key !== undefined) copyNativeValue(arena, "ArgandByteView", at("key"), arena.byteView(message.key));
  setNativeField(arena, out, type, "mode", choiceCode(arena,
    ["static", "horizontal", "vertical", "fade", "pop", "horizontalFade", "verticalFade"], message.mode));
  setNativeField(arena, out, type, "priority", toU32(message.priority ?? 0));
  time("ready_us", message.readyUs);
  time("duration_us", message.durationUs);
  time("dwell_per_cluster_us", message.dwellPerClusterUs);
  time("min_duration_us", message.minDurationUs);
  time("max_duration_us", message.maxDurationUs);
  if (message.position) writeCellPoint(arena, at("position"), message.position);
  setNativeField(arena, out, type, "coalesce", choiceCode(arena, ["none", "count", "replaceQueued"], message.coalesce));
  setNativeField(arena, out, type, "important", message.important ? 1 : 0);
  const actions = message.actions ?? [];
  if (actions.length) {
    const actionType = "ArgandStatusAction", size = arena.api.size(actionType), base = valueArray(arena, actionType, actions.length);
    actions.forEach((action, index) => {
      const entry = base + index * size;
      setNativeField(arena, entry, actionType, "id", toU64(action.id));
      copyNativeValue(arena, "ArgandByteView", entry + arena.api.field(actionType, "label").offset, arena.byteView(action.label));
      arena.setFloat64(entry + arena.api.field(actionType, "value").offset, action.value ?? 0);
      setNativeField(arena, entry, actionType, "dismiss", action.dismiss ? 1 : 0);
    });
    setNativeField(arena, out, type, "actions", base);
    setNativeField(arena, out, type, "action_count", actions.length);
  }
  return pointerSlot(arena, out);
}

/** Mix rule callbacks of mounted options live as long as the options. */
function mixScopeOf(callbacks: OptionCallbacks | undefined): MixScope | undefined {
  return callbacks && { raw: callbacks.runtime.raw, keep: made => callbacks.keep(new Registration(made)),
    fail: cause => callbacks.host.fail("mixRule", cause) };
}

function writePlotReveal(arena: RawArena, reveal: number, value: PlotReveal): void {
  setNativeField(arena, reveal, "ArgandPlotReveal", "start_us", toU64(value.startUs ?? 0n));
  setNativeField(arena, reveal, "ArgandPlotReveal", "duration_us", toU64(value.durationUs));
  setNativeField(arena, reveal, "ArgandPlotReveal", "easing", toU32(value.easing ?? Easing.linear));
  const style = value.style === undefined ? 0 : ["wipe", "grow"].indexOf(value.style);
  if (style < 0) throw arena.error(1);
  setNativeField(arena, reveal, "ArgandPlotReveal", "style", style);
}

function writeSamplePaint(arena: RawArena, address: number, sample: PlotSamplePaint | undefined,
  callbacks: OptionCallbacks | undefined): void {
  if (!sample) return;
  if (!callbacks) throw arena.error(7);
  // The options borrow the paint for as long as they are mounted.
  const lasting = callbacks.runtime.raw.openArena();
  try {
    const paint = paintSourceAddress(callbacks.runtime, lasting, sample.paint);
    const type = "ArgandPlotPaint";
    setNativeField(arena, address, type, "paint", paint);
    const origin = address + arena.api.field(type, "origin").offset;
    arena.setFloat64(origin, sample.origin?.x ?? 0);
    arena.setFloat64(origin + 8, sample.origin?.y ?? 0);
    arena.setFloat64(address + arena.api.field(type, "index").offset, sample.index ?? 0);
    setNativeField(arena, address, type, "repaint_us", toU64(sample.repaintUs ?? 0n));
  } catch (cause) {
    lasting.close();
    throw cause;
  }
  callbacks.keep(new Registration(undefined, undefined, [], lasting));
}

function plotOptions(arena: RawArena, plot: PlotOptions, callbacks?: OptionCallbacks): number {
  const type = "ArgandPlotOptions";
  const options = arena.value(type);
  const data = plot.data;
  const count = data.length;
  const datumSize = arena.api.size("ArgandPlotDatum");
  const entries = count ? arena.allocate(count * datumSize) : 0;
  const pointOffset = arena.api.field("ArgandPlotDatum", "point").offset;
  const axes = { x: arena.api.field("ArgandPoint", "x").offset, y: arena.api.field("ArgandPoint", "y").offset };
  for (let index = 0; index < count; index++) {
    const datum = data[index];
    const entry = entries + index * datumSize;
    arena.setFloat64(entry + pointOffset + axes.x, datum.x);
    arena.setFloat64(entry + pointOffset + axes.y, datum.y);
    if (datum.color) setNativeField(arena, entry, "ArgandPlotDatum", "color", packedColor(datum.color));
  }
  setNativeField(arena, options, type, "kind", toU32(plotKinds.indexOf(plot.kind)));
  setNativeField(arena, options, type, "data", entries);
  setNativeField(arena, options, type, "count", count);
  setNativeField(arena, options, type, "data_limit", toU32(plot.dataLimit ?? 0));
  setNativeField(arena, options, type, "sample_stride", toU32(plot.sampleStride ?? 0));
  const domain = plot.domain;
  setNativeField(arena, options, type, "auto_x", !domain || plot.autoX ? 1 : 0);
  setNativeField(arena, options, type, "auto_y", !domain || plot.autoY ? 1 : 0);
  if (domain) {
    writePlotBounds(arena, options + arena.api.field(type, "domain").offset, domain);
  }
  arena.setFloat64(options + arena.api.field(type, "baseline").offset, plot.baseline ?? 0);
  arena.setFloat64(options + arena.api.field(type, "hole_ratio").offset, plot.holeRatio ?? 0);
  arena.setFloat64(options + arena.api.field(type, "cell_aspect").offset, plot.cellAspect ?? 0);
  setNativeField(arena, options, type, "ascii", plot.ascii ? 1 : 0);
  setNativeField(arena, options, type, "equal_units", plot.equalUnits ? 1 : 0);
  setNativeField(arena, options, type, "sample_colors", plot.sampleColors ? 1 : 0);
  setNativeField(arena, options, type, "sampling", toU32(glyphStyles.indexOf(plot.sampling ?? "cell")));
  setNativeField(arena, options, type, "foreground", packedColor(plot.foreground ?? defaultStyle.foreground));
  setNativeField(arena, options, type, "background", packedColor(plot.background ?? defaultStyle.background));
  if (plot.preferred) writeNativeSize(arena, options + arena.api.field(type, "preferred").offset, plot.preferred);
  if (plot.reveal) writePlotReveal(arena, options + arena.api.field(type, "reveal").offset, plot.reveal);
  const real = (name: string, value?: number) => arena.setFloat64(options + arena.api.field(type, name).offset, value ?? 0);
  real("bar_fill", plot.barFill);
  setNativeField(arena, options, type, "bar_gap", toU32(plot.barGap ?? 0));
  setNativeField(arena, options, type, "bar_snap", plot.barSnap ? 1 : 0);
  setNativeField(arena, options, type, "bar_horizontal", plot.barHorizontal ? 1 : 0);
  real("start_degrees", plot.startDegrees);
  real("sweep_degrees", plot.sweepDegrees);
  real("visible_degrees", plot.visibleDegrees);
  setNativeField(arena, options, type, "counterclockwise", plot.counterclockwise ? 1 : 0);
  real("rim_inset", plot.rimInset);
  real("radius", plot.radius);
  if (plot.center) {
    const center = options + arena.api.field(type, "center").offset;
    arena.setFloat64(center, plot.center.x);
    arena.setFloat64(center + 8, plot.center.y);
  }
  setNativeField(arena, options, type, "sample_centers", plot.sampleCenters ? 1 : 0);
  const marker = plot.marker === undefined ? 0 : ["point", "plus"].indexOf(plot.marker);
  if (marker < 0) throw arena.error(1);
  setNativeField(arena, options, type, "marker", marker);
  setNativeField(arena, options, type, "average", averageCode(arena, plot.average));
  setNativeField(arena, options, type, "line_rule", lineRuleCode(arena, plot.lineRule));
  writeGround(arena, options + arena.api.field(type, "ground").offset, plot.ground, mixScopeOf(callbacks));
  setNativeField(arena, options, type, "cell_rule", cellRuleCode(arena, plot.cellRule));
  if (plot.ink || plot.turn) {
    if (!callbacks) throw arena.error(7);
    if (plot.ink) callbacks.keep(plotInkRecord(callbacks.host, arena, options + arena.api.field(type, "ink").offset, plot.ink));
    if (plot.turn) callbacks.keep(plotTurnRecord(callbacks.host, arena, options, plot.turn));
  }
  writeSamplePaint(arena, options + arena.api.field(type, "sample_paint").offset, plot.samplePaint, callbacks);
  return pointerSlot(arena, options);
}

function digitsOptions(arena: RawArena, digits: DigitsOptions, callbacks?: OptionCallbacks): number {
  const type = "ArgandDigitsOptions";
  const address = arena.value(type);
  const fractionalDigits = toU32(digits.fractionalDigits ?? 0);
  if (fractionalDigits > 255) throw new RangeError("Expected an unsigned 8-bit integer");
  setNativeField(arena, address, type, "value", toI64(digits.value));
  setNativeField(arena, address, type, "fractional_digits", fractionalDigits);
  setNativeField(arena, address, type, "ascii", digits.ascii ? 1 : 0);
  setNativeField(arena, address, type, "foreground", packedColor(digits.foreground ?? defaultStyle.foreground));
  setNativeField(arena, address, type, "background", packedColor(digits.background ?? defaultStyle.background));
  const face = digits.face === undefined ? 0 : ["strokes", "segments", "blocks", "cells"].indexOf(digits.face);
  if (face < 0) throw arena.error(1);
  setNativeField(arena, address, type, "face", face);
  const minimum = toU32(digits.minimumDigits ?? 0);
  if (minimum > 255) throw new RangeError("Expected an unsigned 8-bit integer");
  setNativeField(arena, address, type, "minimum_digits", minimum);
  const glyphAt = (name: string) => address + arena.api.field(type, name).offset;
  writeGlyph(arena, glyphAt("glyph"), digits.glyph);
  writeGlyph(arena, glyphAt("low_glyph"), digits.lowGlyph);
  writeGlyph(arena, glyphAt("high_glyph"), digits.highGlyph);
  setNativeField(arena, address, type, "stroke", toU32(digits.stroke ?? 0));
  setNativeField(arena, address, type, "sampling", toU32(glyphStyles.indexOf(digits.sampling ?? "cell")));
  setNativeField(arena, address, type, "average", averageCode(arena, digits.average));
  setNativeField(arena, address, type, "scale", toU32(digits.scale ?? 0));
  if (digits.text !== undefined) copyNativeValue(arena, "ArgandByteView", glyphAt("text"), arena.byteView(digits.text));
  if (digits.reveal) writePlotReveal(arena, glyphAt("reveal"), digits.reveal);
  writeGround(arena, glyphAt("ground"), digits.ground, mixScopeOf(callbacks));
  setNativeField(arena, address, type, "cell_rule", cellRuleCode(arena, digits.cellRule));
  if (digits.ink || digits.cells) {
    if (!callbacks) throw arena.error(7);
    if (digits.ink) callbacks.keep(digitsInkRecord(callbacks.host, arena, glyphAt("ink"), digits.ink));
    if (digits.cells) callbacks.keep(digitsCellFaceRecord(callbacks.host, arena, glyphAt("cells"), digits.cells));
  }
  writeSamplePaint(arena, glyphAt("sample_paint"), digits.samplePaint, callbacks);
  const choice = (name: string, words: readonly string[], word: string | undefined) => {
    const index = word === undefined ? 0 : words.indexOf(word);
    if (index < 0) throw arena.error(1);
    setNativeField(arena, address, type, name, index);
  };
  choice("fit", ["keep", "grow", "fill"], digits.fit);
  choice("across", ["auto", "start", "middle", "end"], digits.across);
  choice("down", ["auto", "start", "middle", "end"], digits.down);
  return pointerSlot(arena, address);
}

function particleEffectRecipePointer(arena: RawArena, recipe: ParticleRecipe): number {
  const options = arena.value("ArgandParticleEffectOptions");
  const slot = pointerSlot(arena, options);
  arena.result("argand_particle_effect_recipe", enumSlot(arena, "ArgandParticleRecipe", particleRecipes.indexOf(recipe)), slot);
  return slot;
}

function particleEffectOptions(arena: RawArena, effect: ParticleEffectOptions | ParticleEffect): number {
  if ("view" in effect) return authoredParticleEffectPointer(arena, effect, true);
  const type = "ArgandParticleEffectOptions";
  const slot = particleEffectRecipePointer(arena, effect.recipe);
  const options = arena.pointer(slot);
  const view = options + arena.api.field(type, "view").offset;
  const viewType = "ArgandParticleViewOptions";
  const emitter = view + arena.api.field(viewType, "emitter").offset;
  const emitterType = "ArgandParticleEmitterOptions";
  setNativeField(arena, emitter, emitterType, "seed", toU64(effect.seed ?? 0n));
  setNativeField(arena, emitter, emitterType, "stream", toU64(effect.stream ?? 0n));
  setNativeField(arena, emitter, emitterType, "start_us", toU64(effect.startUs ?? 0n));
  if (effect.preferred) writeNativeSize(arena, view + arena.api.field(viewType, "preferred").offset, effect.preferred);
  return slot;
}

function writeParticleRange(arena: RawArena, address: number, range: ParticleRange): void {
  writeContinuousPoint(arena, address + arena.api.field("ArgandParticleRange", "min").offset, range.min);
  writeContinuousPoint(arena, address + arena.api.field("ArgandParticleRange", "max").offset, range.max);
}

function particleEmitterOptions(arena: RawArena, options: ParticleEmitterOptions): number {
  const address = arena.call("argand_particle_emitter_options_default");
  const type = "ArgandParticleEmitterOptions";
  const times = [["seed", options.seed], ["stream", options.stream], ["start_us", options.startUs],
    ["period_us", options.periodUs], ["emission_limit", options.emissionLimit],
    ["lifetime_min_us", options.lifetimeMinUs], ["lifetime_max_us", options.lifetimeMaxUs]] as const;
  for (const [name, value] of times) {
    if (value !== undefined) setNativeField(arena, address, type, name, toU64(value));
  }
  for (const [name, value] of [["births_per_tick", options.birthsPerTick], ["capacity", options.capacity],
    ["color_easing", options.colorEasing], ["max_births_per_tick", options.maxBirthsPerTick],
    ["max_capacity", options.maxCapacity]] as const) {
    if (value !== undefined) setNativeField(arena, address, type, name, toU32(value));
  }
  for (const [name, range] of [["origin", options.origin], ["velocity", options.velocity]] as const) {
    if (range === undefined) continue;
    writeParticleRange(arena, address + arena.api.field(type, name).offset, range);
  }
  const acceleration = options.acceleration;
  if (acceleration !== undefined) {
    writeContinuousPoint(arena, address + arena.api.field(type, "acceleration").offset, acceleration);
  }
  for (const [name, color] of [["birth_color", options.birthColor], ["end_color", options.endColor]] as const) {
    if (color !== undefined) {
      const { offset, size } = arena.api.field(type, name);
      arena.setUnsigned(address + offset, size, BigInt(packedColor(color)));
    }
  }
  return pointerSlot(arena, address);
}

function readParticleEmitterOptions(arena: RawArena, address: number): ParticleEmitterOptions {
  const type = "ArgandParticleEmitterOptions";
  const field = (name: string) => address + arena.api.field(type, name).offset;
  const time = (name: string) => unsignedNativeField(arena, address, type, name);
  const number = (name: string) => nativeField(arena, address, type, name);
  const range = (name: string) => {
    const start = field(name);
    return { min: readContinuousPoint(arena, start + arena.api.field("ArgandParticleRange", "min").offset),
      max: readContinuousPoint(arena, start + arena.api.field("ArgandParticleRange", "max").offset) };
  };
  return {
    seed: time("seed"), stream: time("stream"), startUs: time("start_us"), periodUs: time("period_us"),
    emissionLimit: time("emission_limit"), birthsPerTick: number("births_per_tick"), capacity: number("capacity"),
    lifetimeMinUs: time("lifetime_min_us"), lifetimeMaxUs: time("lifetime_max_us"),
    origin: range("origin"), velocity: range("velocity"), acceleration: readContinuousPoint(arena, field("acceleration")),
    birthColor: readRGBA(arena, field("birth_color")), endColor: readRGBA(arena, field("end_color")),
    colorEasing: number("color_easing") as ParticleEmitterOptions["colorEasing"],
    maxBirthsPerTick: number("max_births_per_tick"), maxCapacity: number("max_capacity"),
  };
}

function readParticle(arena: RawArena, address: number): ParticleSample {
  const type = "ArgandParticleSample";
  return { id: unsignedNativeField(arena, address, type, "id"),
    bornUs: unsignedNativeField(arena, address, type, "born_us"),
    ageUs: unsignedNativeField(arena, address, type, "age_us"),
    lifetimeUs: unsignedNativeField(arena, address, type, "lifetime_us"),
    progress: arena.float64(address + arena.api.field(type, "progress").offset),
    position: readContinuousPoint(arena, address + arena.api.field(type, "position").offset),
    velocity: readContinuousPoint(arena, address + arena.api.field(type, "velocity").offset),
    color: readRGBA(arena, address + arena.api.field(type, "color").offset) };
}

function writeParticleTrail(arena: RawArena, address: number, options: ParticleTrailOptions): void {
  const type = "ArgandParticleTrailOptions";
  setNativeField(arena, address, type, "spacing_us", toU64(options.spacingUs));
  setNativeField(arena, address, type, "samples", toU32(options.samples));
  setNativeField(arena, address, type, "max_samples", toU32(options.maxSamples ?? 0));
}

function particlePaint(arena: RawArena, options: ParticlePaintOptions): number {
  const type = "ArgandParticlePaintOptions", address = arena.call("argand_particle_paint_options_default");
  const { glyph, width, trail, trailOpacity, maxGlyphBytes } = options;
  if (maxGlyphBytes !== undefined) setNativeField(arena, address, type, "max_glyph_bytes", toU32(maxGlyphBytes));
  if (glyph !== undefined) {
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "glyph").offset, arena.byteView(glyph));
  }
  if (width !== undefined) writeWidthPolicy(arena, address + arena.api.field(type, "width").offset, width);
  if (trail !== undefined) writeParticleTrail(arena, address + arena.api.field(type, "trail").offset, trail);
  if (trailOpacity !== undefined) arena.setFloat64(address + arena.api.field(type, "trail_opacity").offset, trailOpacity);
  return address;
}

function particleViewPointer(arena: RawArena, options: ParticleViewOptions): number {
  const type = "ArgandParticleViewOptions", address = arena.call("argand_particle_view_options_default");
  const { emitter, paint, preferred, frameIntervalUs } = options;
  if (emitter !== undefined) {
    copyNativeValue(arena, "ArgandParticleEmitterOptions", address + arena.api.field(type, "emitter").offset,
      arena.pointer(particleEmitterOptions(arena, emitter)));
  }
  if (paint !== undefined) {
    copyNativeValue(arena, "ArgandParticlePaintOptions", address + arena.api.field(type, "paint").offset,
      particlePaint(arena, paint));
  }
  if (preferred !== undefined) writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, preferred);
  if (frameIntervalUs !== undefined) setNativeField(arena, address, type, "frame_interval_us", toU64(frameIntervalUs));
  return pointerSlot(arena, address);
}

function readParticlePaint(runtime: Runtime, arena: RawArena, address: number): ParticlePaintOptions {
  const field = (name: string) => address + arena.api.field("ArgandParticlePaintOptions", name).offset;
  const width = field("width"), trail = field("trail");
  return {
    glyph: readByteView(runtime, arena, field("glyph")),
    width: {
      ambiguous: nativeField(arena, width, "ArgandWidthPolicy", "ambiguous") as WidthPolicy["ambiguous"],
      emoji: nativeField(arena, width, "ArgandWidthPolicy", "emoji") as WidthPolicy["emoji"],
    },
    trail: {
      spacingUs: unsignedNativeField(arena, trail, "ArgandParticleTrailOptions", "spacing_us"),
      samples: nativeField(arena, trail, "ArgandParticleTrailOptions", "samples"),
      maxSamples: nativeField(arena, trail, "ArgandParticleTrailOptions", "max_samples"),
    },
    trailOpacity: arena.float64(field("trail_opacity")),
    maxGlyphBytes: nativeField(arena, address, "ArgandParticlePaintOptions", "max_glyph_bytes"),
  };
}

function readParticleEffect(runtime: Runtime, arena: RawArena, address: number): ParticleEffect {
  const type = "ArgandParticleEffectOptions";
  const view = address + arena.api.field(type, "view").offset;
  const viewType = "ArgandParticleViewOptions";
  const motion = address + arena.api.field(type, "motion").offset;
  const motionType = "ArgandParticleEffectMotion";
  const motionField = (name: string) => motion + arena.api.field(motionType, name).offset;
  return {
    view: {
      emitter: readParticleEmitterOptions(arena, view + arena.api.field(viewType, "emitter").offset),
      paint: readParticlePaint(runtime, arena, view + arena.api.field(viewType, "paint").offset),
      preferred: nativeSize(arena, view + arena.api.field(viewType, "preferred").offset),
      frameIntervalUs: unsignedNativeField(arena, view, viewType, "frame_interval_us"),
    },
    motion: {
      radial: nativeField(arena, motion, motionType, "radial") !== 0,
      directionTurns: arena.float64(motionField("direction_turns")), sweepTurns: arena.float64(motionField("sweep_turns")),
      speedMin: arena.float64(motionField("speed_min")), speedMax: arena.float64(motionField("speed_max")),
      swayAmplitude: readContinuousPoint(arena, motionField("sway_amplitude")),
      swayPeriodUs: unsignedNativeField(arena, motion, motionType, "sway_period_us"),
      glitterPeriodUs: unsignedNativeField(arena, motion, motionType, "glitter_period_us"),
      glitterMinAlpha: nativeField(arena, motion, motionType, "glitter_min_alpha"),
    },
  };
}

function authoredParticleEffectPointer(arena: RawArena, effect: ParticleEffect, mounted: boolean): number {
  const type = "ArgandParticleEffectOptions", address = arena.value(type);
  const viewType = "ArgandParticleViewOptions", view = address + arena.api.field(type, "view").offset;
  if (mounted) {
    copyNativeValue(arena, viewType, view, arena.pointer(particleViewPointer(arena, effect.view)));
  } else {
    copyNativeValue(arena, "ArgandParticleEmitterOptions", view + arena.api.field(viewType, "emitter").offset,
      arena.pointer(particleEmitterOptions(arena, effect.view.emitter ?? {})));
  }
  const motionType = "ArgandParticleEffectMotion", motion = address + arena.api.field(type, "motion").offset;
  const options = effect.motion;
  setNativeField(arena, motion, motionType, "radial", options.radial ? 1 : 0);
  for (const [name, value] of [["direction_turns", options.directionTurns], ["sweep_turns", options.sweepTurns],
    ["speed_min", options.speedMin], ["speed_max", options.speedMax]] as const) {
    arena.setFloat64(motion + arena.api.field(motionType, name).offset, value);
  }
  writeContinuousPoint(arena, motion + arena.api.field(motionType, "sway_amplitude").offset, options.swayAmplitude);
  setNativeField(arena, motion, motionType, "sway_period_us", toU64(options.swayPeriodUs));
  setNativeField(arena, motion, motionType, "glitter_period_us", toU64(options.glitterPeriodUs));
  const minAlpha = toU32(options.glitterMinAlpha);
  if (minAlpha > 255) throw new RangeError("Expected an unsigned 8-bit integer");
  setNativeField(arena, motion, motionType, "glitter_min_alpha", minAlpha);
  return pointerSlot(arena, address);
}

function visualBranchOptions(arena: RawArena, options: VisualBranchOptions): number {
  const type = "ArgandVisualBranchOptions", address = arena.call("argand_visual_branch_options_default");
  for (const [name, value] of [["seed", options.seed], ["stream", options.stream], ["start_us", options.startUs],
    ["lifetime_us", options.lifetimeUs], ["reveal_us", options.revealUs], ["flicker_us", options.flickerUs]] as const) {
    if (value !== undefined) setNativeField(arena, address, type, name, toU64(value));
  }
  for (const [name, value] of [["trunk_segments", options.trunkSegments], ["branch_count", options.branchCount],
    ["branch_segments", options.branchSegments], ["jitter_cells", options.jitterCells],
    ["branch_reach_cells", options.branchReachCells], ["max_segments", options.maxSegments]] as const) {
    if (value !== undefined) setNativeField(arena, address, type, name, toU32(value));
  }
  for (const [name, point] of [["start", options.start], ["end", options.end]] as const) {
    if (point !== undefined) writeCellPoint(arena, address + arena.api.field(type, name).offset, point);
  }
  const color = options.color;
  if (color !== undefined) {
    copyNativeValue(arena, "ArgandRgba", address + arena.api.field(type, "color").offset, rgbaSlot(arena, color));
  }
  const alpha = options.flickerMinAlpha;
  if (alpha !== undefined) {
    if (toU32(alpha) > 255) throw new RangeError("Flicker minimum alpha must be an unsigned byte");
    setNativeField(arena, address, type, "flicker_min_alpha", alpha);
  }
  return pointerSlot(arena, address);
}

type UseParticleSource = <T>(call: (arena: RawArena, native: number) => T) => T;
type ParticleSource = { readonly runtime: Runtime; readonly use: UseParticleSource };
const particleEmitterSources = new WeakMap<ParticleEmitter, ParticleSource>();

function ownedNativeSource(runtime: Runtime, handle: number, destroy: string) {
  let busy = false;
  function use<T>(call: (arena: RawArena, native: number) => T): T {
    if (!handle) throw runtime.failure(5);
    if (busy) throw runtime.failure(6);
    busy = true;
    try {
      return runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle)));
    } finally { busy = false; }
  }
  function close(): void {
    if (!handle) return;
    use((arena, native) => { arena.call(destroy, native); });
    handle = 0;
  }
  return { runtime, use, close };
}

function readDecoderResult(runtime: Runtime, arena: RawArena, address: number): InputRead {
  const type = "ArgandInputRead";
  const status = nativeField(arena, address, type, "status");
  const consumed = nativeField(arena, address, type, "consumed");
  if (status !== 1) return { status: status === 2 ? "discarded" : "pending", consumed };
  const event = address + arena.api.field(type, "event").offset;
  // Decoder output contains host events only. Focus-out is a host cancellation.
  let input = readObservedInput(runtime, arena, event) as Input;
  if (input.kind === EventKind.key) {
    const text = readByteView(runtime, arena, address + arena.api.field(type, "key_text").offset);
    if (text.length) input = { ...input, text };
  }
  return { status: "ready", consumed, at: unsignedNativeField(arena, event, "ArgandEvent", "at"), input };
}

function ownedInputDecoder(runtime: Runtime, handle: number): InputDecoder {
  const { use, close } = ownedNativeSource(runtime, handle, "argand_input_destroy");
  return Object.freeze<InputDecoder>({
    read: (bytes, now) => use((arena, decoder) => {
      if (typedArrayTag.call(bytes) !== "Uint8Array") throw runtime.failure(1);
      const length = typedArrayLength.call(bytes);
      const input = length === 0 ? new Uint8Array() : new Uint8Array(
        typedArrayBuffer.call(bytes), typedArrayOffset.call(bytes), length);
      const out = arena.value("ArgandInputRead");
      try {
        arena.result("argand_input_read", decoder, arena.byteView(input), timeSlot(arena, now), pointerSlot(arena, out));
      } catch (error) {
        if (error instanceof NativeError && error.code === 3) {
          throw new InputReadError(error, readDecoderResult(runtime, arena, out));
        }
        throw error;
      }
      return readDecoderResult(runtime, arena, out);
    }),
    deadline: () => use((arena, decoder) => {
      const out = arena.value("ArgandTimeUs");
      const scheduled = arena.call("argand_input_deadline", decoder, pointerSlot(arena, out));
      return arena.unsigned(scheduled, arena.api.size("_Bool")) !== 0n
        ? arena.unsigned(out, arena.api.size("ArgandTimeUs")) : undefined;
    }),
    expectCursorReport: expected => use((arena, decoder) => {
      arena.result("argand_input_expect_cursor_report", decoder, boolSlot(arena, expected));
    }),
    askPictures: (now, write) => use((arena, decoder) => withAnsiWriter(runtime, write, (writer, context) =>
      arena.result("argand_pictures_ask_terminal", decoder, timeSlot(arena, now), pointerSlot(arena, writer), pointerSlot(arena, context)))),
    picturesAnswered: (now, write, pictures = {}) => use((arena, decoder) => withAnsiWriter(runtime, write, (writer, context) => {
      const type = "ArgandTerminalPictures", out = arena.value(type), answer = arena.value("ArgandTerminalAnswer");
      writeTerminalPictures(runtime, arena, out, pictures);
      arena.result("argand_pictures_answered", decoder, timeSlot(arena, now), pointerSlot(arena, writer), pointerSlot(arena, context),
        pointerSlot(arena, answer), pointerSlot(arena, out));
      const small = (name: string) => nativeField(arena, out, type, name), size = (name: string) => nativeSize(arena, out + arena.api.field(type, name).offset);
      return { answer: (["unasked", "waiting", "answered", "silent"] as const)[Number(arena.unsigned(answer, arena.api.size("ArgandTerminalAnswer")))],
        pictures: { way: pictureWays[small("way")], cell: size("cell"), stepPixels: small("step_pixels"), mostPixels: small("most_pixels"),
          terminalBytes: small("terminal_bytes"), firstId: small("first_id"), tmux: small("tmux") !== 0, colors: small("colors"),
          imagePixels: size("image_pixels") } };
    })),
    cancel: (now, reason) => use((arena, decoder) => {
      const out = arena.value("ArgandEvent");
      arena.result("argand_input_cancel", decoder, timeSlot(arena, now), enumSlot(arena, "ArgandCancelReason", reason), pointerSlot(arena, out));
      return readObservedInput(runtime, arena, out) as Input;
    }),
    close,
  });
}

function particleDeadline(arena: RawArena, runtime: Runtime, native: number, operation: string,
  now: bigint, motion: Motion, frameIntervalUs: bigint): bigint | undefined {
  const type = "ArgandDeadline", out = arena.value(type);
  arena.result(operation, native, timeSlot(arena, now),
    enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), timeSlot(arena, frameIntervalUs),
    pointerSlot(arena, out));
  return nativeField(arena, out, type, "scheduled") ? unsignedNativeField(arena, out, type, "at") : undefined;
}

function ownedParticleEmitter(runtime: Runtime, handle: number): ParticleEmitter {
  const source = ownedNativeSource(runtime, handle, "argand_particle_emitter_destroy");
  const { use, close } = source;
  const emitter = Object.freeze<ParticleEmitter>({
    sample: now => use((arena, native) => readNativeRows(arena, "argand_particle_emitter_sample", "ArgandParticleSample",
      [native, timeSlot(arena, now)], address => readParticle(arena, address))),
    particle: (id, now) => use((arena, native) => {
      const live = arena.value("_Bool"), out = arena.value("ArgandParticleSample");
      arena.result("argand_particle_emitter_particle", native, timeSlot(arena, id), timeSlot(arena, now),
        pointerSlot(arena, live), pointerSlot(arena, out));
      return arena.unsigned(live, arena.api.size("_Bool")) === 0n ? undefined : readParticle(arena, out);
    }),
    trail: (id, now, options) => use((arena, native) => {
      const type = "ArgandParticleTrailOptions", trail = arena.value(type);
      writeParticleTrail(arena, trail, options);
      return readNativeRows(arena, "argand_particle_emitter_trail", "ArgandParticleSample",
        [native, timeSlot(arena, id), timeSlot(arena, now), trail], address => readParticle(arena, address));
    }),
    deadline: (now, motion = "full", frameIntervalUs = 0n) => use((arena, native) =>
      particleDeadline(arena, runtime, native, "argand_particle_emitter_deadline", now, motion, frameIntervalUs)),
    close,
  });
  particleEmitterSources.set(emitter, source);
  return emitter;
}

/* sizeof(WasmInput) of native/bridge.c. */
const inputBytes = 96;

function storeInput(runtime: Runtime, address: number, now: bigint, input: Input): Utf8 {
  new Uint8Array(runtime.native.memory.buffer, address, inputBytes).fill(0);
  const word = (offset: number, value: number) => runtime.view().setUint32(address + offset, toU32(value), true);
  const coordinate = (offset: number, value: number) => runtime.view().setInt32(address + offset, toI32(value), true);
  const identity = (offset: number, value: bigint) => runtime.view().setBigUint64(address + offset, toU64(value), true);
  identity(0, now);
  word(16, input.kind);
  switch (input.kind) {
    case EventKind.key:
      word(20, input.key.code);
      word(24, input.key.state ?? KeyState.press);
      word(28, input.key.modifiers ?? 0);
      word(72, input.key.place ?? 0);
      return input.text ?? "";
    case EventKind.text:
    case EventKind.paste:
      return input.text;
    case EventKind.pointerDown:
    case EventKind.pointerMove:
    case EventKind.pointerUp: {
      const at = input.at;
      identity(8, input.pointer);
      word(28, input.modifiers ?? 0);
      word(32, input.button ?? 0);
      word(36, input.pressed ?? 0);
      word(76, input.device ?? 0);
      for (const [index, value] of [input.pressure ?? 0, input.way?.x ?? 0, input.way?.y ?? 0].entries())
        runtime.view().setFloat32(address + 80 + 4 * index, value, true);
      if (at) {
        word(40, 1);
        coordinate(44, at.x);
        coordinate(48, at.y);
      }
      break;
    }
    case EventKind.pointerCancel:
      identity(8, input.pointer);
      word(68, input.reason ?? 0);
      break;
    case EventKind.hostCancel:
      word(68, input.reason ?? 0);
      break;
    case EventKind.wheel:
      word(28, input.modifiers ?? 0);
      coordinate(44, input.at.x);
      coordinate(48, input.at.y);
      coordinate(52, input.dx);
      coordinate(56, input.dy);
      word(92, input.cells ? 1 : 0);
      break;
    case EventKind.resize:
      word(60, input.size.columns);
      word(64, input.size.rows);
      break;
    case EventKind.copy:
    case EventKind.cut:
    case EventKind.selectAll:
      break;
  }
  return "";
}

type FrameLease = { readonly handle: number; readonly published?: true; readonly release?: () => void };
type FrameSource = {
  readonly owner: object;
  readonly runtime: Runtime;
  readonly publication: object;
  claim(destination?: OwnedTree): FrameLease;
};

const frameSources = new WeakMap<Frame, FrameSource>();

function createOffscreen(runtime: Runtime, size: Size): OffscreenFrame {
  return runtime.raw.withArena(arena => {
    const nativeSize = arena.value("ArgandCellSize");
    writeNativeSize(arena, nativeSize, size);
    const out = arena.value("pointer");
    arena.result("argand_frame_create", pointerSlot(arena, 0), nativeSize, pointerSlot(arena, out));
    return new OwnedOffscreenFrame(runtime, arena.pointer(out));
  });
}

function writeTerminalPictures(runtime: Runtime, arena: RawArena, address: number, pictures: TerminalPictures): void {
  const type = "ArgandTerminalPictures", way = pictureWays.indexOf(pictures.way ?? "characters");
  if (way < 0) throw runtime.failure(1);
  setNativeField(arena, address, type, "way", way);
  for (const [field, value] of [["step_pixels", pictures.stepPixels], ["most_pixels", pictures.mostPixels], ["terminal_bytes", pictures.terminalBytes],
    ["first_id", pictures.firstId], ["colors", pictures.colors]] as const) setNativeField(arena, address, type, field, toU32(value ?? 0));
  setNativeField(arena, address, type, "tmux", pictures.tmux ? 1 : 0);
  if (pictures.cell) writeNativeSize(arena, address + arena.api.field(type, "cell").offset, pictures.cell);
  if (pictures.imagePixels) writeNativeSize(arena, address + arena.api.field(type, "image_pixels").offset, pictures.imagePixels);
}

function ansiOptions(runtime: Runtime, arena: RawArena, options: AnsiOptions): number {
  const type = "ArgandAnsiPresenter", address = arena.value(type);
  const capsType = "ArgandTerminalCapabilities", caps = address + arena.api.field(type, "capabilities").offset;
  const settings = options.capabilities;
  setNativeField(arena, caps, capsType, "color", enumCode(runtime, terminalColors, settings.color ?? "mono"));
  for (const [field, value] of [["interactive", settings.interactive], ["utf8", settings.utf8], ["pointer", settings.pointer],
    ["bracketed_paste", settings.bracketedPaste], ["links", settings.links]] as const) {
    setNativeField(arena, caps, capsType, field, value ? 1 : 0);
  }
  setNativeField(arena, caps, capsType, "link_bytes", toU32(settings.linkBytes ?? 0));
  setNativeField(arena, caps, capsType, "letters", toU32(settings.letters ?? 0));
  if (settings.pictures) writeTerminalPictures(runtime, arena, caps + arena.api.field(capsType, "pictures").offset, settings.pictures);
  const glyphBit = (name: string) => Number(arena.api.constant(name));
  setNativeField(arena, caps, capsType, "glyphs", (settings.halfBlocks ? glyphBit("ARGAND_GLYPH_SET_HALF_BLOCKS") : 0) |
    (settings.braille ? glyphBit("ARGAND_GLYPH_SET_BRAILLE") : 0));
  writeWidthPolicy(arena, caps + arena.api.field(capsType, "width").offset, settings.width);
  if (options.matte) setNativeField(arena, address, type, "matte", packedColor(options.matte));
  const colors = options.palette;
  if (colors?.length) {
    const count = toU32(colors.length), colorType = "ArgandRgba";
    const size = arena.api.size(colorType), data = valueArray(arena, colorType, count);
    for (let index = 0; index < count; index++) {
      arena.setUnsigned(data + index * size, size, BigInt(packedColor(colors[index])));
    }
    const paletteType = "ArgandPaletteView", palette = address + arena.api.field(type, "palette").offset;
    setNativeField(arena, palette, paletteType, "colors", data);
    setNativeField(arena, palette, paletteType, "count", count);
  }
  return address;
}

/** Lend a writer to one native call as a function and its context. A cause of its own comes before what it led to. */
function withAnsiWriter<T>(runtime: Runtime, write: (bytes: Uint8Array) => void, call: (writer: number, context: number) => T): T {
  if (typeof write !== "function") throw runtime.failure(1);
  const handler = runtime.raw.callbacks({
    ArgandOutputWrite(callback) {
      const bytes = readByteViewBytes(callback.arena, callback.argument(0));
      synchronousCompositionValue(write(bytes), "ANSI writer must complete synchronously");
    },
  });
  try {
    return call(handler.function("ArgandOutputWrite"), handler.context);
  } catch (error) {
    const failures = handler.takeErrors();
    if (failures.length) throw failures[0];
    throw error;
  } finally {
    handler.close();
  }
}

/** An ArgandAnsiPresenter for one call. */
function withAnsiPresenter<T>(runtime: Runtime, arena: RawArena, options: AnsiOptions, write: (bytes: Uint8Array) => void,
  call: (presenter: number) => T): T {
  return withAnsiWriter(runtime, write, (writer, context) => {
    const presenter = ansiOptions(runtime, arena, options);
    setNativeField(arena, presenter, "ArgandAnsiPresenter", "write", writer);
    setNativeField(arena, presenter, "ArgandAnsiPresenter", "write_context", context);
    return call(pointerSlot(arena, presenter));
  });
}

function withFrame<T>(runtime: Runtime, arena: RawArena, frame: Frame, call: (frame: number) => T): T {
  const args = new FrameArguments(runtime, arena);
  try {
    return call(pointerSlot(arena, args.frame(frame)));
  } finally {
    args.close();
  }
}

function writeAnsi(runtime: Runtime, frame: Frame, now: bigint, options: AnsiOptions,
  write: (bytes: Uint8Array) => void): void {
  runtime.raw.withArena(arena => withFrame(runtime, arena, frame, native => withAnsiPresenter(runtime, arena, options, write, presenter =>
    arena.result("argand_ansi_present", presenter, native, pointerSlot(arena, 0), timeSlot(arena, now)))));
}

function ownedAnsiDiff(runtime: Runtime): AnsiDiff {
  const { use, close } = ownedNativeSource(runtime, runtime.raw.withArena(arena => {
    const out = arena.value("pointer");
    arena.result("argand_ansi_diff_create", pointerSlot(arena, 0), pointerSlot(arena, out));
    return arena.pointer(out);
  }), "argand_ansi_diff_destroy");
  return Object.freeze<AnsiDiff>({
    present: (frame, options, write, synchronized = true) => use((arena, diff) => withFrame(runtime, arena, frame, native =>
      withAnsiPresenter(runtime, arena, options, write, presenter =>
        arena.result("argand_ansi_diff_present", diff, presenter, native, pointerSlot(arena, 0), boolSlot(arena, synchronized))))),
    get pending() {
      return use((arena, diff) => readTruth(arena, arena.call("argand_ansi_diff_pending", diff)));
    },
    get stats() {
      return use((arena, diff) => {
        const type = "ArgandAnsiDiffStats", out = arena.call("argand_ansi_diff_stats", diff);
        const big = (name: string) => unsignedNativeField(arena, out, type, name), small = (name: string) => nativeField(arena, out, type, name);
        return { frames: big("frames"), bytes: big("bytes"), cellsChanged: big("cells_changed"), lastBytes: small("last_bytes"),
          lastCellsChanged: small("last_cells_changed"), pictures: big("pictures"), pictureBytes: big("picture_bytes"),
          pictureWay: pictureWays[small("picture_way")] };
      });
    },
    invalidate: () => use((arena, diff) => { arena.call("argand_ansi_diff_invalidate", diff); }),
    setTolerance: levels => use((arena, diff) => {
      const near = arena.value("uint8_t");
      if (toU32(levels) > 255) throw runtime.failure(1);
      arena.setUnsigned(near, 1, BigInt(levels));
      arena.result("argand_ansi_diff_set_tolerance", diff, near);
    }),
    dropPictures: (options, write) => use((arena, diff) => withAnsiPresenter(runtime, arena, options, write, presenter =>
      arena.result("argand_ansi_diff_drop_pictures", diff, presenter))),
    close,
  });
}

function boundsSlot(arena: RawArena, bounds: Bounds): number {
  const out = arena.value("ArgandCellRect");
  writeNativeBounds(arena, out, bounds);
  return out;
}

function ownerSlot(arena: RawArena, owner: bigint): number {
  const out = arena.value("ArgandOwnerToken");
  arena.setUnsigned(out, arena.api.size("ArgandOwnerToken"), toU64(owner));
  return out;
}

function u32Slot(arena: RawArena, value: number): number {
  const out = arena.value("uint32_t");
  arena.setUnsigned(out, 4, BigInt(toU32(value)));
  return out;
}

function glyphColumns(runtime: Runtime, arena: RawArena, columns: number): number {
  if (columns !== 1 && columns !== 2) throw runtime.failure(1);
  const out = arena.value("uint8_t");
  arena.setUnsigned(out, 1, BigInt(columns));
  return out;
}

type UseOffscreen = <T>(call: (frame: number) => T) => T;

function requireGraph(runtime: Runtime): void {
  if (!runtime.raw.signature("argand_graph_layout_create")) throw runtime.failure(7);
}

function requireSpatial(runtime: Runtime): void {
  if (!runtime.raw.signature("argand_model_view_mount")) throw runtime.failure(7);
}

function graphInput(runtime: Runtime, arena: RawArena, graph: Graph): [number, number] {
  const { nodes, edges, layout, forceIterations, maxNodes, maxEdges, maxIterations } = graph;
  const nodeCount = toU32(nodes.length), edgeCount = toU32(edges.length);
  if (nodeCount > (toU32(maxNodes ?? 0) || 512) || edgeCount > (toU32(maxEdges ?? 0) || 4096)) throw runtime.failure(2);
  const dataType = "ArgandGraphData", layoutType = "ArgandGraphLayoutOptions";
  const data = arena.value(dataType), options = arena.value(layoutType);
  const nodeType = "ArgandGraphNode", edgeType = "ArgandGraphEdge";
  const nodeArray = valueArray(arena, nodeType, nodeCount), edgeArray = valueArray(arena, edgeType, edgeCount);
  const nodeSize = arena.api.size(nodeType), edgeSize = arena.api.size(edgeType);
  for (let index = 0; index < nodeCount; index++) {
    const { id, pinned, position } = nodes[index];
    const address = nodeArray + index * nodeSize;
    setNativeField(arena, address, nodeType, "id", toU64(id));
    setNativeField(arena, address, nodeType, "pinned", pinned ? 1 : 0);
    writeContinuousPoint(arena, address + arena.api.field(nodeType, "position").offset,
      { x: position?.x ?? 0, y: position?.y ?? 0 });
  }
  for (let index = 0; index < edgeCount; index++) {
    const { id, source, target, directed } = edges[index];
    const address = edgeArray + index * edgeSize;
    setNativeField(arena, address, edgeType, "id", toU64(id));
    setNativeField(arena, address, edgeType, "source", toU64(source));
    setNativeField(arena, address, edgeType, "target", toU64(target));
    setNativeField(arena, address, edgeType, "directed", directed ? 1 : 0);
  }
  setNativeField(arena, data, dataType, "nodes", nodeArray);
  setNativeField(arena, data, dataType, "node_count", nodeCount);
  setNativeField(arena, data, dataType, "edges", edgeArray);
  setNativeField(arena, data, dataType, "edge_count", edgeCount);
  setNativeField(arena, options, layoutType, "kind", toU32(graphLayout[layout ?? "layered"]));
  setNativeField(arena, options, layoutType, "force_iterations", toU32(forceIterations ?? 0));
  setNativeField(arena, options, layoutType, "max_nodes", toU32(maxNodes ?? 0));
  setNativeField(arena, options, layoutType, "max_edges", toU32(maxEdges ?? 0));
  setNativeField(arena, options, layoutType, "max_iterations", toU32(maxIterations ?? 0));
  return [data, options];
}

function graphViewOptions(runtime: Runtime, arena: RawArena, graph: Graph): number {
  const [data, layout] = graphInput(runtime, arena, graph);
  const type = "ArgandGraphViewOptions", address = arena.call("argand_graph_view_options_default");
  copyNativeValue(arena, "ArgandGraphData", address + arena.api.field(type, "data").offset, data);
  copyNativeValue(arena, "ArgandGraphLayoutOptions", address + arena.api.field(type, "layout").offset, layout);
  const { preferred, width, colors, labels, maxNodes, maxLabelBytes, maxLabelColumns } = graph;
  setNativeField(arena, address, type, "max_label_bytes", toU32(maxLabelBytes ?? 0));
  setNativeField(arena, address, type, "max_label_columns", toU32(maxLabelColumns ?? 0));
  if (preferred) {
    const size = { columns: toU32(preferred.columns ?? 0), rows: toU32(preferred.rows ?? 0) };
    if (size.columns || size.rows) writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, size);
  }
  if (width) writeWidthPolicy(arena, address + arena.api.field(type, "width").offset, width);
  if (colors) {
    for (const key of ["node", "pinned", "edge", "selected", "background"] as const) {
      const value = colors[key];
      if (value !== undefined) setNativeField(arena, address, type, key, packedColor(value));
    }
  }
  if (labels) {
    const count = toU32(labels.length), labelType = "ArgandGraphLabel";
    if (count > (toU32(maxNodes ?? 0) || 512)) throw runtime.failure(2);
    const start = valueArray(arena, labelType, count), size = arena.api.size(labelType);
    for (let index = 0; index < count; index++) {
      const { node, text } = labels[index], label = start + size * index;
      if (text.length > (toU32(maxLabelBytes ?? 0) || 256)) throw runtime.failure(2);
      setNativeField(arena, label, labelType, "node", toU64(node));
      copyNativeValue(arena, "ArgandByteView", label + arena.api.field(labelType, "text").offset, arena.byteView(text));
    }
    setNativeField(arena, address, type, "labels", start);
    setNativeField(arena, address, type, "label_count", count);
  }
  if (graph.edgeLooks) {
    const count = toU32(graph.edgeLooks.length), lookType = "ArgandGraphEdgeLook";
    if (count > graph.edges.length) throw runtime.failure(1);
    const start = valueArray(arena, lookType, count), size = arena.api.size(lookType);
    for (let index = 0; index < count; index++) {
      const { edge, color, weight, label, pulseUs, pulsePhase, pulseColor } = graph.edgeLooks[index], look = start + size * index;
      setNativeField(arena, look, lookType, "edge", toU64(edge));
      if (color !== undefined) setNativeField(arena, look, lookType, "color", packedColor(color));
      arena.setFloat64(look + arena.api.field(lookType, "weight").offset, weight ?? 0);
      if (label !== undefined) copyNativeValue(arena, "ArgandByteView", look + arena.api.field(lookType, "label").offset, arena.byteView(label));
      setNativeField(arena, look, lookType, "pulse_us", toU64(pulseUs ?? 0n));
      arena.setFloat64(look + arena.api.field(lookType, "pulse_phase").offset, pulsePhase ?? 0);
      if (pulseColor !== undefined) setNativeField(arena, look, lookType, "pulse_color", packedColor(pulseColor));
    }
    setNativeField(arena, address, type, "edge_looks", start);
    setNativeField(arena, address, type, "edge_look_count", count);
  }
  return pointerSlot(arena, address);
}

function copyGraphRows<Row>(arena: RawArena, layout: number, operation: string, type: string,
  read: (address: number, type: string) => Row): Row[] {
  const count = arena.value("size_t");
  const start = arena.pointer(arena.call(operation, layout, pointerSlot(arena, count)));
  const length = Number(arena.unsigned(count, arena.api.size("size_t"))), stride = arena.api.size(type);
  return Array.from({ length }, (_, index) => read(start + index * stride, type));
}

function graphSnapshot(runtime: Runtime, graph: Graph): GraphSnapshot {
  requireGraph(runtime);
  return runtime.raw.withArena(arena => {
    const [data, layout] = graphInput(runtime, arena, graph), out = arena.value("pointer");
    arena.result("argand_graph_layout_create", pointerSlot(arena, 0), data, layout, pointerSlot(arena, out));
    try {
      const nodes = copyGraphRows(arena, out, "argand_graph_layout_nodes", "ArgandGraphNode", (address, type) => ({
        id: unsignedNativeField(arena, address, type, "id"),
        pinned: nativeField(arena, address, type, "pinned") !== 0,
        position: readContinuousPoint(arena, address + arena.api.field(type, "position").offset),
      }));
      const edges = copyGraphRows(arena, out, "argand_graph_layout_edges", "ArgandGraphEdge", (address, type) => ({
        id: unsignedNativeField(arena, address, type, "id"),
        source: unsignedNativeField(arena, address, type, "source"),
        target: unsignedNativeField(arena, address, type, "target"),
        directed: nativeField(arena, address, type, "directed") !== 0,
      }));
      return { nodes, edges };
    } finally {
      arena.call("argand_graph_layout_destroy", out);
    }
  });
}

function graphHit(arena: RawArena, address: number): GraphHit {
  return { kind: graphHitKinds[nativeField(arena, address, "ArgandGraphHit", "kind")],
    id: unsignedNativeField(arena, address, "ArgandGraphHit", "id") };
}

function glyphStyleSlot(runtime: Runtime, arena: RawArena, mode: GlyphStyle): number {
  const native = glyphStyles.indexOf(mode);
  if (native < 0) throw runtime.failure(1);
  return enumSlot(arena, "ArgandGlyphStyle", native);
}

function canvasInk(arena: RawArena, ink: CanvasInk): number {
  const type = "ArgandCanvasInk", address = arena.value(type);
  setNativeField(arena, address, type, "color", packedColor(ink.color));
  setNativeField(arena, address, type, "owner", toU64(ink.owner ?? 0n));
  setNativeField(arena, address, type, "composite", arena.pointer(compositePointer(arena, ink.composite)));
  return address;
}

function canvasPixel(arena: RawArena, address: number): CanvasPixel {
  const type = "ArgandCanvasPixel";
  return { color: readRGBA(arena, address + arena.api.field(type, "color").offset),
    owner: unsignedNativeField(arena, address, type, "owner"),
    covered: nativeField(arena, address, type, "covered") !== 0,
    stamp: unsignedNativeField(arena, address, type, "stamp") };
}

function writeSampleOptions(runtime: Runtime, arena: RawArena, address: number, options: GlyphStyle | SampleOptions): void {
  const value = typeof options === "string" ? { mode: options } : options;
  const mode = glyphStyles.indexOf(value.mode);
  if (mode < 0) throw runtime.failure(1);
  setNativeField(arena, address, "ArgandSampleOptions", "mode", mode);
  setNativeField(arena, address, "ArgandSampleOptions", "average", averageCode(arena, value.average));
}

function canvasRender(runtime: Runtime, arena: RawArena, options: CanvasRenderOptions): number {
  const type = "ArgandCanvasRender", address = arena.value(type);
  writeSampleOptions(runtime, arena, address + arena.api.field(type, "sample").offset, options.sample);
  const coverage = options.coverage === undefined ? 0 : ["geometric", "contrast"].indexOf(options.coverage);
  if (coverage < 0) throw runtime.failure(1);
  setNativeField(arena, address, type, "coverage", coverage);
  return address;
}

function sampledCell(runtime: Runtime, arena: RawArena, output: number): SampledCell {
  const outputType = "ArgandSampledCell";
  return { glyph: runtime.decode(output + arena.api.field(outputType, "glyph").offset,
    nativeField(arena, output, outputType, "glyph_size")),
    style: readCellStyle(arena, output + arena.api.field(outputType, "style").offset),
    owner: unsignedNativeField(arena, output, outputType, "owner") };
}

const depthCompares = ["less", "lessEqual", "greater", "greaterEqual", "always"] as const;

function reduceCellSamples(runtime: Runtime, pixels: readonly CanvasPixel[],
  background: readonly Color[], mode: GlyphStyle | SampleOptions, cellRule?: CellRule): SampledCell {
  if (pixels.length !== 8 || background.length !== 8) throw runtime.failure(1);
  return runtime.raw.withArena(arena => {
    const type = "ArgandCellSamples", input = arena.value(type), output = arena.value("ArgandSampledCell");
    const pixelStart = input + arena.api.field(type, "pixels").offset;
    const backgroundStart = input + arena.api.field(type, "background").offset;
    const pixelType = "ArgandCanvasPixel", pixelSize = arena.api.size(pixelType), colorSize = arena.api.size("ArgandRgba");
    for (let index = 0; index < 8; index++) {
      const pixel = pixels[index], address = pixelStart + index * pixelSize;
      setNativeField(arena, address, pixelType, "color", packedColor(pixel.color));
      setNativeField(arena, address, pixelType, "owner", toU64(pixel.owner));
      setNativeField(arena, address, pixelType, "covered", pixel.covered ? 1 : 0);
      setNativeField(arena, address, pixelType, "stamp", toU64(pixel.stamp ?? 0n));
      arena.setUnsigned(backgroundStart + index * colorSize, colorSize, BigInt(packedColor(background[index])));
    }
    if (typeof mode === "string" && cellRule === undefined) {
      arena.result("argand_cell_sample", pointerSlot(arena, input), glyphStyleSlot(runtime, arena, mode), pointerSlot(arena, output));
    } else {
      const options = arena.value("ArgandSampleOptions");
      writeSampleOptions(runtime, arena, options, mode);
      if (cellRule === undefined) {
        arena.result("argand_cell_sample_with", pointerSlot(arena, input), options, pointerSlot(arena, output));
      } else {
        arena.result("argand_cell_sample_rule", pointerSlot(arena, input), options,
          enumSlot(arena, "ArgandCellRule", cellRuleCode(arena, cellRule)), pointerSlot(arena, output));
      }
    }
    return sampledCell(runtime, arena, output);
  });
}

function ownedCanvas(runtime: Runtime, handle: number): Canvas {
  const { use, close } = ownedNativeSource(runtime, handle, "argand_canvas_destroy");
  function drawPoints(operation: string, points: readonly Point[], ink: CanvasInk): void {
    use((arena, canvas) => {
      arena.result(operation, canvas, ...points.map(point => cellPointSlot(arena, point)), canvasInk(arena, ink));
    });
  }
  function drawRect(operation: string, bounds: Bounds, ink: CanvasInk): void {
    use((arena, canvas) => {
      const rect = arena.value("ArgandCellRect");
      writeNativeBounds(arena, rect, bounds);
      arena.result(operation, canvas, rect, canvasInk(arena, ink));
    });
  }
  return Object.freeze<Canvas>({
    get size() { return use((arena, canvas) => nativeSize(arena, arena.call("argand_canvas_size", canvas))); },
    clear: background => use((arena, canvas) => { arena.result("argand_canvas_clear", canvas, rgbaSlot(arena, background)); }),
    pixel: at => use((arena, canvas) => {
      const output = arena.value("ArgandCanvasPixel");
      arena.result("argand_canvas_pixel", canvas, cellPointSlot(arena, at), pointerSlot(arena, output));
      return canvasPixel(arena, output);
    }),
    point: (at, ink) => drawPoints("argand_canvas_point", [at], ink),
    line: (from, to, ink) => drawPoints("argand_canvas_line", [from, to], ink),
    triangle: (a, b, c, ink) => drawPoints("argand_canvas_triangle", [a, b, c], ink),
    fill: (bounds, ink) => drawRect("argand_canvas_fill", bounds, ink),
    border: (bounds, ink) => drawRect("argand_canvas_border", bounds, ink),
    render: mode => use((arena, canvas) => {
      const output = arena.value("pointer");
      if (typeof mode === "string") {
        arena.result("argand_canvas_render", canvas, glyphStyleSlot(runtime, arena, mode),
          pointerSlot(arena, 0), pointerSlot(arena, output));
      } else {
        arena.result("argand_canvas_render_with", canvas, canvasRender(runtime, arena, mode),
          pointerSlot(arena, 0), pointerSlot(arena, output));
      }
      return new OwnedOffscreenFrame(runtime, arena.pointer(output));
    }),
    lineWith: (from, to, ink, rule) => use((arena, canvas) => {
      arena.result("argand_canvas_line_with", canvas, cellPointSlot(arena, from), cellPointSlot(arena, to),
        canvasInk(arena, ink), enumSlot(arena, "ArgandLineRule", lineRuleCode(arena, rule)));
    }),
    depthClear: depth => use((arena, canvas) => { arena.result("argand_canvas_depth_clear", canvas, floatSlot(arena, depth)); }),
    depth: at => use((arena, canvas) => {
      const out = arena.value("double");
      arena.result("argand_canvas_depth", canvas, cellPointSlot(arena, at), pointerSlot(arena, out));
      return arena.float64(out);
    }),
    fragment: (fragment, rule) => use((arena, canvas) => {
      const type = "ArgandCanvasFragment", value = arena.value(type);
      writeCellPoint(arena, value + arena.api.field(type, "sample").offset, fragment.sample);
      arena.setFloat64(value + arena.api.field(type, "depth").offset, fragment.depth);
      copyNativeValue(arena, "ArgandCanvasInk", value + arena.api.field(type, "ink").offset, canvasInk(arena, fragment.ink));
      setNativeField(arena, value, type, "opacity", toU32(fragment.opacity ?? 0));
      const drawn = arena.value("_Bool");
      if (!rule) {
        arena.result("argand_canvas_fragment", canvas, pointerSlot(arena, 0), value, pointerSlot(arena, drawn));
        return arena.unsigned(drawn, arena.api.size("_Bool")) !== 0n;
      }
      const ruleType = "ArgandDepthRule", native = arena.value(ruleType);
      const compare = rule.compare === undefined ? 0 : depthCompares.indexOf(rule.compare);
      const mix = rule.mix === undefined ? 0 : mixRoundings.indexOf(rule.mix);
      if (compare < 0 || mix < 0) throw runtime.failure(1);
      setNativeField(arena, native, ruleType, "compare", compare);
      setNativeField(arena, native, ruleType, "mix", mix);
      setNativeField(arena, native, ruleType, "opacity_scale", toU32(rule.opacityScale ?? 0));
      setNativeField(arena, native, ruleType, "write_threshold", toU32(rule.writeThreshold ?? 0));
      const causes: CallbackFailure[] = [];
      const host: HookHost = { raw: runtime.raw, fail: (phase, cause) => causes.push({ phase, cause }),
        paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) };
      const blend = rule.blend;
      const callbacks = blend ? runtime.raw.callbacks({
        "ArgandDepthRule.blend": frame => guarded(host, "fragmentBlend", frame, () => {
          const local = frame.arena, at = local.pointer(frame.argument(0)), blendType = "ArgandFragmentBlend";
          const real = (name: string) => local.float64(at + local.api.field(blendType, name).offset);
          const color = blend.call(rule, { sample: nativeCellPoint(local, at + local.api.field(blendType, "sample").offset),
            backdrop: readRGBA(local, at + local.api.field(blendType, "backdrop").offset),
            source: readRGBA(local, at + local.api.field(blendType, "source").offset),
            depth: real("depth"), storedDepth: real("stored_depth"),
            opacity: nativeField(local, at, blendType, "opacity"),
            opacityScale: nativeField(local, at, blendType, "opacity_scale") });
          frame.writeOutput(1, rgbaSlot(local, color), local.api.size("ArgandRgba"));
        }),
      }) : undefined;
      try {
        if (callbacks) {
          setNativeField(arena, native, ruleType, "blend", callbacks.function("ArgandDepthRule.blend"));
          setNativeField(arena, native, ruleType, "user", callbacks.context);
        }
        arena.result("argand_canvas_fragment", canvas, pointerSlot(arena, native), value, pointerSlot(arena, drawn));
      } catch (cause) {
        if (causes.length) throw new CallError(cause instanceof NativeError ? cause : null, causes);
        throw cause;
      } finally {
        callbacks?.close();
      }
      return arena.unsigned(drawn, arena.api.size("_Bool")) !== 0n;
    }),
    cell: (at, options) => use((arena, canvas) => {
      const output = arena.value("ArgandSampledCell");
      arena.result("argand_canvas_cell", canvas, cellPointSlot(arena, at), canvasRender(runtime, arena, options),
        pointerSlot(arena, output));
      return sampledCell(runtime, arena, output);
    }),
    close,
  });
}

class OwnedOffscreenFrame implements OffscreenFrame {
  readonly #runtime: Runtime;
  #handle: number;
  #busy = false;

  constructor(runtime: Runtime, handle: number) {
    this.#runtime = runtime;
    this.#handle = handle;
    frameSources.set(this, {
      owner: this, runtime, publication: this,
      claim: () => ({ handle: this.#acquire(), release: () => { this.#busy = false; } }),
    });
  }

  #acquire(): number {
    if (!this.#handle) throw this.#runtime.failure(5);
    if (this.#busy) throw this.#runtime.failure(6);
    this.#busy = true;
    return this.#handle;
  }

  #use<T>(call: (frame: number) => T): T {
    const frame = this.#acquire();
    try {
      return call(frame);
    } finally {
      this.#busy = false;
    }
  }

  #call<T>(call: (arena: RawArena, pointer: number) => T): T {
    return this.#use(frame => this.#runtime.raw.withArena(arena => call(arena, pointerSlot(arena, frame))));
  }

  get size(): Size {
    return this.#call((arena, frame) => nativeSize(arena, arena.call("argand_frame_size", frame)));
  }

  mapColors(map: FrameColorMap): void {
    const causes: CallbackFailure[] = [];
    try {
      this.#use(frame => this.#runtime.raw.withArena(arena =>
        mapFrameColors(this.#runtime.raw, arena, frame, map, cause => causes.push({ phase: "frameColorMap", cause }))));
    } catch (cause) {
      if (causes.length) throw new CallError(cause instanceof NativeError ? cause : null, causes);
      throw cause;
    }
  }

  cell(at: Point): Cell {
    return this.#call((arena, frame) => {
      const type = "ArgandCellView";
      const out = arena.value(type);
      arena.result("argand_frame_cell", frame, cellPointSlot(arena, at), pointerSlot(arena, out));
      const owner = arena.api.field(type, "owner");
      return {
        owner: arena.unsigned(out + owner.offset, owner.size),
        glyph: readByteView(this.#runtime, arena, out + arena.api.field(type, "glyph").offset),
        lead: nativeCellPoint(arena, out + arena.api.field(type, "lead").offset),
        columns: nativeField(arena, out, type, "glyph_columns"),
        style: readCellStyle(arena, out + arena.api.field(type, "style").offset),
        link: readByteView(this.#runtime, arena, out + arena.api.field(type, "link").offset),
        letters: nativeField(arena, out, type, "letters"),
      };
    });
  }

  links(): readonly LinkRun[] {
    return this.#call(readLinks);
  }

  picture(at: Point): PicturePlace | undefined {
    return this.#call((arena, frame) => readPicture(this.#runtime.raw, arena, frame, at, code => this.#runtime.failure(code)));
  }

  copy(): OffscreenFrame {
    return this.#call((arena, frame) => copyFrame(arena, frame, handle => new OwnedOffscreenFrame(this.#runtime, handle)));
  }

  link(address: Utf8): void {
    this.#call((arena, frame) => arena.result("argand_frame_link", frame, arena.byteView(address)));
  }

  letters(letters: number): void {
    this.#call((arena, frame) => arena.result("argand_frame_letters", frame, u32Slot(arena, letters)));
  }

  background(at: Point): CellBackground {
    return this.#call((arena, frame) => {
      const type = "ArgandCellBackground";
      const out = arena.value(type);
      arena.result("argand_frame_background", frame, cellPointSlot(arena, at), pointerSlot(arena, out));
      const owner = arena.api.field(type, "owner");
      return { owner: arena.unsigned(out + owner.offset, owner.size),
        color: colorAt(this.#runtime.view(), out + arena.api.field(type, "color").offset) };
    });
  }

  resize(size: Size): void {
    this.#call((arena, frame) => {
      const bounds = arena.value("ArgandCellSize");
      writeNativeSize(arena, bounds, size);
      arena.result("argand_frame_resize", frame, bounds);
    });
  }

  setGlyph(at: Point, glyph: Utf8, columns: number, style: Style, owner = 0n): void {
    this.#call((arena, frame) => {
      const value = arena.value("ArgandCellStyle");
      writeCellStyle(arena, value, style);
      arena.result("argand_frame_set_glyph", frame, cellPointSlot(arena, at), arena.byteView(glyph),
        glyphColumns(this.#runtime, arena, columns), value, ownerSlot(arena, owner));
    });
  }

  clearGlyph(at: Point): void {
    this.#call((arena, frame) => arena.result("argand_frame_clear_glyph", frame, cellPointSlot(arena, at)));
  }

  surface(): Surface {
    return this.#call((arena, frame) => {
      const out = arena.value("ArgandSurfaceView");
      arena.result("argand_surface_root", frame, pointerSlot(arena, out));
      return new OwnedSurface(this.#runtime, this, call => this.#use(call), surfaceSnapshot(arena, out));
    });
  }

  close(): void {
    if (!this.#handle) return;
    this.#call((arena, frame) => {
      arena.call("argand_frame_destroy", frame);
      this.#handle = 0;
    });
  }
}

const surfaceType = "ArgandSurfaceView";

function surfaceMaskAddress(arena: RawArena, view: number): number {
  return view + arena.api.field(surfaceType, "mask").offset;
}

function surfaceSnapshot(arena: RawArena, view: number): Uint8Array {
  setNativeField(arena, view, surfaceType, "frame", 0);
  setNativeField(arena, view, surfaceType, "parent", 0);
  setNativeField(arena, surfaceMaskAddress(arena, view), "ArgandSurfaceMask", "alpha", 0);
  return arena.read(view, arena.api.size(surfaceType));
}

class OwnedSurface implements Surface {
  readonly #runtime: Runtime;
  readonly #owner: OffscreenFrame;
  readonly #useFrame: UseOffscreen;
  readonly #view: Uint8Array;
  readonly #alpha?: Uint8Array;
  readonly #parent?: OwnedSurface;
  protected readonly taps: readonly TapState[];

  constructor(runtime: Runtime, owner: OffscreenFrame, useFrame: UseOffscreen, view: Uint8Array,
    alpha?: Uint8Array, parent?: OwnedSurface, tap?: TapState) {
    this.#runtime = runtime;
    this.#owner = owner;
    this.#useFrame = useFrame;
    this.#view = view;
    this.#alpha = alpha;
    this.#parent = parent;
    this.taps = [...(parent?.taps ?? []), ...(tap ? [tap] : [])];
  }

  #call<T>(call: (arena: RawArena, surface: number, frame: number) => T): T {
    if (this.taps.some(tap => !tap.live)) throw this.#runtime.failure(5);
    try {
      return this.#callView(call);
    } catch (cause) {
      const causes = this.taps.flatMap(tap => tap.causes.splice(0));
      if (causes.length) throw new CallError(cause instanceof NativeError ? cause : null, causes);
      throw cause;
    }
  }

  shade(bounds: Bounds, shade: CellShade, now = 0n, motion: Motion = "full", owner = 0n): void {
    const runtime = this.#runtime;
    const causes: CallbackFailure[] = [];
    const made = cellShade({ raw: runtime.raw, fail: (phase, cause) => causes.push({ phase, cause }),
      paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) }, shade);
    try {
      this.#call((arena, view) => {
        const rect = arena.value("ArgandCellRect");
        writeNativeBounds(arena, rect, bounds);
        arena.result("argand_surface_shade", view, rect, timeSlot(arena, now),
          enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), pointerSlot(arena, made.function),
          pointerSlot(arena, made.context), ownerSlot(arena, owner));
      });
    } catch (cause) {
      if (causes.length) throw new CallError(cause instanceof NativeError ? cause : null, causes);
      throw cause;
    } finally {
      made.registration.close();
    }
  }

  withTap(tap: SurfaceTap): TappedSurface {
    if (this.taps.some(state => !state.live)) throw this.#runtime.failure(5);
    const runtime = this.#runtime;
    const keep = runtime.raw.openArena();
    const state: TapState = { live: true, causes: [] };
    try {
      const record = keep.value("ArgandSurfaceTap");
      const host: HookHost = { raw: runtime.raw, fail: (phase, cause) => state.causes.push({ phase, cause }),
        paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) };
      const registration = surfaceTapRecord(host, keep, record, tap);
      const view = runtime.raw.withArena(arena => {
        const copy = arena.value(surfaceType);
        arena.write(copy, this.#view);
        setNativeField(arena, copy, surfaceType, "tap", record);
        return arena.read(copy, arena.api.size(surfaceType));
      });
      const surface = new OwnedSurface(runtime, this.#owner, this.#useFrame, view, this.#alpha, this.#parent, state);
      return Object.assign(surface, { close() {
        if (!state.live) return;
        state.live = false;
        registration.close();
        keep.close();
      } });
    } catch (cause) {
      keep.close();
      throw cause;
    }
  }

  #callView<T>(call: (arena: RawArena, surface: number, frame: number) => T): T {
    return this.#useFrame(frame => this.#runtime.raw.withArena(arena => {
      const ancestry: OwnedSurface[] = [];
      for (let view: OwnedSurface | undefined = this; view; view = view.#parent) ancestry.push(view);
      const size = arena.api.size(surfaceType);
      const native = arena.allocate(size * ancestry.length);
      for (const [index, view] of ancestry.entries()) {
        const at = native + size * index;
        arena.write(at, view.#view);
        setNativeField(arena, at, surfaceType, "frame", frame);
        if (index + 1 < ancestry.length) setNativeField(arena, at, surfaceType, "parent", at + size);
        if (view.#alpha?.length) {
          const bytes = arena.allocate(view.#alpha.length);
          arena.write(bytes, view.#alpha);
          setNativeField(arena, surfaceMaskAddress(arena, at), "ArgandSurfaceMask", "alpha", bytes);
        }
      }
      return call(arena, pointerSlot(arena, native), frame);
    }));
  }

  child(placement: Bounds, mask?: SurfaceMask): Surface {
    return this.#call((arena, parent) => {
      const bounds = arena.value("ArgandCellRect");
      writeNativeBounds(arena, bounds, placement);
      const nativeMask = mask ? nativeSurfaceMask(arena, mask) : 0;
      const out = arena.value(surfaceType);
      arena.result("argand_surface_child", parent, bounds, pointerSlot(arena, nativeMask), pointerSlot(arena, out));
      let alpha: Uint8Array | undefined;
      if (nativeMask) {
        const type = "ArgandSurfaceMask";
        const count = nativeField(arena, nativeMask, type, "count");
        if (count) alpha = arena.read(arena.pointer(nativeMask + arena.api.field(type, "alpha").offset), count);
      }
      return new OwnedSurface(this.#runtime, this.#owner, this.#useFrame, surfaceSnapshot(arena, out), alpha, this);
    });
  }

  get clip(): Bounds {
    return this.#call((arena, view) => {
      const out = arena.value("ArgandCellRect");
      arena.result("argand_surface_clip", view, pointerSlot(arena, out));
      return nativeBounds(arena, out);
    });
  }

  coverage(at: Point): number {
    return this.#call((arena, view) => {
      const out = arena.value("double");
      arena.result("argand_surface_coverage", view, cellPointSlot(arena, at), pointerSlot(arena, out));
      return arena.float64(out);
    });
  }

  fill(bounds: Bounds, color: Color, owner = 0n): void {
    this.#call((arena, view) => {
      const rect = arena.value("ArgandCellRect");
      writeNativeBounds(arena, rect, bounds);
      const rgba = arena.value("ArgandRgba");
      arena.setUnsigned(rgba, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
      arena.result("argand_surface_fill", view, rect, rgba, ownerSlot(arena, owner));
    });
  }

  glyph(at: Point, glyph: Utf8, columns: number, style: Style, owner = 0n): void {
    this.#call((arena, view) => {
      const value = arena.value("ArgandCellStyle");
      writeCellStyle(arena, value, style);
      arena.result("argand_surface_glyph", view, cellPointSlot(arena, at), arena.byteView(glyph),
        glyphColumns(this.#runtime, arena, columns), value, ownerSlot(arena, owner));
    });
  }

  link(address: Utf8): void {
    this.#call((arena, view) => arena.result("argand_surface_link", view, arena.byteView(address)));
  }

  letters(letters: number): void {
    this.#call((arena, view) => arena.result("argand_surface_letters", view, u32Slot(arena, letters)));
  }

  picture(bounds: Bounds, picture: Picture, paint: PicturePaint = {}, owner = 0n): void {
    const failure = (code: number) => this.#runtime.failure(code);
    this.#call((arena, view) => arena.result("argand_surface_picture", view, boundsSlot(arena, bounds),
      pointerSlot(arena, pictureHandle(this.#runtime.raw, picture, failure)), picturePaint(arena, paint, failure), ownerSlot(arena, owner)));
  }

  fillGradient(bounds: Bounds, fill: GradientFill): void {
    this.#call((arena, view) => arena.result("argand_surface_fill_gradient", view, boundsSlot(arena, bounds), gradientFill(arena, fill)));
  }

  glass(bounds: Bounds, glass: Glass, owner = 0n): void {
    this.#call((arena, view) => arena.result("argand_surface_glass", view, boundsSlot(arena, bounds), glassPointer(arena, glass),
      ownerSlot(arena, owner)));
  }

  blendFill(bounds: Bounds, color: Color, composite?: CompositeOptions, owner = 0n): void {
    this.#call((arena, view) => arena.result("argand_surface_blend_fill", view, boundsSlot(arena, bounds), rgbaSlot(arena, color),
      compositePointer(arena, composite), ownerSlot(arena, owner)));
  }

  blendCells(bounds: Bounds, cells: readonly BlendedCell[], composite?: CompositeOptions, owner = 0n): void {
    if (cells.length !== bounds.size.columns * bounds.size.rows) {
      throw new RangeError(`${bounds.size.columns} by ${bounds.size.rows} cells are not ${cells.length}`);
    }
    this.#call((arena, view) => arena.result("argand_surface_blend_cells", view, boundsSlot(arena, bounds), blendedCells(arena, cells),
      compositePointer(arena, composite), ownerSlot(arena, owner)));
  }

  eraseGlyph(at: Point): void {
    this.#call((arena, view) => arena.result("argand_surface_erase_glyph", view, cellPointSlot(arena, at)));
  }

  paintText(at: Point, layout: TextLayout, options: TextPaintOptions): void {
    this.#call((arena, view) => {
      const position = cellPointSlot(arena, at);
      const settings = textPaintOptions(this.#runtime, arena, options);
      OwnedTextLayout.use(this.#runtime, layout, handle =>
        arena.result("argand_text_paint", view, position, pointerSlot(arena, handle), settings));
    });
  }

  paintStyledText(at: Point, layout: TextLayout, options: TextPaintOptions, styles: TextStyles): void {
    this.#call((arena, view) => drawStyledText(this.#runtime, arena, "argand_style_text_paint",
      view, at, layout, options, styles));
  }

  paintTextEffect(at: Point, layout: TextLayout, options: TextPaintOptions, effect: TextEffect): void {
    this.#call((arena, view) => drawTextEffect(this.#runtime, arena, "argand_text_effect_paint", view,
      at, layout, options, effect));
  }

  #layers(call: (batch: FrameArguments, view: number) => void): void {
    this.#call((arena, view, frame) => {
      const batch = new FrameArguments(this.#runtime, arena);
      try {
        batch.alreadyBorrowed(this.#owner, frame);
        call(batch, arena.pointer(view));
      } finally {
        batch.close();
      }
    });
  }

  compose(layers: readonly SurfaceLayer[]): void {
    this.#layers((batch, view) => {
      const arena = batch.arena;
      const type = "ArgandSurfaceLayer";
      batch.run("argand_surface_compose", view, type, layers, (out, layer) => {
        setNativeField(arena, out, type, "source", batch.frame(layer.source));
        writeNativeBounds(arena, out + arena.api.field(type, "region").offset, layer.region);
        writeCellPoint(arena, out + arena.api.field(type, "position").offset, layer.position);
        arena.setFloat64(out + arena.api.field(type, "opacity").offset, layer.opacity ?? 1);
        const mask = layer.mask;
        if (mask) setNativeField(arena, out, type, "mask", nativeSurfaceMask(arena, mask));
        if (layer.composite) setNativeField(arena, out, type, "composite", arena.pointer(compositePointer(arena, layer.composite)));
        writeSurfaceOwners(batch, out, type, layer.owners);
      });
    });
  }

  projectPanels(layers: readonly SurfacePanelLayer[]): void {
    this.#layers((batch, view) => {
      batch.run("argand_surface_project_panels", view, "ArgandPanelLayer", layers, (out, layer) => {
        writePanelLayer(batch, out, layer);
        writeSurfaceOwners(batch, out, "ArgandPanelLayer", layer.owners);
      });
    });
  }
}

class PublishedFrame implements Frame {
  constructor(
    private readonly runtime: Runtime,
    private readonly useTree: <T>(call: (tree: number) => T) => T,
  ) {}

  get size(): Size {
    return this.useTree(tree => this.runtime.withBuffer(8, out => {
      this.runtime.native.argand_wasm_tree_frame_size(tree, out);
      const data = this.runtime.view();
      return { columns: data.getUint32(out, true), rows: data.getUint32(out + 4, true) };
    }));
  }

  cell(at: Point): Cell {
    return this.useTree(tree => this.runtime.withBuffer(48, out => {
      this.runtime.check(this.runtime.native.argand_wasm_tree_frame_cell(tree, toI32(at.x), toI32(at.y), out));
      const data = this.runtime.view();
      return {
        owner: data.getBigUint64(out, true),
        glyph: this.runtime.decode(data.getUint32(out + 8, true), data.getUint32(out + 12, true)),
        lead: { x: data.getInt32(out + 16, true), y: data.getInt32(out + 20, true) },
        columns: data.getUint32(out + 24, true),
        style: { foreground: colorAt(data, out + 28), background: colorAt(data, out + 32) },
        link: this.runtime.decode(data.getUint32(out + 36, true), data.getUint32(out + 40, true)),
        letters: data.getUint32(out + 44, true),
      };
    }));
  }

  links(): readonly LinkRun[] {
    return this.useTree(tree => this.runtime.raw.withArena(arena =>
      readLinks(arena, arena.call("argand_tree_frame", pointerSlot(arena, tree)))));
  }

  picture(at: Point): PicturePlace | undefined {
    return this.useTree(tree => this.runtime.raw.withArena(arena => readPicture(this.runtime.raw, arena,
      arena.call("argand_tree_frame", pointerSlot(arena, tree)), at, code => this.runtime.failure(code))));
  }

  copy(): OffscreenFrame {
    return this.useTree(tree => this.runtime.raw.withArena(arena => copyFrame(arena,
      arena.call("argand_tree_frame", pointerSlot(arena, tree)), handle => new OwnedOffscreenFrame(this.runtime, handle))));
  }
}

class OwnedTree implements Tree {
  #handle: number;
  #busy = false;
  #publication: object = {};
  readonly #nodes = new WeakSet<Node>();
  readonly #editorViews = new Map<Node, EditorResource[]>();
  readonly #editorResources = new Map<EditorResource, number>();
  readonly #receivers = new Map<bigint, { owner: Node; handler: RawCallbacks }>();
  /** Host callbacks a node's native records borrow, by node and by the option that holds them. */
  readonly #nodeCallbacks = new Map<string, { node: Node; slots: Map<string, Registration> }>();
  #failures: CallbackFailure[] = [];

  constructor(private readonly runtime: Runtime, handle: number) {
    this.#handle = handle;
  }

  #acquireTree(): number {
    if (this.#busy) throw this.runtime.failure(6);
    if (this.#handle === 0) throw this.runtime.failure(5);
    this.#busy = true;
    try {
      for (const resource of this.#editorResources.keys()) resource.borrow(this);
      return this.#handle;
    } catch (cause) {
      this.#releaseTree();
      throw cause;
    }
  }

  #releaseTree(): void {
    for (const resource of this.#editorResources.keys()) resource.release(this);
    this.#busy = false;
  }

  #withTree<T>(call: (tree: number) => T, reconcileViews = false): T {
    const tree = this.#acquireTree();
    try {
      return call(tree);
    } finally {
      try {
        if (reconcileViews) this.#pruneNodeResources(tree);
      } finally {
        this.#releaseTree();
      }
    }
  }

  #claimFrame(publication: object, destination?: OwnedTree): FrameLease {
    const sameTree = destination === this;
    const tree = sameTree ? this.#handle : this.#acquireTree();
    if (this.#publication !== publication) {
      if (!sameTree) this.#releaseTree();
      throw this.runtime.failure(5);
    }
    return sameTree ? { handle: tree, published: true } :
      { handle: tree, published: true, release: () => this.#releaseTree() };
  }

  #validated(node: Node): Node {
    if (!this.#nodes.has(node)) throw this.runtime.failure(1);
    return node;
  }

  sameNode(left: Node | undefined, right: Node | undefined): boolean {
    return left !== undefined && right !== undefined &&
      this.#nodes.has(left) && this.#nodes.has(right) &&
      left.slot === right.slot && left.generation === right.generation;
  }

  #node(data: DataView, address: number): Node | undefined {
    const generation = data.getUint32(address + 4, true);
    if (generation === 0) return undefined;
    const node = Object.freeze({ slot: data.getUint32(address, true), generation });
    this.#nodes.add(node);
    return node;
  }

  #nodeFromNative(arena: RawArena, address: number): Node {
    const node = Object.freeze({ slot: nativeField(arena, address, "ArgandNodeId", "slot"),
      generation: nativeField(arena, address, "ArgandNodeId", "generation") });
    this.#nodes.add(node);
    return node;
  }

  #writeNativeNode(arena: RawArena, address: number, tree: number, node: Node): void {
    const treeField = arena.api.field("ArgandNodeId", "tree");
    arena.setPointer(address + treeField.offset, tree);
    setNativeField(arena, address, "ArgandNodeId", "slot", node.slot);
    setNativeField(arena, address, "ArgandNodeId", "generation", node.generation);
  }

  #retainEditorResource(resource: EditorResource): number {
    const handle = resource.retainView(this);
    this.#editorResources.set(resource, (this.#editorResources.get(resource) ?? 0) + 1);
    return handle;
  }

  #dropEditorResource(resource: EditorResource): void {
    const count = (this.#editorResources.get(resource) ?? 0) - 1;
    if (count === 0) {
      this.#editorResources.delete(resource);
      resource.release(this);
    } else {
      this.#editorResources.set(resource, count);
    }
    resource.dropView();
  }

  #dropEditorView(node: Node, resources: EditorResource[]): void {
    this.#editorViews.delete(node);
    for (const resource of resources) this.#dropEditorResource(resource);
  }

  #dropReceiver(id: bigint): void {
    const receiver = this.#receivers.get(id);
    if (receiver) {
      receiver.handler.close();
      this.#receivers.delete(id);
    }
  }

  #pruneNodeResources(tree: number): void {
    if (this.#editorViews.size === 0 && this.#receivers.size === 0 && this.#nodeCallbacks.size === 0) return;
    this.runtime.raw.withArena(arena => {
      const handle = pointerSlot(arena, tree);
      const id = arena.value("ArgandNodeId");
      const out = pointerSlot(arena, arena.value("ArgandNodeGeometry"));
      const resultSize = arena.api.size("ArgandResult");
      const stale = (node: Node) => {
        this.#writeNativeNode(arena, id, tree, node);
        const result = arena.call("argand_tree_geometry", handle, id, out);
        return arena.unsigned(result, resultSize) === 5n;
      };
      for (const [node, resources] of this.#editorViews) {
        if (stale(node)) this.#dropEditorView(node, resources);
      }
      for (const [registration, receiver] of this.#receivers) {
        if (stale(receiver.owner)) this.#dropReceiver(registration);
      }
      for (const [key, entry] of this.#nodeCallbacks) {
        if (!stale(entry.node)) continue;
        this.#nodeCallbacks.delete(key);
        for (const registration of entry.slots.values()) registration.close();
      }
    });
  }

  /** @internal Callbacks for native records that run during this tree's calls. */
  get hookHost(): HookHost {
    return { raw: this.runtime.raw, fail: (phase, cause) => this.callbackFailure(phase, cause),
      paint: (context, borrow) => paintView(this.runtime, this, context, borrow),
      isolate: call => this.runtime.withoutComponentContext(call) };
  }

  /** Keep a node's registration after its native call succeeded, closing the one it replaces. */
  #retainCallbacks(node: Node, slot: string, registration: Registration | undefined): void {
    const key = `${node.slot}:${node.generation}`;
    let entry = this.#nodeCallbacks.get(key);
    entry?.slots.get(slot)?.close();
    entry?.slots.delete(slot);
    if (!registration) return;
    if (!entry) this.#nodeCallbacks.set(key, entry = { node, slots: new Map() });
    entry.slots.set(slot, registration);
  }

  /** Build callback-bearing records, run the native call, and keep or release the callbacks. */
  #withCallbacks<T>(slot: string, build: (arena: RawArena, keep: (registration: Registration) => void) => T,
    call: (scope: RawTree, value: T) => Node): Node {
    return this.withNative(scope => {
      const made: Registration[] = [];
      try {
        const value = build(scope.arena, registration => made.push(registration));
        const node = call(scope, value);
        this.#retainCallbacks(node, slot, made.length ? new Registration(undefined, undefined, made) : undefined);
        return node;
      } catch (cause) {
        for (const registration of made) registration.close();
        throw cause;
      }
    });
  }

  #postProcess?: RawCallbacks;

  setPostProcess(process?: (frame: LentFrame, now: bigint, motion: Motion) => void): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const callbacks = process ? postProcessCallbacks(this.hookHost, process) : undefined;
      try {
        const fn = arena.value("pointer"), user = arena.value("pointer");
        if (callbacks) {
          arena.setPointer(fn, callbacks.function("ArgandFramePostProcess"));
          arena.setPointer(user, callbacks.context);
        }
        arena.result("argand_tree_set_post_process", scope.handle(), fn, user);
      } catch (cause) {
        callbacks?.close();
        throw cause;
      }
      this.#postProcess?.close();
      this.#postProcess = callbacks;
    });
  }

  setPaintHook(node: Node, hook?: PaintHook): void {
    this.#withCallbacks("paintHook", (arena, keep) => {
      if (!hook) return 0;
      const record = arena.value("ArgandPaintHook");
      keep(paintHookRecord(this.hookHost, arena, record, hook));
      return record;
    }, (scope, record) => {
      scope.arena.result("argand_tree_set_paint_hook", scope.handle(), scope.node(node), pointerSlot(scope.arena, record));
      return node;
    });
  }

  setMaterial(node: Node, material?: Material): void {
    if (!material) {
      this.setPaintHook(node, undefined);
      return;
    }
    const runtime = this.runtime;
    this.#withCallbacks("paintHook", (arena, keep) => {
      // The hook reads and writes this record, and borrows its paints, composites and effect lists, while the
      // node paints: they live in storage the node keeps.
      const lasting = runtime.raw.openArena();
      try {
        const type = "ArgandMaterialHook", record = lasting.value(type);
        const at = (name: string) => record + lasting.api.field(type, name).offset;
        if (material.ink) setNativeField(lasting, record, type, "ink", paintSourceAddress(runtime, lasting, material.ink));
        if (material.fill) setNativeField(lasting, record, type, "fill", paintSourceAddress(runtime, lasting, material.fill));
        if (material.origin) writeCellPoint(lasting, at("origin"), material.origin);
        setNativeField(lasting, record, type, "centers", material.centers ? 1 : 0);
        for (const [key, name] of [["index", "index"], ["inkOpacity", "ink_opacity"], ["fillOpacity", "fill_opacity"],
          ["indexStep", "index_step"], ["fillIndexStep", "fill_index_step"]] as const) {
          lasting.setFloat64(at(name), material[key] ?? 0);
        }
        setNativeField(lasting, record, type, "repaint_us", toU64(material.repaintUs ?? 0n));
        if (material.inkComposite) setNativeField(lasting, record, type, "ink_composite",
          lasting.pointer(compositePointer(lasting, material.inkComposite)));
        if (material.fillComposite) setNativeField(lasting, record, type, "fill_composite",
          lasting.pointer(compositePointer(lasting, material.fillComposite)));
        setNativeField(lasting, record, type, "ink_effects", effectsArray(lasting, material.inkEffects));
        setNativeField(lasting, record, type, "ink_effect_count", material.inkEffects?.length ?? 0);
        setNativeField(lasting, record, type, "fill_effects", effectsArray(lasting, material.fillEffects));
        setNativeField(lasting, record, type, "fill_effect_count", material.fillEffects?.length ?? 0);
        const hook = arena.value("ArgandPaintHook");
        copyNativeValue(arena, "ArgandPaintHook", hook, arena.call("argand_material_hook", pointerSlot(arena, record)));
        keep(new Registration(undefined, undefined, [], lasting));
        return hook;
      } catch (cause) {
        lasting.close();
        throw cause;
      }
    }, (scope, hook) => {
      scope.arena.result("argand_tree_set_paint_hook", scope.handle(), scope.node(node), pointerSlot(scope.arena, hook));
      return node;
    });
  }

  #backdropRecord(backdrop: BackdropOptions, keep: (registration: Registration) => void): number {
    requireSpatial(this.runtime);
    const runtime = this.runtime, lasting = runtime.raw.openArena();
    try {
      // The node borrows the layers, their arrays and the flight plan until it is removed or set again.
      const record = writeBackdropOptions(lasting, backdrop, code => runtime.failure(code));
      keep(new Registration(undefined, undefined, [], lasting));
      return record;
    } catch (cause) {
      lasting.close();
      throw cause;
    }
  }

  mountBackdrop(backdrop: BackdropOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_backdrop_mount", "options", options, (arena, keep) =>
      [pointerSlot(arena, this.#backdropRecord(backdrop, keep))]);
  }

  setBackdrop(node: Node, backdrop: BackdropOptions): void {
    this.#setWithCallbacks("argand_backdrop_set", "options", node, (arena, keep) =>
      [pointerSlot(arena, this.#backdropRecord(backdrop, keep))]);
  }

  eventNode(arena: RawArena, node: Node): number {
    const out = arena.value("ArgandNodeId");
    this.#writeNativeNode(arena, out, this.#handle, this.#validated(node));
    return out;
  }

  callbackFailure(phase: CallbackFailure["phase"], cause: unknown): void {
    this.#failures.push({ phase, cause });
  }

  #finish(status: number): void {
    const failures = this.#failures;
    this.#failures = [];
    if (failures.length) throw new CallError(status ? this.runtime.failure(status) : null, failures);
    this.runtime.check(status);
  }

  #mount(options: MountOptions, call: (tree: number, slot: number, generation: number, out: number) => number): Node {
    return this.#withTree(tree => this.runtime.withBuffer(8, out => {
      const parent = options.parent;
      const id = parent ? this.#validated(parent) : { slot: 0, generation: 0 };
      this.#finish(call(tree, id.slot, id.generation, out));
      const node = this.#node(this.runtime.view(), out);
      if (!node) throw this.runtime.failure(5);
      return node;
    }));
  }

  mountBox(kind: BoxKind, options: MountOptions = {}, gap = 0): Node {
    return this.#mount(options, (tree, slot, generation, out) =>
      this.runtime.native.argand_wasm_tree_mount_box(tree, slot, generation, mountFlags(options),
        toU32(boxKind[kind]), toU32(gap), out));
  }

  mountBoxLayout(layout: BoxLayout, options: MountOptions = {}): Node {
    return this.#mountStock("argand_box_layout_mount", options, arena =>
      [pointerSlot(arena, boxLayout(this.runtime, arena, layout))]);
  }

  setBoxLayout(node: Node, layout: BoxLayout): void {
    this.withNative(scope => {
      const arena = scope.arena;
      arena.result("argand_box_layout_set", scope.handle(), scope.node(node),
        pointerSlot(arena, boxLayout(this.runtime, arena, layout)));
    });
  }

  mountRule(rule: RuleOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_rule_mount", options, arena => [ruleOptions(arena, rule)]);
  }

  setRule(node: Node, rule: RuleOptions): void {
    this.withNative(scope => {
      const arena = scope.arena;
      arena.result("argand_rule_set", scope.handle(), scope.node(node), ruleOptions(arena, rule));
    });
  }

  mountLabel(value: Utf8, options: MountOptions = {}, style: Style = defaultStyle, link: Utf8 = "", letters = 0, keys = false): Node {
    if (link.length || letters || keys) {
      return this.#mountStock("argand_label_mount", options, arena => [labelOptions(arena, value, style, link, letters, keys)]);
    }
    return this.#mount(options, (tree, slot, generation, out) => this.runtime.withBytes(value, (address, count) =>
      this.runtime.native.argand_wasm_tree_mount_label(tree, slot, generation, mountFlags(options), address, count,
        packedColor(style.foreground), packedColor(style.background), out)));
  }

  #mountStockResult(scope: RawTree, name: string, options: MountOptions, values: (arena: RawArena) => number[]): number {
    const arena = scope.arena;
    const flags = mountFlags(options);
    const type = "ArgandMountOptions";
    const nativeOptions = arena.value(type);
    setNativeField(arena, nativeOptions, type, "enabled", flags & 1);
    setNativeField(arena, nativeOptions, type, "focusable", (flags >> 1) & 1);
    setNativeField(arena, nativeOptions, type, "hit_testable", (flags >> 2) & 1);
    const out = arena.value("ArgandNodeId");
    arena.result(name, scope.handle(), scope.node(options.parent), nativeOptions, ...values(arena), pointerSlot(arena, out));
    return out;
  }

  #mountStock(name: string, options: MountOptions, values: (arena: RawArena) => number[]): Node {
    return this.withNative(scope => scope.adopt(this.#mountStockResult(scope, name, options, values)));
  }

  mountButton(label: Utf8, options: MountOptions = {}, style?: ControlStyle): Node {
    return this.#mountStock("argand_button_mount", options, arena => [arena.byteView(label), controlStyle(arena, style)]);
  }

  configureButton(node: Node, label: Utf8, style?: ControlStyle): void {
    this.#configureControl("argand_button_configure", node, label, style);
  }

  configureItem(node: Node, label: Utf8, style?: ControlStyle): void {
    this.#configureControl("argand_item_configure", node, label, style);
  }

  configureCheckbox(node: Node, label: Utf8, style?: ControlStyle): void {
    this.#configureControl("argand_checkbox_configure", node, label, style);
  }

  #configureControl(name: string, node: Node, label: Utf8, style?: ControlStyle): void {
    this.withNative(scope => scope.arena.result(name, scope.handle(), scope.node(node),
      scope.arena.byteView(label), controlStyle(scope.arena, style)));
  }

  buttonPressed(node: Node): boolean {
    return this.#controlFlag("argand_button_pressed", node);
  }

  mountItem(label: Utf8, selected: boolean, options: MountOptions = {}, style?: ControlStyle): Node {
    return this.#mountStock("argand_item_mount", options, arena =>
      [arena.byteView(label), controlStyle(arena, style), boolSlot(arena, selected)]);
  }

  item(node: Node): boolean {
    return this.#controlFlag("argand_item_get", node);
  }

  setItem(node: Node, selected: boolean): void {
    this.#setControlFlag("argand_item_set", node, selected);
  }

  mountCheckbox(label: Utf8, checked: boolean, options: MountOptions = {}, style?: ControlStyle): Node {
    return this.#mountStock("argand_checkbox_mount", options, arena =>
      [arena.byteView(label), controlStyle(arena, style), boolSlot(arena, checked)]);
  }

  checkbox(node: Node): boolean {
    return this.#controlFlag("argand_checkbox_get", node);
  }

  setCheckbox(node: Node, checked: boolean): void {
    this.#setControlFlag("argand_checkbox_set", node, checked);
  }

  #controlFlag(getter: string, node: Node): boolean {
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("_Bool");
      arena.result(getter, scope.handle(), scope.node(node), pointerSlot(arena, out));
      return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
    });
  }

  #setControlFlag(setter: string, node: Node, value: boolean): void {
    this.withNative(scope => scope.arena.result(setter, scope.handle(), scope.node(node), boolSlot(scope.arena, value)));
  }

  mountMenu(menu: MenuOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_menu_mount", options, arena => [menuOptions(arena, menu)]);
  }

  configureMenu(node: Node, menu: MenuOptions): void {
    this.withNative(scope => scope.arena.result("argand_menu_configure",
      scope.handle(), scope.node(node), menuOptions(scope.arena, menu)));
  }

  openMenuAt(node: Node, x: number, y: number): void {
    this.withNative(scope => {
      const point = scope.arena.value("ArgandCellPoint");
      setNativeField(scope.arena, point, "ArgandCellPoint", "x", x | 0);
      setNativeField(scope.arena, point, "ArgandCellPoint", "y", y | 0);
      scope.arena.result("argand_menu_open_at", scope.handle(), scope.node(node), point);
    });
  }

  closeMenu(node: Node): void {
    this.withNative(scope => scope.arena.result("argand_menu_close", scope.handle(), scope.node(node)));
  }

  menu(node: Node): MenuState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandMenuState";
      const out = arena.value(type);
      arena.result("argand_menu_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const highlighted = nativeField(arena, out, type, "highlighted");
      return { open: nativeField(arena, out, type, "open"), highlighted: highlighted === choiceNone ? undefined : highlighted,
        active: nativeField(arena, out, type, "active") !== 0 };
    });
  }

  mountPaletteCommand(palette: PaletteCommandOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_palette_command_mount", options, arena => [paletteCommandOptions(arena, palette)]);
  }

  configurePaletteCommand(node: Node, palette: PaletteCommandOptions): void {
    this.withNative(scope => scope.arena.result("argand_palette_command_configure",
      scope.handle(), scope.node(node), paletteCommandOptions(scope.arena, palette)));
  }

  setPaletteQuery(node: Node, query: Utf8): void {
    this.withNative(scope => scope.arena.result("argand_palette_command_set_query",
      scope.handle(), scope.node(node), scope.arena.byteView(query)));
  }

  paletteQuery(node: Node): string {
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("ArgandByteView");
      arena.result("argand_palette_command_query", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return readByteView(this.runtime, arena, out);
    });
  }

  paletteCommand(node: Node): PaletteCommandState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandPaletteCommandState";
      const out = arena.value(type);
      arena.result("argand_palette_command_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const highlighted = nativeField(arena, out, type, "highlighted");
      return { commands: nativeField(arena, out, type, "commands"), matches: nativeField(arena, out, type, "matches"),
        highlighted: highlighted === choiceNone ? undefined : highlighted };
    });
  }

  paletteMatches(node: Node): number[] {
    const matches = this.paletteCommand(node).matches;
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("size_t"), at = arena.value("size_t");
      const found: number[] = [];
      for (let rank = 0; rank < matches; rank++) {
        arena.setUnsigned(at, arena.api.size("size_t"), BigInt(rank));
        arena.result("argand_palette_command_match", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
        found.push(Number(arena.unsigned(out, arena.api.size("size_t"))));
      }
      return found;
    });
  }

  mountTabs(tabs: TabsOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_tabs_mount", options, arena => [tabsOptions(arena, tabs)]);
  }

  configureTabs(node: Node, tabs: TabsOptions): void {
    this.withNative(scope => scope.arena.result("argand_tabs_configure",
      scope.handle(), scope.node(node), tabsOptions(scope.arena, tabs)));
  }

  selectTab(node: Node, index: number): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const at = arena.value("size_t");
      arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
      arena.result("argand_tabs_select", scope.handle(), scope.node(node), at);
    });
  }

  tabs(node: Node): TabsState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandTabsState";
      const out = arena.value(type);
      arena.result("argand_tabs_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const highlighted = nativeField(arena, out, type, "highlighted");
      return { selected: nativeField(arena, out, type, "selected"), hidden: nativeField(arena, out, type, "hidden"),
        highlighted: highlighted === choiceNone ? undefined : highlighted, open: nativeField(arena, out, type, "open") !== 0 };
    });
  }

  mountToasts(toasts: ToastsOptions = {}, options: MountOptions = {}): Node {
    return this.#mountStock("argand_toasts_mount", options, arena => [toastsOptions(arena, toasts)]);
  }

  configureToasts(node: Node, toasts: ToastsOptions = {}): void {
    this.withNative(scope => scope.arena.result("argand_toasts_configure",
      scope.handle(), scope.node(node), toastsOptions(scope.arena, toasts)));
  }

  postToast(node: Node, card: NotificationOptions, lasts = 0n): Node {
    return this.withNative(scope => {
      const arena = scope.arena;
      const time = arena.value("ArgandTimeUs");
      arena.setUnsigned(time, 8, toU64(lasts));
      const out = arena.value("ArgandNodeId");
      arena.result("argand_toasts_post", scope.handle(), scope.node(node), notificationOptions(this.runtime, arena, card),
        time, pointerSlot(arena, out));
      return scope.adopt(out);
    });
  }

  toasts(node: Node): ToastsState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandToastsState";
      const out = arena.value(type);
      arena.result("argand_toasts_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { shown: nativeField(arena, out, type, "shown"), waiting: nativeField(arena, out, type, "waiting") };
    });
  }

  mountPages(pages: PagesOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_pages_mount", options, arena => [pagesOptions(arena, pages)]);
  }

  configurePages(node: Node, pages: PagesOptions): void {
    this.withNative(scope => scope.arena.result("argand_pages_configure",
      scope.handle(), scope.node(node), pagesOptions(scope.arena, pages)));
  }

  setPage(node: Node, page: number): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const at = arena.value("size_t");
      arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(page)));
      arena.result("argand_pages_set", scope.handle(), scope.node(node), at);
    });
  }

  pages(node: Node): PagesState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandPagesState";
      const out = arena.value(type);
      arena.result("argand_pages_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { current: nativeField(arena, out, type, "current"), count: nativeField(arena, out, type, "count") };
    });
  }

  mountBreadcrumb(breadcrumb: BreadcrumbOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_breadcrumb_mount", options, arena => [breadcrumbOptions(arena, breadcrumb)]);
  }

  configureBreadcrumb(node: Node, breadcrumb: BreadcrumbOptions): void {
    this.withNative(scope => scope.arena.result("argand_breadcrumb_configure",
      scope.handle(), scope.node(node), breadcrumbOptions(scope.arena, breadcrumb)));
  }

  breadcrumb(node: Node): BreadcrumbState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandBreadcrumbState";
      const out = arena.value(type);
      arena.result("argand_breadcrumb_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const highlighted = nativeField(arena, out, type, "highlighted");
      return { current: nativeField(arena, out, type, "current"), hiddenFrom: nativeField(arena, out, type, "hidden_from"),
        hiddenTo: nativeField(arena, out, type, "hidden_to"), highlighted: highlighted === choiceNone ? undefined : highlighted,
        open: nativeField(arena, out, type, "open") !== 0 };
    });
  }

  mountAccordion(accordion: AccordionOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_accordion_mount", options, arena => [accordionOptions(arena, accordion)]);
  }

  configureAccordion(node: Node, accordion: AccordionOptions): void {
    this.withNative(scope => scope.arena.result("argand_accordion_configure",
      scope.handle(), scope.node(node), accordionOptions(scope.arena, accordion)));
  }

  setSection(node: Node, index: number, open: boolean): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const at = arena.value("size_t");
      arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
      arena.result("argand_accordion_set", scope.handle(), scope.node(node), at, boolSlot(arena, open));
    });
  }

  sectionOpen(node: Node, index: number): boolean {
    return this.withNative(scope => {
      const arena = scope.arena;
      const at = arena.value("size_t"), out = arena.value("_Bool");
      arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
      arena.result("argand_accordion_is_open", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
      return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
    });
  }

  accordion(node: Node): AccordionState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandAccordionState";
      const out = arena.value(type);
      arena.result("argand_accordion_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { current: nativeField(arena, out, type, "current"), opened: nativeField(arena, out, type, "opened") };
    });
  }

  mountSlider(slider: SliderOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_slider_mount", options, arena => [sliderOptions(arena, slider)]);
  }

  configureSlider(node: Node, slider: SliderOptions): void {
    this.withNative(scope => scope.arena.result("argand_slider_configure",
      scope.handle(), scope.node(node), sliderOptions(scope.arena, slider)));
  }

  setSlider(node: Node, value: number, high: number = value): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const low = arena.value("double"), top = arena.value("double");
      arena.setFloat64(low, value);
      arena.setFloat64(top, high);
      arena.result("argand_slider_set", scope.handle(), scope.node(node), low, top);
    });
  }

  slider(node: Node): SliderState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandSliderState";
      const out = arena.value(type);
      arena.result("argand_slider_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { value: arena.float64(out + arena.api.field(type, "value").offset),
        high: arena.float64(out + arena.api.field(type, "high").offset), thumb: nativeField(arena, out, type, "thumb"),
        held: nativeField(arena, out, type, "dragged"), typing: nativeField(arena, out, type, "typing") !== 0 };
    });
  }

  mountSplit(split: SplitOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_split_mount", options, arena => [splitOptions(arena, split)]);
  }

  configureSplit(node: Node, split: SplitOptions): void {
    this.withNative(scope => scope.arena.result("argand_split_configure",
      scope.handle(), scope.node(node), splitOptions(scope.arena, split)));
  }

  setSplit(node: Node, shares: readonly number[]): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const list = shares.length ? arena.allocate(shares.length * 8) : 0;
      shares.forEach((share, index) => arena.setFloat64(list + index * 8, share));
      arena.result("argand_split_set", scope.handle(), scope.node(node), pointerSlot(arena, list), sizeSlot(arena, shares.length));
    });
  }

  split(node: Node): SplitState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandSplitState";
      const out = arena.value(type);
      arena.result("argand_split_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const held = nativeField(arena, out, type, "dragged");
      return { parts: nativeField(arena, out, type, "parts"), edge: nativeField(arena, out, type, "edge"),
        held: held === choiceNone ? undefined : held };
    });
  }

  mountTooltips(tooltips: TooltipOptions = {}, options: MountOptions = {}): Node {
    return this.#mountStock("argand_tooltips_mount", { hitTestable: true, ...options, focusable: false },
      arena => [tooltipOptions(arena, tooltips)]);
  }

  configureTooltips(node: Node, tooltips: TooltipOptions): void {
    this.withNative(scope => scope.arena.result("argand_tooltips_configure",
      scope.handle(), scope.node(node), tooltipOptions(scope.arena, tooltips)));
  }

  setTooltip(host: Node, node: Node, text: Utf8): void {
    this.withNative(scope => scope.arena.result("argand_tooltip_set",
      scope.handle(), scope.node(host), scope.node(node), scope.arena.byteView(text)));
  }

  tooltips(node: Node): TooltipState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandTooltipState";
      const out = arena.value(type);
      arena.result("argand_tooltips_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { showing: this.#intentSource(arena, out + arena.api.field(type, "showing").offset),
        waiting: this.#intentSource(arena, out + arena.api.field(type, "waiting").offset),
        tips: nativeField(arena, out, type, "tips") };
    });
  }

  splitSizes(node: Node): number[] {
    return this.withNative(scope => {
      const arena = scope.arena, sizeT = arena.api.size("size_t");
      const count = arena.value("size_t");
      arena.result("argand_split_sizes", scope.handle(), scope.node(node), pointerSlot(arena, 0), sizeSlot(arena, 0), pointerSlot(arena, count));
      const parts = Number(arena.unsigned(count, sizeT));
      if (parts === 0) return [];
      const list = arena.allocate(parts * 4);
      arena.result("argand_split_sizes", scope.handle(), scope.node(node), pointerSlot(arena, list), sizeSlot(arena, parts), pointerSlot(arena, count));
      return Array.from({ length: parts }, (_, index) => Number(arena.unsigned(list + index * 4, 4)));
    });
  }

  mountChoice(choice: ChoiceOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_choice_mount", options, arena => [choiceOptions(arena, choice)]);
  }

  configureChoice(node: Node, choice: ChoiceOptions): void {
    this.withNative(scope => scope.arena.result("argand_choice_configure",
      scope.handle(), scope.node(node), choiceOptions(scope.arena, choice)));
  }

  choice(node: Node): ChoiceState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandChoiceState";
      const out = arena.value(type);
      arena.result("argand_choice_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const index = nativeField(arena, out, type, "selected");
      return { selected: index === choiceNone ? undefined : index,
        expanded: nativeField(arena, out, type, "expanded") !== 0 };
    });
  }

  setChoice(node: Node, selected?: number): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const index = arena.value("size_t");
      arena.setUnsigned(index, arena.api.size("size_t"), BigInt(choiceIndex(selected)));
      arena.result("argand_choice_set", scope.handle(), scope.node(node), index);
    });
  }

  mountTable(table: TableOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_table_mount", options, arena => [tableOptions(arena, table)]);
  }

  configureTable(node: Node, table: TableOptions): void {
    this.withNative(scope => scope.arena.result("argand_table_configure",
      scope.handle(), scope.node(node), tableOptions(scope.arena, table)));
  }

  setTable(node: Node, state: TableState): void {
    this.withNative(scope => scope.arena.result("argand_table_set",
      scope.handle(), scope.node(node), tableState(scope.arena, state)));
  }

  table(node: Node): TableView {
    return this.withNative(scope => {
      const arena = scope.arena, type = "ArgandTableView", stateType = "ArgandTableState";
      const out = arena.value(type);
      arena.result("argand_table_view", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const state = out + arena.api.field(type, "state").offset;
      const selected = nativeField(arena, state, stateType, "selected");
      const order = state + arena.api.field(stateType, "sort").offset;
      return { firstRow: nativeField(arena, out, type, "first_row"), visibleRows: nativeField(arena, out, type, "visible_rows"),
        rows: nativeField(arena, out, type, "rows"), sorting: nativeField(arena, out, type, "sorting") !== 0,
        state: { selected: selected === choiceNone ? undefined : selected, firstRow: nativeField(arena, state, stateType, "first_row"),
          sort: { order: tableOrders[nativeField(arena, order, "ArgandTableSort", "order")],
            column: nativeField(arena, order, "ArgandTableSort", "column") },
          column: nativeField(arena, state, stateType, "column"), firstColumn: nativeField(arena, state, stateType, "first_column") } };
    });
  }

  tableRow(node: Node, index: number): number {
    return this.withNative(scope => {
      const arena = scope.arena, at = arena.value("uint32_t"), out = arena.value("uint32_t");
      arena.setUnsigned(at, 4, BigInt(toU32(index)));
      arena.result("argand_table_row", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
      return Number(arena.unsigned(out, 4));
    });
  }

  resizeTableColumn(node: Node, column: number, width: number): void {
    this.withNative(scope => scope.arena.result("argand_table_resize", scope.handle(), scope.node(node),
      enumSlot(scope.arena, "uint32_t", column), enumSlot(scope.arena, "uint32_t", width)));
  }

  tableWidths(node: Node, count: number): readonly number[] {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.allocate(4 * Math.max(toU32(count), 1));
      arena.result("argand_table_widths", scope.handle(), scope.node(node), pointerSlot(arena, out),
        enumSlot(arena, "uint32_t", count));
      return Array.from({ length: count }, (_, index) => Number(arena.unsigned(out + 4 * index, 4)));
    });
  }

  mountLanes(lanes: LanesOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_lanes_mount", options, arena => [lanesOptions(arena, lanes)]);
  }

  configureLanes(node: Node, lanes: LanesOptions): void {
    this.withNative(scope => scope.arena.result("argand_lanes_configure",
      scope.handle(), scope.node(node), lanesOptions(scope.arena, lanes)));
  }

  setLanes(node: Node, state: LanesState): void {
    this.withNative(scope => scope.arena.result("argand_lanes_set", scope.handle(), scope.node(node), lanesState(scope.arena, state)));
  }

  lanes(node: Node): LanesView {
    return this.withNative(scope => lanesView(scope.arena, scope.handle(), scope.node(node)));
  }

  laneMarkPlace(node: Node, mark: number): CellRect | undefined {
    return this.withNative(scope => laneMarkPlace(scope.arena, scope.handle(), scope.node(node), mark));
  }

  mountDiff(diff: DiffViewOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_diff_view_mount", options, arena => [diffViewOptions(arena, diff)]);
  }

  configureDiff(node: Node, diff: DiffViewOptions): void {
    this.withNative(scope => scope.arena.result("argand_diff_view_configure",
      scope.handle(), scope.node(node), diffViewOptions(scope.arena, diff)));
  }

  setDiff(node: Node, state: DiffState): void {
    this.withNative(scope => scope.arena.result("argand_diff_view_set", scope.handle(), scope.node(node), diffState(scope.arena, state)));
  }

  foldDiff(node: Node, section?: number, folded = true): void {
    this.withNative(scope => scope.arena.result("argand_diff_view_fold", scope.handle(), scope.node(node),
      enumSlot(scope.arena, "uint32_t", section ?? choiceNone), boolSlot(scope.arena, folded)));
  }

  diffFolded(node: Node, section: number): boolean {
    return this.withNative(scope => {
      const arena = scope.arena, out = boolSlot(arena, false);
      arena.result("argand_diff_view_folded", scope.handle(), scope.node(node), enumSlot(arena, "uint32_t", section),
        pointerSlot(arena, out));
      return arena.unsigned(out, 1) !== 0n;
    });
  }

  diff(node: Node): DiffShown {
    return this.withNative(scope => readDiffShown(scope.arena, scope.handle(), scope.node(node)));
  }

  /** The difference of a view, borrowed for the call. */
  #shownDiff<T>(node: Node, read: (arena: RawArena, diff: number) => T): T {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("pointer");
      arena.result("argand_diff_view_diff", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return read(arena, arena.pointer(out));
    });
  }

  diffLines(node: Node, first?: number, count?: number): readonly DiffLine[] {
    return this.#shownDiff(node, (arena, diff) => readDiffLines(arena, diff, first, count));
  }

  diffSections(node: Node): readonly DiffSection[] {
    return this.#shownDiff(node, readDiffSections);
  }

  mountTerminal(terminal: TerminalViewOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_terminal_view_mount", options, arena => [terminalViewOptions(arena, terminal)]);
  }

  configureTerminal(node: Node, terminal: TerminalViewOptions): void {
    this.withNative(scope => scope.arena.result("argand_terminal_view_configure",
      scope.handle(), scope.node(node), terminalViewOptions(scope.arena, terminal)));
  }

  terminalShown(node: Node): TerminalShown {
    return this.withNative(scope => readTerminalShown(scope.arena, scope.handle(), scope.node(node)));
  }

  scrollTerminal(node: Node, line?: number): void {
    this.withNative(scope => scope.arena.result("argand_terminal_view_scroll", scope.handle(), scope.node(node),
      terminalLineSlot(scope.arena, line)));
  }

  selectTerminal(node: Node, range?: TerminalRange): void {
    this.withNative(scope => scope.arena.result("argand_terminal_view_select", scope.handle(), scope.node(node),
      range ? terminalRange(scope.arena, range) : pointerSlot(scope.arena, 0)));
  }

  mountCode(code: CodeOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_code_mount", options, arena => [codeOptions(arena, code)]);
  }

  configureCode(node: Node, code: CodeOptions): void {
    this.withNative(scope => scope.arena.result("argand_code_configure", scope.handle(), scope.node(node), codeOptions(scope.arena, code)));
  }

  mountMarkdown(markdown: MarkdownOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_markdown_mount", options, arena => [markdownOptions(arena, markdown)]);
  }

  configureMarkdown(node: Node, markdown: MarkdownOptions): void {
    this.withNative(scope => scope.arena.result("argand_markdown_configure", scope.handle(), scope.node(node), markdownOptions(scope.arena, markdown)));
  }

  setMarkdown(node: Node, text: Utf8, open = false): void {
    this.withNative(scope => scope.arena.result("argand_markdown_set", scope.handle(), scope.node(node), scope.arena.byteView(text), boolSlot(scope.arena, open)));
  }

  appendMarkdown(node: Node, more: Utf8, open = false): void {
    this.withNative(scope => scope.arena.result("argand_markdown_append", scope.handle(), scope.node(node), scope.arena.byteView(more), boolSlot(scope.arena, open)));
  }

  markdown(node: Node): MarkdownView {
    return this.withNative(scope => {
      const arena = scope.arena, type = "ArgandMarkdownView", out = arena.value(type);
      arena.result("argand_markdown_view", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { bytes: nativeField(arena, out, type, "bytes"), blocks: nativeField(arena, out, type, "blocks"), open: Boolean(nativeField(arena, out, type, "open")) };
    });
  }

  mountProgress(progress: ProgressOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_progress_mount", options, arena => [progressOptions(arena, progress)]);
  }

  setProgress(node: Node, progress: ProgressOptions): void {
    this.withNative(scope => scope.arena.result(
      "argand_progress_set", scope.handle(), scope.node(node), progressOptions(scope.arena, progress)));
  }

  progress(node: Node): ProgressOptions {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandProgressOptions";
      const out = arena.value(type);
      arena.result("argand_progress_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const ramp = readRamp(arena, out + arena.api.field(type, "ramp").offset);
      return { value: nativeField(arena, out, type, "value"), maximum: nativeField(arena, out, type, "maximum"),
        filled: readCellStyle(arena, out + arena.api.field(type, "filled").offset),
        remaining: readCellStyle(arena, out + arena.api.field(type, "remaining").offset),
        vertical: nativeField(arena, out, type, "vertical") !== 0,
        ...(nativeField(arena, out, type, "reversed") ? { reversed: true } : {}),
        ...(nativeField(arena, out, type, "ascii") ? { ascii: true } : {}),
        ...(ramp.length ? { ramp } : {}) };
    });
  }

  mountCursor(cursor: CursorOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_cursor_mount", options, arena =>
      [cursorOptions(arena, cursor)]);
  }

  setCursor(node: Node, cursor: CursorOptions): void {
    this.withNative(scope => scope.arena.result("argand_cursor_set", scope.handle(), scope.node(node),
      cursorOptions(scope.arena, cursor)));
  }

  mountWait(wait: WaitOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_wait_mount", options, arena =>
      [waitOptions(arena, wait)]);
  }

  setWait(node: Node, wait: WaitOptions): void {
    this.withNative(scope => scope.arena.result("argand_wait_set", scope.handle(), scope.node(node),
      waitOptions(scope.arena, wait)));
  }

  mountScrollbar(bar: ScrollbarOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_scrollbar_mount", options, arena => [scrollbarOptions(arena, bar)]);
  }

  setScrollbar(node: Node, bar: ScrollbarOptions): void {
    this.withNative(scope => scope.arena.result("argand_scrollbar_set", scope.handle(), scope.node(node),
      scrollbarOptions(scope.arena, bar)));
  }

  scrollbar(node: Node): ScrollbarOptions {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandScrollBarOptions";
      const out = arena.value(type);
      arena.result("argand_scrollbar_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { content: nativeField(arena, out, type, "content"), viewport: nativeField(arena, out, type, "viewport"),
        offset: nativeField(arena, out, type, "offset"),
        thumb: readCellStyle(arena, out + arena.api.field(type, "thumb").offset),
        track: readCellStyle(arena, out + arena.api.field(type, "track").offset),
        vertical: nativeField(arena, out, type, "vertical") !== 0,
        ...(nativeField(arena, out, type, "ascii") ? { ascii: true } : {}),
        ...Object.fromEntries(scrollbarGlyphFields.map(([key, field]) =>
          [key, readGlyph(arena, out + arena.api.field(type, field).offset)]).filter(([, value]) => value !== "")) };
    });
  }

  mountEditorView(view: EditorViewOptions, options: MountOptions = {}): Node {
    return this.withNative(scope => {
      const editor = sameRuntimeResource(this.runtime, editorResources.get(view.editor));
      const keys = view.keys;
      const bank = keys?.registers;
      const registers = bank === undefined ? undefined : sameRuntimeResource(this.runtime, registerResources.get(bank));
      const resources: EditorResource[] = [];
      let mounted = false;
      try {
        const editorHandle = this.#retainEditorResource(editor);
        resources.push(editor);
        let registerHandle = 0;
        if (registers) {
          registerHandle = this.#retainEditorResource(registers);
          resources.push(registers);
        }
        const out = this.#mountStockResult(scope, "argand_editor_view_mount", options, arena => {
          const type = "ArgandEditorViewOptions";
          const native = arena.value(type);
          setNativeField(arena, native, type, "editor", editorHandle);
          setNativeField(arena, native, type, "keys", keys ? arena.pointer(editorKeyMap(arena, keys, registerHandle)) : 0);
          setNativeField(arena, native, type, "style", arena.pointer(controlStyle(arena, view.style)));
          setNativeField(arena, native, type, "wrap", toU32(wrapCode[view.wrap ?? "none"]));
          setNativeField(arena, native, type, "follow_caret", view.followCaret ? 1 : 0);
          setNativeField(arena, native, type, "show_caret", view.showCaret ? 1 : 0);
          setNativeField(arena, native, type, "submit_on_enter", view.submitOnEnter ? 1 : 0);
          setNativeField(arena, native, type, "scroll_keys", view.scrollKeys ? 1 : 0);
          return [pointerSlot(arena, native)];
        });
        const node = this.#nodeFromNative(scope.arena, out);
        this.#editorViews.set(node, resources);
        mounted = true;
        return node;
      } finally {
        if (!mounted) for (const resource of resources) this.#dropEditorResource(resource);
      }
    });
  }

  scrollEditorView(node: Node, requested: Size): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const offset = arena.value("ArgandCellSize");
      writeNativeSize(arena, offset, requested);
      arena.result("argand_editor_view_scroll", scope.handle(), scope.node(node), offset);
    });
  }

  editorViewOffset(node: Node): Size {
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("ArgandCellSize");
      arena.result("argand_editor_view_offset", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return nativeSize(arena, out);
    });
  }

  mountPanel(panel: PanelOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_panel_mount", "options", options, (arena, keep) =>
      [this.#panelRecord(arena, panel, keep)]);
  }

  setPanel(node: Node, panel: PanelOptions): void {
    this.#setWithCallbacks("argand_panel_set", "options", node, (arena, keep) => [this.#panelRecord(arena, panel, keep)]);
  }

  mountGlassPanel(panel: PanelOptions, glass: Glass, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_glass_panel_mount", "options", options, (arena, keep) =>
      [glassPanelPointer(arena, this.#panelRecord(arena, panel, keep), glass)]);
  }

  setGlassPanel(node: Node, panel: PanelOptions, glass: Glass): void {
    this.#setWithCallbacks("argand_glass_panel_set", "options", node, (arena, keep) =>
      [glassPanelPointer(arena, this.#panelRecord(arena, panel, keep), glass)]);
  }

  #panelRecord(arena: RawArena, panel: PanelOptions, keep: (registration: Registration) => void): number {
    const slot = panelOptions(arena, panel);
    if (panel.background) {
      const shade = cellShade(this.hookHost, panel.background);
      keep(shade.registration);
      const background = arena.pointer(slot) + arena.api.field("ArgandPanelOptions", "background").offset;
      setNativeField(arena, background, "ArgandShadeHook", "shade", shade.function);
      setNativeField(arena, background, "ArgandShadeHook", "context", shade.context);
    }
    return slot;
  }

  /** Mount a stock node whose options hold host callbacks; the callbacks live as long as the options. */
  #mountWithCallbacks(name: string, slot: string, options: MountOptions,
    values: (arena: RawArena, keep: (registration: Registration) => void) => number[]): Node {
    return this.#withCallbacks(slot, (arena, keep) => values(arena, keep),
      (scope, args) => scope.adopt(this.#mountStockResult(scope, name, options, () => args)));
  }

  #setWithCallbacks(name: string, slot: string, node: Node,
    values: (arena: RawArena, keep: (registration: Registration) => void) => number[]): void {
    this.#withCallbacks(slot, (arena, keep) => values(arena, keep), (scope, args) => {
      scope.arena.result(name, scope.handle(), scope.node(node), ...args);
      return node;
    });
  }

  mountViewport(viewport: ViewportOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_viewport_mount", options, arena => [viewportOptions(arena, viewport)]);
  }

  setViewport(node: Node, viewport: ViewportOptions): void {
    this.withNative(scope => scope.arena.result(
      "argand_viewport_set", scope.handle(), scope.node(node), viewportOptions(scope.arena, viewport)));
  }

  viewport(node: Node): ViewportState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandViewportView";
      const out = arena.value(type);
      arena.result("argand_viewport_view", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { placed: nativeField(arena, out, type, "placed") !== 0,
        child: nativeNode(scope, out + arena.api.field(type, "child").offset),
        viewport: nativeSize(arena, out + arena.api.field(type, "viewport").offset),
        content: nativeSize(arena, out + arena.api.field(type, "content").offset),
        effective: nativeSize(arena, out + arena.api.field(type, "effective").offset) };
    });
  }

  mountWindowWorkspace(preferred: Size, options: MountOptions = {}): Node {
    return this.#mountStock("argand_window_workspace_mount", options, arena => {
      const size = arena.value("ArgandCellSize");
      writeNativeSize(arena, size, preferred);
      return [size];
    });
  }

  /** The most windows a workspace holds; zero restores the stock limit of 64. Fewer than it holds is out of range. */
  setWindowWorkspaceMaxWindows(workspace: Node, most: number): void {
    this.withNative(scope => scope.arena.result("argand_window_workspace_set_max_windows", scope.handle(), scope.node(workspace),
      enumSlot(scope.arena, "uint32_t", most)));
  }

  mountWindow(window: WindowOptions, options: MountOptions & { readonly parent: Node }): Node {
    return this.#mountStock("argand_window_mount", options, arena => {
      const type = "ArgandWindowOptions";
      const spec = arena.call("argand_window_options_default");
      if (window.placement) {
        writeWindowPlacement(arena, spec + arena.api.field(type, "placement").offset, window.placement);
      }
      const panel = arena.api.field(type, "panel");
      if (window.panel) {
        const source = arena.pointer(panelOptions(arena, window.panel));
        arena.write(spec + panel.offset, arena.read(source, panel.size));
      }
      if (window.title !== undefined) {
        writePanelTitle(arena, spec + panel.offset, window.title, window.panel?.titleStyle ?? defaultStyle);
      }
      setNativeField(arena, spec, type, "draggable", window.disableDrag ? 0 : 1);
      setNativeField(arena, spec, type, "resizable", window.disableResize ? 0 : 1);
      return [pointerSlot(arena, spec)];
    });
  }

  setWindowPlacement(node: Node, placement: WindowPlacement): void {
    this.withNative(scope => {
      const value = scope.arena.value("ArgandWindowPlacement");
      writeWindowPlacement(scope.arena, value, placement);
      scope.arena.result("argand_window_set", scope.handle(), scope.node(node), value);
    });
  }

  setWindowPanel(node: Node, panel: PanelOptions): void {
    this.withNative(scope => scope.arena.result("argand_window_set_panel", scope.handle(), scope.node(node),
      panelOptions(scope.arena, panel)));
  }

  focusWindow(node: Node, target?: Node): void {
    this.withNative(scope => scope.arena.result("argand_window_focus", scope.handle(), scope.node(node), scope.node(target)));
  }

  animateWindow(node: Node, animation: WindowAnimation): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandWindowAnimation";
      const value = arena.value(type);
      writeNativeBounds(arena, value + arena.api.field(type, "destination").offset, animation.destination);
      setNativeField(arena, value, type, "start", toU64(animation.startUs));
      setNativeField(arena, value, type, "duration", toU64(animation.durationUs));
      setNativeField(arena, value, type, "easing", toU32(animation.easing ?? Easing.linear));
      arena.result("argand_window_animate", scope.handle(), scope.node(node), value);
    });
  }

  window(node: Node): WindowState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandWindowState";
      const out = arena.value(type);
      arena.result("argand_window_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const placementType = "ArgandWindowPlacement";
      const placement = out + arena.api.field(type, "requested").offset;
      return {
        requested: { floating: nativeBounds(arena, placement + arena.api.field(placementType, "floating").offset),
          mode: windowModes[nativeField(arena, placement, placementType, "mode")],
          dock: windowDocks[nativeField(arena, placement, placementType, "dock")],
          dockExtent: nativeField(arena, placement, placementType, "dock_extent") },
        published: nativeGeometry(scope, out + arena.api.field(type, "published").offset),
        animating: nativeField(arena, out, type, "animating") !== 0,
      };
    });
  }

  mountNotification(notification: NotificationOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_notification_mount", options,
      arena => [notificationOptions(this.runtime, arena, notification)]);
  }

  setNotification(node: Node, notification: NotificationOptions): void {
    this.withNative(scope => {
      const value = notificationOptions(this.runtime, scope.arena, notification);
      scope.arena.result("argand_notification_set", scope.handle(), scope.node(node), value);
    });
  }

  notification(node: Node): NotificationState {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandNotificationState";
      const out = arena.value(type);
      arena.result("argand_notification_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return { id: unsignedNativeField(arena, out, type, "id"),
        selectedAction: unsignedNativeField(arena, out, type, "selected_action"),
        expiresAt: unsignedNativeField(arena, out, type, "expires_at"),
        status: nativeField(arena, out, type, "status") as NotificationStatus };
    });
  }

  dismissNotification(node: Node): void {
    this.withNative(scope => scope.arena.result("argand_notification_dismiss", scope.handle(), scope.node(node)));
  }

  mountStatusArea(area: StatusAreaOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_status_area_mount", "options", options, (arena, keep) =>
      [this.#statusAreaRecord(arena, area, keep)]);
  }

  setStatusArea(node: Node, area: StatusAreaOptions): void {
    this.#setWithCallbacks("argand_status_area_set", "options", node, (arena, keep) => [this.#statusAreaRecord(arena, area, keep)]);
  }

  #statusAreaRecord(arena: RawArena, area: StatusAreaOptions, keep: (registration: Registration) => void): number {
    const slot = statusAreaOptions(arena, area), ink = area.ink;
    if (!ink) return slot;
    const host = this.hookHost;
    const callbacks = this.runtime.raw.callbacks({
      ArgandStatusInk: frame => guarded(host, "statusInk", frame, () => {
        const local = frame.arena, tint = local.pointer(frame.argument(4));
        const current = { color: readRGBA(local, tint), alpha: local.float64(tint + local.api.field("ArgandTint", "alpha").offset) };
        const next = ink.call(area, local.unsigned(frame.argument(0), 8),
          Number(local.unsigned(frame.argument(1), local.api.size("size_t"))), nativeCellPoint(local, frame.argument(2)),
          local.unsigned(frame.argument(3), 8), current);
        if (!next) return;
        const out = local.value("ArgandTint");
        writeTint(local, out, next);
        frame.writeOutput(4, out, local.api.size("ArgandTint"));
      }),
    });
    keep(new Registration(callbacks));
    const record = arena.pointer(slot);
    setNativeField(arena, record, "ArgandStatusAreaOptions", "ink", callbacks.function("ArgandStatusInk"));
    setNativeField(arena, record, "ArgandStatusAreaOptions", "ink_user", callbacks.context);
    return slot;
  }

  postStatus(node: Node, message: StatusMessage): bigint {
    return this.withNative(scope => {
      const arena = scope.arena, id = arena.value("uint64_t");
      arena.result("argand_status_post", scope.handle(), scope.node(node), statusMessage(arena, message), pointerSlot(arena, id));
      return arena.unsigned(id, 8);
    });
  }

  statusRecord(node: Node, id: bigint): StatusRecord {
    return this.withNative(scope => {
      const arena = scope.arena, type = "ArgandStatusRecord", out = arena.value(type);
      arena.result("argand_status_record", scope.handle(), scope.node(node), timeSlot(arena, id), pointerSlot(arena, out));
      return { id: unsignedNativeField(arena, out, type, "id"),
        state: (["queued", "shown", "expired", "dismissed"] as const)[nativeField(arena, out, type, "state")],
        shownAt: unsignedNativeField(arena, out, type, "shown_at"), durationUs: unsignedNativeField(arena, out, type, "duration_us"),
        occurrences: nativeField(arena, out, type, "occurrences"), replacements: nativeField(arena, out, type, "replacements"),
        important: nativeField(arena, out, type, "important") !== 0, acknowledged: nativeField(arena, out, type, "acknowledged") !== 0 };
    });
  }

  acknowledgeStatus(node: Node, id: bigint): void {
    this.withNative(scope => scope.arena.result("argand_status_acknowledge", scope.handle(), scope.node(node), timeSlot(scope.arena, id)));
  }

  dismissStatus(node: Node, id: bigint): void {
    this.withNative(scope => scope.arena.result("argand_status_dismiss", scope.handle(), scope.node(node), timeSlot(scope.arena, id)));
  }

  mountCellArt(art: CellArt, draw: CellArtOptions = {}, options: MountOptions = {}): Node {
    return this.#mountStock("argand_cell_art_mount", options, arena => [cellArtOptions(arena, art, draw, code => this.runtime.failure(code))]);
  }

  mountColorPicker(color: PaintColor, picker: ColorPickerOptions = {}, options: MountOptions = {}): Node {
    return this.#mountStock("argand_color_picker_view_mount", options, arena =>
      [colorPickerOptions(arena, picker), paintColorSlot(arena, color)]);
  }

  configureColorPicker(node: Node, picker: ColorPickerOptions): void {
    this.withNative(scope => scope.arena.result("argand_color_picker_view_configure", scope.handle(), scope.node(node),
      colorPickerOptions(scope.arena, picker)));
  }

  pickedColor(node: Node): PaintColor {
    return this.withNative(scope => {
      const out = scope.arena.value("ArgandColor");
      scope.arena.result("argand_color_picker_view_get", scope.handle(), scope.node(node), pointerSlot(scope.arena, out));
      return readPaintColor(scope.arena, out);
    });
  }

  setPickedColor(node: Node, color: PaintColor): void {
    this.withNative(scope => scope.arena.result("argand_color_picker_view_set", scope.handle(), scope.node(node),
      paintColorSlot(scope.arena, color)));
  }

  mountGradientFill(fill: GradientFill, options: MountOptions = {}): Node {
    return this.#mountStock("argand_gradient_fill_mount", options, arena => [gradientFill(arena, fill)]);
  }

  configureGradientFill(node: Node, fill: GradientFill): void {
    this.withNative(scope => scope.arena.result("argand_gradient_fill_set", scope.handle(), scope.node(node),
      gradientFill(scope.arena, fill)));
  }

  mountGradientText(text: GradientText, options: MountOptions = {}): Node {
    return this.#mountStock("argand_gradient_text_mount", options, arena => [gradientTextOptions(arena, text)]);
  }

  configureGradientText(node: Node, text: GradientText): void {
    this.withNative(scope => scope.arena.result("argand_gradient_text_set", scope.handle(), scope.node(node),
      gradientTextOptions(scope.arena, text)));
  }

  get terminalColors(): Required<TerminalColors> {
    return this.withNative(scope => treeTerminalColors(scope.arena, scope.handle()));
  }

  set terminalColors(colors: TerminalColors) {
    this.withNative(scope => setTreeTerminalColors(scope.arena, scope.handle(), colors));
  }

  mountPicture(view: PictureViewOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_picture_view_mount", options, arena => [pictureView(this.runtime.raw, arena, view, code => this.runtime.failure(code))]);
  }

  configurePicture(node: Node, view: PictureViewOptions): void {
    this.withNative(scope => scope.arena.result("argand_picture_view_set", scope.handle(), scope.node(node),
      pictureView(this.runtime.raw, scope.arena, view, code => this.runtime.failure(code))));
  }

  get cellPixels(): Size {
    return this.withNative(scope => treeCellPixels(scope.arena, scope.handle()));
  }

  set cellPixels(cell: Size) {
    this.withNative(scope => setTreeCellPixels(scope.arena, scope.handle(), cell));
  }

  get glyphStyle(): GlyphStyle {
    return this.withNative(scope => glyphStyles[Number(scope.arena.unsigned(
      scope.arena.call("argand_tree_glyph_style", scope.handle()), scope.arena.api.size("ArgandGlyphStyle")))]);
  }

  set glyphStyle(style: GlyphStyle) {
    const value = glyphStyles.indexOf(style);
    if (value < 0) throw this.runtime.failure(1);
    this.withNative(scope => scope.arena.result("argand_tree_set_glyph_style", scope.handle(),
      enumSlot(scope.arena, "ArgandGlyphStyle", value)));
  }

  #colorMap?: () => void;

  setColorMap(map?: ColorMap): void {
    this.withNative(scope => {
      const lent = map && colorMapHandle(map, code => this.runtime.failure(code));
      scope.arena.result("argand_tree_set_color_map", scope.handle(), pointerSlot(scope.arena, lent?.address ?? 0));
      const release = lent?.hold();
      this.#colorMap?.();
      this.#colorMap = release;
    });
  }

  setOwnColors(node: Node, own: boolean): void {
    this.withNative(scope => scope.arena.result("argand_tree_set_own_colors", scope.handle(), scope.node(node),
      boolSlot(scope.arena, own)));
  }

  updateCellArt(node: Node, art: CellArt, draw: CellArtOptions = {}): void {
    this.withNative(scope => scope.arena.result("argand_cell_art_update", scope.handle(), scope.node(node),
      cellArtOptions(scope.arena, art, draw, code => this.runtime.failure(code))));
  }

  #simulationRecord(arena: RawArena, view: SimulationViewOptions): number {
    if (!this.runtime.raw.signature("argand_simulation_view_mount")) throw this.runtime.failure(7);
    const type = "ArgandSimulationViewOptions", record = arena.value(type);
    writeRecord(arena, "ArgandSimulationOptions", record + arena.api.field(type, "simulation").offset, view.simulation);
    if (view.preferred) writeNativeSize(arena, record + arena.api.field(type, "preferred").offset, view.preferred);
    return pointerSlot(arena, record);
  }

  mountSimulationView(view: SimulationViewOptions, options: MountOptions = {}): Node {
    return this.#mountStock("argand_simulation_view_mount", options, arena => [this.#simulationRecord(arena, view)]);
  }

  setSimulationView(node: Node, view: SimulationViewOptions, atUs?: bigint): void {
    this.withNative(scope => {
      const record = this.#simulationRecord(scope.arena, view);
      if (atUs === undefined) scope.arena.result("argand_simulation_view_set", scope.handle(), scope.node(node), record);
      else scope.arena.result("argand_simulation_view_set_at", scope.handle(), scope.node(node), record, timeSlot(scope.arena, atUs));
    });
  }

  #simulation<T>(node: Node, call: (arena: RawArena, simulation: number) => T): T {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("pointer");
      arena.result("argand_simulation_view_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return call(arena, pointerSlot(arena, arena.pointer(out)));
    });
  }

  simulationClock(node: Node): { readonly step: bigint; readonly atUs: bigint } {
    return this.#simulation(node, (arena, simulation) => {
      const step = arena.value("uint64_t"), at = arena.value("ArgandTimeUs");
      arena.result("argand_simulation_clock", simulation, pointerSlot(arena, step), pointerSlot(arena, at));
      return { step: arena.unsigned(step, 8), atUs: arena.unsigned(at, 8) };
    });
  }

  simulationParticleCount(node: Node): number {
    return this.#simulation(node, (arena, simulation) => {
      const count = arena.value("size_t");
      arena.result("argand_simulation_particles", simulation, pointerSlot(arena, 0), sizeSlot(arena, 0), pointerSlot(arena, count));
      return Number(arena.unsigned(count, arena.api.size("size_t")));
    });
  }

  #promptResources(prompt: PromptOptions): EditorResource[] {
    const resources = [sameRuntimeResource(this.runtime, editorResources.get(prompt.editor))];
    if (prompt.modal) resources.push(sameRuntimeResource(this.runtime, modalResources.get(prompt.modal)));
    const keys = prompt.keys;
    if (keys && keys !== "stock" && keys.registers) {
      resources.push(sameRuntimeResource(this.runtime, registerResources.get(keys.registers)));
    }
    return resources;
  }

  #promptRecord(arena: RawArena, prompt: PromptOptions, handles: number[], keep: (registration: Registration) => void): number {
    const type = "ArgandPromptOptions", options = arena.call("argand_prompt_options_default");
    setNativeField(arena, options, type, "editor", handles[0]);
    if (prompt.modal) setNativeField(arena, options, type, "modal", handles[1]);
    const keys = prompt.keys;
    if (keys === "stock") setNativeField(arena, options, type, "keys", arena.pointer(arena.call("argand_editor_stock_keys")));
    else if (keys) setNativeField(arena, options, type, "keys",
      arena.pointer(editorKeyMap(arena, keys, keys.registers ? handles[handles.length - 1] : 0)));
    writePromptLook(this.hookHost, arena, options, prompt, keep);
    if (prompt.fillPaint || prompt.selectionPaint || prompt.inkPaint || prompt.stars) {
      // The prompt borrows its paints and stars until it is removed or set again.
      const runtime = this.runtime, lasting = runtime.raw.openArena();
      try {
        for (const [key, name] of [["fillPaint", "fill_paint"], ["selectionPaint", "selection_paint"],
          ["inkPaint", "ink_paint"]] as const) {
          const paint = prompt[key];
          if (paint) setNativeField(arena, options, type, name, paintSourceAddress(runtime, lasting, paint));
        }
        if (prompt.stars) {
          const stars = lasting.value("ArgandCellStars");
          writeCellStars(lasting, stars, prompt.stars, code => runtime.failure(code));
          setNativeField(arena, options, type, "stars", stars);
        }
        keep(new Registration(undefined, undefined, [], lasting));
      } catch (cause) {
        lasting.close();
        throw cause;
      }
    }
    return pointerSlot(arena, options);
  }

  /** Mount or set a prompt, retaining its editor resources and callbacks for the node. */
  #withPrompt(prompt: PromptOptions, call: (scope: RawTree, record: number) => Node): Node {
    return this.withNative(scope => {
      const resources = this.#promptResources(prompt);
      const retained: EditorResource[] = [], made: Registration[] = [];
      let done = false;
      try {
        const handles = resources.map(resource => {
          const handle = this.#retainEditorResource(resource);
          retained.push(resource);
          return handle;
        });
        const record = this.#promptRecord(scope.arena, prompt, handles, registration => made.push(registration));
        const node = call(scope, record);
        for (const [key, views] of this.#editorViews) {
          if (key.slot === node.slot && key.generation === node.generation) this.#dropEditorView(key, views);
        }
        this.#editorViews.set(node, retained);
        this.#retainCallbacks(node, "options", made.length ? new Registration(undefined, undefined, made) : undefined);
        done = true;
        return node;
      } finally {
        if (!done) {
          for (const resource of retained) this.#dropEditorResource(resource);
          for (const registration of made) registration.close();
        }
      }
    });
  }

  mountPrompt(prompt: PromptOptions, options: MountOptions = {}): Node {
    return this.#withPrompt(prompt, (scope, record) =>
      this.#nodeFromNative(scope.arena, this.#mountStockResult(scope, "argand_prompt_mount", options, () => [record])));
  }

  setPrompt(node: Node, prompt: PromptOptions): void {
    this.#withPrompt(prompt, (scope, record) => {
      scope.arena.result("argand_prompt_set", scope.handle(), scope.node(node), record);
      return node;
    });
  }

  draftPrompt(node: Node, text: Utf8, caret: number): void {
    this.withNative(scope => scope.arena.result("argand_prompt_draft", scope.handle(), scope.node(node),
      scope.arena.byteView(text), sizeSlot(scope.arena, caret)));
  }

  promptEffects(node: Node): InputEffect[] {
    return this.withNative(scope => {
      const arena = scope.arena, count = arena.value("size_t"), type = "ArgandInputEffect";
      arena.result("argand_prompt_input_effects", scope.handle(), scope.node(node), pointerSlot(arena, 0), sizeSlot(arena, 0),
        pointerSlot(arena, count));
      const needed = Number(arena.unsigned(count, arena.api.size("size_t")));
      if (!needed) return [];
      const size = arena.api.size(type), base = arena.allocate(size * needed);
      arena.result("argand_prompt_input_effects", scope.handle(), scope.node(node), pointerSlot(arena, base), sizeSlot(arena, needed),
        pointerSlot(arena, count));
      return Array.from({ length: Number(arena.unsigned(count, arena.api.size("size_t"))) },
        (_, index) => readInputEffect(arena, base + index * size));
    });
  }

  mountModalStack(options: MountOptions = {}): Node {
    return this.#mountStock("argand_modal_stack_mount", options, () => []);
  }

  #modalLayer(arena: RawArena, layer: ModalLayerOptions, keep: (registration: Registration) => void): number {
    const type = "ArgandModalLayerOptions", record = arena.value(type);
    if (layer.bounds) writeNativeBounds(arena, record + arena.api.field(type, "bounds").offset, layer.bounds);
    setNativeField(arena, record, type, "dismissible", layer.dismissible ? 1 : 0);
    if (layer.backdrop) {
      const shade = cellShade(this.hookHost, layer.backdrop);
      keep(shade.registration);
      setNativeField(arena, record, type, "backdrop", shade.function);
      setNativeField(arena, record, type, "backdrop_context", shade.context);
    }
    return pointerSlot(arena, record);
  }

  pushModal(stack: Node, layer: ModalLayerOptions = {}): Node {
    return this.#withCallbacks("options", (arena, keep) => this.#modalLayer(arena, layer, keep), (scope, record) => {
      const out = scope.arena.value("ArgandNodeId");
      scope.arena.result("argand_modal_push", scope.handle(), scope.node(stack), record, pointerSlot(scope.arena, out));
      return scope.adopt(out);
    });
  }

  setModalLayer(layer: Node, options: ModalLayerOptions): void {
    this.#setWithCallbacks("argand_modal_layer_set", "options", layer, (arena, keep) => [this.#modalLayer(arena, options, keep)]);
  }

  dismissModal(stack: Node, force = false): boolean {
    return this.withNative(scope => {
      const arena = scope.arena, removed = arena.value("_Bool");
      arena.result("argand_modal_dismiss", scope.handle(), scope.node(stack), boolSlot(arena, force), pointerSlot(arena, removed));
      return arena.unsigned(removed, arena.api.size("_Bool")) !== 0n;
    });
  }

  clearModal(stack: Node): void {
    this.withNative(scope => scope.arena.result("argand_modal_clear", scope.handle(), scope.node(stack)));
  }

  setModalMaxLayers(stack: Node, most: number): void {
    this.withNative(scope => scope.arena.result("argand_modal_stack_set_max_layers", scope.handle(), scope.node(stack),
      enumSlot(scope.arena, "uint32_t", most)));
  }

  modalDepth(stack: Node): number {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("size_t");
      arena.result("argand_modal_depth", scope.handle(), scope.node(stack), pointerSlot(arena, out));
      return Number(arena.unsigned(out, arena.api.size("size_t")));
    });
  }

  #popover(scope: RawTree, popover: PopoverOptions): number {
    const arena = scope.arena, type = "ArgandPopoverOptions", record = arena.value(type);
    if (popover.anchor) copyNativeValue(arena, "ArgandNodeId", record + arena.api.field(type, "anchor").offset, scope.node(popover.anchor));
    if (popover.at) writeNativeBounds(arena, record + arena.api.field(type, "at").offset, popover.at);
    const size = record + arena.api.field(type, "size").offset;
    setNativeField(arena, size, "ArgandCellSize", "columns", toU32(popover.size?.columns ?? 0));
    setNativeField(arena, size, "ArgandCellSize", "rows", toU32(popover.size?.rows ?? 0));
    const side = placeSides.indexOf(popover.side ?? "below"), align = placeAligns.indexOf(popover.align ?? "start");
    setNativeField(arena, record, type, "side", side < 0 ? 0xffffffff : side);
    setNativeField(arena, record, type, "align", align < 0 ? 0xffffffff : align);
    setNativeField(arena, record, type, "stay", popover.stay ? 1 : 0);
    return pointerSlot(arena, record);
  }

  pushPopover(stack: Node, popover: PopoverOptions = {}): Node {
    return this.withNative(scope => {
      const out = scope.arena.value("ArgandNodeId");
      scope.arena.result("argand_popover_push", scope.handle(), scope.node(stack), this.#popover(scope, popover),
        pointerSlot(scope.arena, out));
      return scope.adopt(out);
    });
  }

  setPopover(popover: Node, options: PopoverOptions): void {
    this.withNative(scope => scope.arena.result("argand_popover_set", scope.handle(), scope.node(popover),
      this.#popover(scope, options)));
  }

  popoverPlaced(popover: Node): Placed | undefined {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("ArgandPlaced");
      const status = arena.call("argand_popover_placed", scope.handle(), scope.node(popover), pointerSlot(arena, out));
      const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
      if (code === 2) return undefined;   /* out of range: placed nowhere */
      this.runtime.check(code);
      const at = out + arena.api.field("ArgandPlaced", "rect").offset;
      const origin = at + arena.api.field("ArgandCellRect", "origin").offset, extent = at + arena.api.field("ArgandCellRect", "size").offset;
      return {
        rect: { x: nativeField(arena, origin, "ArgandCellPoint", "x", true), y: nativeField(arena, origin, "ArgandCellPoint", "y", true),
          columns: nativeField(arena, extent, "ArgandCellSize", "columns"), rows: nativeField(arena, extent, "ArgandCellSize", "rows") },
        side: placeSides[nativeField(arena, out, "ArgandPlaced", "side")],
        moved: nativeField(arena, out, "ArgandPlaced", "moved") !== 0,
        smaller: nativeField(arena, out, "ArgandPlaced", "smaller") !== 0,
      };
    });
  }

  modalTop(stack: Node): Node | undefined {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("ArgandNodeId");
      arena.result("argand_modal_top", scope.handle(), scope.node(stack), pointerSlot(arena, out));
      return nativeNode(scope, out);
    });
  }

  mountModelView(view: ModelViewOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_model_view_mount", "options", options, (arena, keep) =>
      [this.#modelViewRecord(arena, view, keep)]);
  }

  setModelView(node: Node, view: ModelViewOptions): void {
    this.#setWithCallbacks("argand_model_view_set", "options", node, (arena, keep) => [this.#modelViewRecord(arena, view, keep)]);
  }

  mountPins(pins: PinsOptions = {}, options: MountOptions = {}): Node {
    requireSpatial(this.runtime);
    return this.#mountStock("argand_pins_mount", options, arena => [this.#pinsRecord(arena, pins)]);
  }

  setPins(node: Node, pins: PinsOptions): void {
    requireSpatial(this.runtime);
    this.withNative(scope => scope.arena.result("argand_pins_set", scope.handle(), scope.node(node),
      this.#pinsRecord(scope.arena, pins)));
  }

  mountPin(pins: Node, pin: Pin, options: Omit<MountOptions, "parent"> = {}): Node {
    requireSpatial(this.runtime);
    return this.#mountStock("argand_pin_mount", { ...options, parent: pins }, arena => [this.#pinRecord(arena, pin)]);
  }

  setPin(node: Node, pin: Pin): void {
    requireSpatial(this.runtime);
    this.withNative(scope => scope.arena.result("argand_pin_set", scope.handle(), scope.node(node),
      this.#pinRecord(scope.arena, pin)));
  }

  pinReport(node: Node): PinReport {
    requireSpatial(this.runtime);
    return this.withNative(scope => {
      const arena = scope.arena, type = "ArgandPinReport", out = arena.value(type);
      arena.result("argand_pin_report", scope.handle(), scope.node(node), pointerSlot(arena, out));
      const state = pinStates[nativeField(arena, out, type, "state")];
      return { state, depth: arena.float64(out + arena.api.field(type, "depth").offset),
        ...(state === "shown" ? { at: nativeBounds(arena, out + arena.api.field(type, "at").offset),
          side: placeSides[nativeField(arena, out, type, "side")] } : {}) };
    });
  }

  #pinsRecord(arena: RawArena, pins: PinsOptions): number {
    const type = "ArgandPinsOptions", record = arena.value(type);
    setNativeField(arena, record, type, "gap", toU32(pins.gap ?? 0));
    setNativeField(arena, record, type, "crowd", pins.crowd ? 1 : 0);
    return pointerSlot(arena, record);
  }

  #pinRecord(arena: RawArena, pin: Pin): number {
    const type = "ArgandPin", record = arena.value(type);
    const point = record + arena.api.field(type, "point").offset;
    for (const axis of ["x", "y", "z"] as const)
      arena.setFloat64(point + arena.api.field("ArgandVec3", axis).offset, pin.point?.[axis] ?? 0);
    arena.setUnsigned(record + arena.api.field(type, "node").offset, 8, toU64(pin.node ?? 0n));
    setNativeField(arena, record, type, "rank", toI32(pin.rank ?? 0));
    for (const flag of ["world", "through", "over"] as const) setNativeField(arena, record, type, flag, pin[flag] ? 1 : 0);
    const side = placeSides.indexOf(pin.side ?? "below"), align = placeAligns.indexOf(pin.align ?? "start");
    setNativeField(arena, record, type, "side", side < 0 ? 0xffffffff : side);
    setNativeField(arena, record, type, "align", align < 0 ? 0xffffffff : align);
    return pointerSlot(arena, record);
  }

  modelViewHit(node: Node, cell: Point): SpatialCellHit | undefined {
    return this.withNative(scope => {
      requireSpatial(this.runtime);
      const arena = scope.arena, type = "ArgandSpatialCellHit", out = arena.value(type), found = arena.value("_Bool");
      arena.result("argand_model_view_hit", scope.handle(), scope.node(node), cellPointSlot(arena, cell),
        pointerSlot(arena, found), pointerSlot(arena, out));
      if (arena.unsigned(found, arena.api.size("_Bool")) === 0n) return undefined;
      const sample = out + arena.api.field(type, "sample").offset, sampleType = "ArgandSpatialRasterSample";
      const uv = sample + arena.api.field(sampleType, "uv").offset;
      return { samplePosition: nativeCellPoint(arena, out + arena.api.field(type, "sample_position").offset),
        sample: { color: readRGBA(arena, sample + arena.api.field(sampleType, "color").offset),
          owner: unsignedNativeField(arena, sample, sampleType, "owner"),
          covered: nativeField(arena, sample, sampleType, "covered") !== 0,
          objectId: unsignedNativeField(arena, sample, sampleType, "object_id"),
          primitiveId: unsignedNativeField(arena, sample, sampleType, "primitive_id"),
          depth: arena.float64(sample + arena.api.field(sampleType, "depth").offset),
          uv: { x: arena.float64(uv), y: arena.float64(uv + 8) } } };
    });
  }

  #modelViewRecord(arena: RawArena, view: ModelViewOptions, keep: (registration: Registration) => void): number {
    requireSpatial(this.runtime);
    const runtime = this.runtime, fail = (code: number) => runtime.failure(code);
    const type = "ArgandModelViewOptions";
    // The node borrows the mesh and every extra array until it is removed or set again.
    const lasting = runtime.raw.openArena();
    let held: { address: number; release(): void } | undefined;
    try {
      held = runtime.spatialMeshes.retainMesh(view.mesh);
      const options = lasting.call("argand_model_view_options", pointerSlot(lasting, held.address));
      const field = (name: string) => options + arena.api.field(type, name).offset;
      const real = (name: string, value: number | undefined) => { if (value !== undefined) lasting.setFloat64(field(name), value); };
      if (view.preferred) writeNativeSize(lasting, field("preferred"), view.preferred);
      if (view.transform) copyNativeValue(lasting, "ArgandSpatialTransform", field("transform"),
        lasting.pointer(transformPointer(lasting, view.transform, fail)));
      for (const [key, name] of [["tint", "tint"], ["background", "background"], ["wire", "wire"]] as const) {
        const color = view[key];
        if (color) setNativeField(lasting, options, type, name, packedColor(color));
      }
      if (view.draw !== undefined) {
        const draw = ["faces", "wire", "facesAndWire", "points"].indexOf(view.draw);
        if (draw < 0) throw fail(1);
        setNativeField(lasting, options, type, "draw", draw);
      }
      if (view.camera) {
        setNativeField(lasting, options, type, "custom_camera", 1);
        copyNativeValue(lasting, "ArgandSpatialCamera", field("camera"), lasting.pointer(cameraPointer(lasting, view.camera.pose)));
        writeProjection(lasting, field("projection"), view.camera.projection, fail);
      }
      if (view.orthographic !== undefined) setNativeField(lasting, options, type, "orthographic", view.orthographic ? 1 : 0);
      real("azimuth", view.azimuth);
      real("elevation", view.elevation);
      real("distance", view.distance);
      real("field_of_view", view.fieldOfView);
      real("turn_per_second", view.turnPerSecond);
      real("point_radius", view.pointRadius);
      if (view.frameUs !== undefined) setNativeField(lasting, options, type, "frame_us", toU64(view.frameUs));
      if (view.light) writeLight(lasting, field("light"), view.light);
      if (view.sample !== undefined) writeSpatialSampleOptions(lasting, field("sample"), view.sample, fail);
      for (const [kind, items] of [["lines", view.lines], ["points", view.points]] as const) {
        if (!items?.length) continue;
        setNativeField(lasting, options, type, kind, geometryArray(lasting, kind, items, fail));
        setNativeField(lasting, options, type, kind === "lines" ? "line_count" : "point_count", items.length);
      }
      if (view.layers !== undefined) setNativeField(lasting, options, type, "layers", toU32(view.layers));
      if (view.mirror) {
        const mirror = field("mirror"), kind = "ArgandModelMirror";
        setRealField(lasting, mirror, kind, "strength", view.mirror.strength);
        if (view.mirror.backdrop) this.#writeNativeNode(lasting, mirror + lasting.api.field(kind, "backdrop").offset,
          this.#handle, this.#validated(view.mirror.backdrop));
      }
      if (view.composite) setNativeField(lasting, options, type, "composite",
        lasting.pointer(compositePointer(lasting, view.composite)));
      let shade: RawCallbacks | undefined;
      if (view.shade) {
        shade = spatialShade(runtime.raw, view.shade, failure => this.callbackFailure(failure.phase, failure.cause),
          "ArgandModelViewOptions.shade");
        setNativeField(lasting, options, type, "shade", shade.function("ArgandModelViewOptions.shade"));
        setNativeField(lasting, options, type, "shade_user", shade.context);
      }
      keep(new Registration(shade, undefined, [], lasting, held.release));
      const record = arena.value(type);
      copyNativeValue(arena, type, record, options);
      return pointerSlot(arena, record);
    } catch (cause) {
      held?.release();
      lasting.close();
      throw cause;
    }
  }

  #optionCallbacks(keep: (registration: Registration) => void): OptionCallbacks {
    return { runtime: this.runtime, host: this.hookHost, keep };
  }

  mountPlot(plot: PlotOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_plot_mount", "options", options, (arena, keep) =>
      [plotOptions(arena, plot, this.#optionCallbacks(keep))]);
  }

  setPlot(node: Node, plot: PlotOptions): void {
    this.#setWithCallbacks("argand_plot_set", "options", node, (arena, keep) =>
      [plotOptions(arena, plot, this.#optionCallbacks(keep))]);
  }

  mountDigits(digits: DigitsOptions, options: MountOptions = {}): Node {
    return this.#mountWithCallbacks("argand_digits_mount", "options", options, (arena, keep) =>
      [digitsOptions(arena, digits, this.#optionCallbacks(keep))]);
  }

  setDigits(node: Node, digits: DigitsOptions): void {
    this.#setWithCallbacks("argand_digits_set", "options", node, (arena, keep) =>
      [digitsOptions(arena, digits, this.#optionCallbacks(keep))]);
  }

  mountParticleEffect(effect: ParticleEffectOptions | ParticleEffect, options: MountOptions = {}): Node {
    return this.#mountStock("argand_particle_effect_mount", options, arena => [particleEffectOptions(arena, effect)]);
  }

  setParticleEffect(node: Node, effect: ParticleEffectOptions | ParticleEffect): void {
    this.withNative(scope => scope.arena.result("argand_particle_effect_set",
      scope.handle(), scope.node(node), particleEffectOptions(scope.arena, effect)));
  }

  mountParticleView(view: ParticleViewOptions = {}, options: MountOptions = {}): Node {
    return this.#mountStock("argand_particle_view_mount", options, arena => [particleViewPointer(arena, view)]);
  }

  setParticleView(node: Node, view: ParticleViewOptions): void {
    this.withNative(scope => {
      const value = particleViewPointer(scope.arena, view);
      scope.arena.result("argand_particle_view_set", scope.handle(), scope.node(node), value);
    });
  }

  mountGraph(graph: Graph, options: MountOptions = {}): Node {
    return this.#mountStock("argand_graph_view_mount", options, arena => {
      requireGraph(this.runtime);
      return [graphViewOptions(this.runtime, arena, graph)];
    });
  }

  #withHostedComponent(component: Component, mount: (id: number) => number): number {
    const id = this.runtime.retain(component, this, failure => this.#failures.push(failure));
    let committed = false;
    try {
      const status = mount(id);
      committed = status === 0;
      return status;
    } finally {
      if (!committed) this.runtime.release(id);
    }
  }

  mountComponent(component: Component, options: MountOptions = {}): Node {
    return this.#mount(options, (tree, slot, generation, out) => {
      const flags = mountFlags(options);
      return this.#withHostedComponent(component, id =>
        this.runtime.native.argand_wasm_tree_mount_component(tree, slot, generation, flags, id, out));
    });
  }

  mountPanelContent(provider: PanelContentProvider, options: MountOptions = {}): Node {
    return this.#mount(options, (tree, slot, generation, out) => {
      const mount = this.runtime.native.argand_wasm_tree_mount_panel_content;
      if (!mount) throw this.runtime.failure(7);
      const { preferred, paint, update, event, dispose } = provider;
      if (typeof paint !== "function" || [update, event, dispose].some(callback =>
        callback !== undefined && typeof callback !== "function")) throw this.runtime.failure(1);
      const columns = toU32(preferred.columns), rows = toU32(preferred.rows), flags = mountFlags(options);
      const callbacks: Component = { paint: paint.bind(provider), update: update?.bind(provider),
        event: event?.bind(provider), dispose: dispose?.bind(provider) };
      return this.#withHostedComponent(callbacks, id =>
        mount(tree, slot, generation, flags, id, columns, rows, update ? 1 : 0, event ? 1 : 0, out));
    });
  }

  setLabel(node: Node, value: Utf8, style: Style = defaultStyle, link: Utf8 = "", letters = 0, keys = false): void {
    if (link.length || letters || keys) {
      this.withNative(scope => scope.arena.result("argand_label_set", scope.handle(), scope.node(node),
        labelOptions(scope.arena, value, style, link, letters, keys)));
      return;
    }
    this.#withTree(tree => this.runtime.withBytes(value, (address, count) => {
      const id = this.#validated(node);
      this.runtime.check(this.runtime.native.argand_wasm_tree_set_label(tree, id.slot, id.generation, address, count,
        packedColor(style.foreground), packedColor(style.background)));
    }));
  }

  setGraph(node: Node, graph: Graph): void {
    this.withNative(scope => {
      requireGraph(this.runtime);
      const id = scope.node(node);
      const options = graphViewOptions(this.runtime, scope.arena, graph);
      scope.arena.result("argand_graph_view_set", scope.handle(), id, options);
    });
  }

  graphHitAt(node: Node, at: Point): GraphHit {
    return this.withNative(scope => {
      requireGraph(this.runtime);
      const arena = scope.arena, out = arena.value("ArgandGraphHit");
      arena.result("argand_graph_view_hit", scope.handle(), scope.node(node), cellPointSlot(arena, at), pointerSlot(arena, out));
      return graphHit(arena, out);
    });
  }

  graphSelection(node: Node): GraphHit {
    return this.withNative(scope => {
      requireGraph(this.runtime);
      const arena = scope.arena, out = arena.value("ArgandGraphHit");
      arena.result("argand_graph_view_selection", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return graphHit(arena, out);
    });
  }

  selectGraph(node: Node, selection: GraphHit): void {
    this.withNative(scope => {
      requireGraph(this.runtime);
      const arena = scope.arena, type = "ArgandGraphHit", value = arena.value(type);
      const kind = graphHitKinds.indexOf(selection.kind);
      if (kind < 0) throw this.runtime.failure(1);
      setNativeField(arena, value, type, "kind", kind);
      setNativeField(arena, value, type, "id", toU64(selection.id));
      arena.result("argand_graph_view_select", scope.handle(), scope.node(node), value);
    });
  }

  withNative<T>(call: (scope: RawTree) => T): T {
    return this.#withNative(call, true);
  }

  #withNative<T>(call: (scope: RawTree) => T, reconcile = false): T {
    return this.#withTree(tree => this.runtime.raw.withArena(arena => {
      const api = arena.api;
      const treeField = api.field("ArgandNodeId", "tree");
      const handle = () => {
        const address = arena.value("pointer");
        arena.setPointer(address, tree);
        return address;
      };
      const node = (value?: Node) => {
        const address = arena.value("ArgandNodeId");
        if (value !== undefined) this.#writeNativeNode(arena, address, tree, this.#validated(value));
        return address;
      };
      const adopt = (address: number) => {
        if (!arena.owns(address, api.size("ArgandNodeId"))) throw this.runtime.failure(2);
        if (arena.pointer(address + treeField.offset) !== tree) throw this.runtime.failure(1);
        const geometry = arena.value("ArgandNodeGeometry");
        const out = arena.value("pointer");
        arena.setPointer(out, geometry);
        arena.result("argand_tree_geometry", handle(), address, out);
        return this.#nodeFromNative(arena, address);
      };
      let value: T;
      try {
        value = call({ arena, handle, node, adopt });
      } catch (cause) {
        const failures = this.#failures;
        this.#failures = [];
        if (failures.length) {
          if (cause instanceof NativeError) throw new CallError(cause, failures);
          throw new AggregateError([cause, new CallError(null, failures)]);
        }
        throw cause;
      }
      this.#finish(0);
      return value;
    }), reconcile);
  }

  remove(node: Node): void {
    this.#withTree(tree => {
      const id = this.#validated(node);
      this.#finish(this.runtime.native.argand_wasm_tree_remove(tree, id.slot, id.generation));
    }, true);
  }

  move(node: Node, newParent?: Node): void {
    this.withNative(scope => scope.arena.result("argand_tree_move", scope.handle(), scope.node(node), scope.node(newParent)));
  }

  invalidate(node: Node, reason: Invalidation): void {
    this.withNative(scope => {
      const type = "ArgandInvalidation";
      const value = scope.arena.value(type);
      scope.arena.setUnsigned(value, scope.arena.api.size(type), BigInt(toU32(invalidationCode[reason])));
      scope.arena.result("argand_tree_invalidate", scope.handle(), scope.node(node), value);
    });
  }

  damage(): Damage {
    return this.withNative(scope => {
      const arena = scope.arena, type = "ArgandDamageView", out = arena.value(type);
      arena.result("argand_tree_damage", scope.handle(), pointerSlot(arena, out));
      const generation = arena.unsigned(out + arena.api.field(type, "generation").offset, 8);
      const reason = damageReasons[nativeField(arena, out, type, "reason")];
      const count = nativeField(arena, out, type, "count");
      const first = arena.pointer(out + arena.api.field(type, "rects").offset), step = arena.api.size("ArgandCellRect");
      const rects: Bounds[] = [];
      for (let i = 0; first && i < count; ++i) rects.push(nativeBounds(arena, first + i * step));
      if (reason === undefined) throw this.runtime.failure(1);
      return { generation, reason, rects };
    });
  }

  geometry(node: Node): Geometry {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandNodeGeometry";
      const out = arena.value(type);
      arena.result("argand_tree_geometry", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return nativeGeometry(scope, out);
    });
  }

  hit(point: Point): Node | undefined {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandCellPoint";
      const position = arena.value(type);
      setNativeField(arena, position, type, "x", toI32(point.x));
      setNativeField(arena, position, type, "y", toI32(point.y));
      const out = arena.value("ArgandNodeId");
      arena.result("argand_tree_hit", scope.handle(), position, pointerSlot(arena, out));
      return nativeNode(scope, out);
    });
  }

  property(node: Node, id: number): PropertyValue {
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("ArgandValue");
      arena.result("argand_tree_property_get", scope.handle(), propertyReference(scope, node, id), pointerSlot(arena, out));
      return propertyOutput(this.runtime, arena, out);
    });
  }

  setProperty(node: Node, id: number, value: PropertyValue): void {
    this.withNative(scope => scope.arena.result("argand_tree_property_set", scope.handle(),
      propertyReference(scope, node, id), propertyInput(scope.arena, value)));
  }

  defineProperties(node: Node, descriptors: readonly PropertyDescriptor[]): void {
    this.#withNative(scope => {
      const arena = scope.arena;
      const entries = Array.from(descriptors);
      const type = "ArgandPropertyInfo";
      const size = arena.api.size(type);
      const declarations = valueArray(arena, type, entries.length);
      const callbacks = new Map<number, PropertyDescriptor>();
      for (const [i, entry] of entries.entries()) {
        const address = declarations + i * size;
        const id = toU32(entry.id);
        const { kind, read, prepare, finish } = entry;
        if (typeof read !== "function" || (prepare !== undefined && typeof prepare !== "function") ||
          (finish !== undefined && typeof finish !== "function") || (prepare && !finish)) throw this.runtime.failure(1);
        setNativeField(arena, address, type, "id", id);
        setNativeField(arena, address, type, "kind", enumCode(this.runtime, propertyKind, kind));
        setNativeField(arena, address, type, "writable", finish ? 1 : 0);
        setNativeField(arena, address, type, "invalidation", enumCode(this.runtime, invalidationCode, entry.invalidation ?? "none"));
        callbacks.set(id, { id, kind, read, prepare, finish });
      }
      const id = scope.node(node);
      const tree = scope.handle();
      const count = sizeSlot(arena, entries.length);
      const data = pointerSlot(arena, declarations);
      const providerType = "ArgandPropertyProvider";
      const provider = arena.value(providerType);
      const nativeProvider = pointerSlot(arena, provider);
      const handler = propertyProvider(this.runtime, callbacks, (phase, cause) => this.callbackFailure(phase, cause));
      try {
        setNativeField(arena, provider, providerType, "context", handler.context);
        setNativeField(arena, provider, providerType, "read", handler.function("ArgandPropertyProviderRead"));
        setNativeField(arena, provider, providerType, "prepare", handler.function("ArgandPropertyProviderPrepare"));
        setNativeField(arena, provider, providerType, "finish", handler.function("ArgandPropertyProviderFinish"));
        setNativeField(arena, provider, providerType, "release", handler.function("ArgandPropertyProviderRelease"));
        arena.result("argand_tree_define_property_provider", tree, id, data, count, nativeProvider);
      } catch (cause) {
        handler.close();
        throw cause;
      }
    });
  }

  properties(node: Node): readonly PropertyInfo[] {
    return this.#withNative(scope => {
      const arena = scope.arena;
      const tree = scope.handle();
      const id = scope.node(node);
      const width = arena.api.size("size_t");
      const count = sizeSlot(arena, 0);
      arena.result("argand_tree_property_count", tree, id, pointerSlot(arena, count));
      const type = "ArgandPropertyInfo";
      const out = arena.value(type);
      const pointer = pointerSlot(arena, out);
      const index = sizeSlot(arena, 0);
      return Array.from({ length: Number(arena.unsigned(count, width)) }, (_, i) => {
        arena.setUnsigned(index, width, BigInt(i));
        arena.result("argand_tree_property_at", tree, id, index, pointer);
        return {
          id: nativeField(arena, out, type, "id"),
          kind: propertyKindNames.get(nativeField(arena, out, type, "kind"))!,
          writable: nativeField(arena, out, type, "writable") !== 0,
          invalidation: propertyInvalidations.get(nativeField(arena, out, type, "invalidation"))!,
        };
      });
    });
  }

  applyProperties(assignments: readonly PropertyAssignment[]): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const entries = Array.from(assignments);
      arena.result("argand_tree_properties_apply", scope.handle(),
        pointerSlot(arena, assignmentArray(scope, entries)), sizeSlot(arena, entries.length));
    });
  }

  captureState(properties: readonly PropertyRef[]): StateSnapshot {
    let snapshot: OwnedStateSnapshot | undefined;
    try {
      return this.#withNative(scope => {
        const arena = scope.arena;
        const entries = Array.from(properties);
        const refs = propertyRefArray(scope, entries);
        const out = arena.value("pointer");
        arena.result("argand_tree_state_capture", scope.handle(), pointerSlot(arena, refs), sizeSlot(arena, entries.length),
          pointerSlot(arena, 0), pointerSlot(arena, out));
        return snapshot = new OwnedStateSnapshot(this.runtime, arena.pointer(out));
      });
    } catch (cause) {
      snapshot?.close();
      throw cause;
    }
  }

  restoreState(properties: readonly PropertyRef[], snapshot: StateSnapshot): void {
    this.#withNative(scope => {
      const arena = scope.arena;
      const entries = Array.from(properties);
      const refs = propertyRefArray(scope, entries);
      OwnedStateSnapshot.use(this.runtime, snapshot, handle =>
        arena.result("argand_tree_state_restore", scope.handle(), pointerSlot(arena, refs), sizeSlot(arena, entries.length),
          pointerSlot(arena, handle)));
    });
  }

  applyStyles(sheets: readonly StyleSheet[], mounts: readonly StyleMount[], targets: readonly PropertyRef[]): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const annotations = Array.from(mounts);
      const properties = Array.from(targets);
      const type = "ArgandStyleMount";
      const size = arena.api.size(type);
      const node = arena.api.field(type, "node").offset;
      const element = arena.api.field(type, "element").offset;
      const nativeMounts = valueArray(arena, type, annotations.length);
      for (const [i, mount] of annotations.entries()) {
        const entry = nativeMounts + i * size;
        copyNativeValue(arena, "ArgandNodeId", entry + node, scope.node(mount.node));
        writeStyleElement(arena, entry + element, mount.element);
      }
      const nativeTargets = propertyRefArray(scope, properties);
      const nativeSheets = arena.value("ArgandStyleSheets");
      withStyleSheets(this.runtime, arena, nativeSheets, sheets, () =>
        arena.result("argand_tree_apply_styles", scope.handle(), nativeSheets, pointerSlot(arena, nativeMounts),
          sizeSlot(arena, annotations.length), pointerSlot(arena, nativeTargets), sizeSlot(arena, properties.length)));
    });
  }

  createBindingGraph(values: readonly BindingValue[], targets: readonly BindingTarget[]): BindingGraph {
    const callbacks: RawCallbacks[] = [];
    let application: RawArena | undefined;
    let handle: number;
    try {
      handle = this.withNative(scope => {
        const arena = scope.arena;
        const sources = Array.from(values);
        const destinations = Array.from(targets);
        const nativeValues = bindingValueArray(scope, sources, compute => {
          const handler = bindingEvaluator(this.runtime, compute, () => {
            if (!application) throw this.runtime.failure(6);
            return application;
          });
          callbacks.push(handler);
          return handler;
        });
        const out = arena.value("pointer");
        arena.result("argand_binding_graph_create", scope.handle(), pointerSlot(arena, nativeValues),
          sizeSlot(arena, sources.length), pointerSlot(arena, bindingTargetArray(scope, destinations)),
          sizeSlot(arena, destinations.length), pointerSlot(arena, out));
        return arena.pointer(out);
      });
    } catch (cause) {
      for (const handler of callbacks) handler.close();
      throw cause;
    }

    return {
      apply: inputs => this.withNative(scope => {
        if (!handle) throw this.runtime.failure(5);
        const arena = scope.arena;
        const type = "ArgandValue";
        const size = arena.api.size(type);
        const provided = Array.from(inputs);
        const data = valueArray(arena, type, provided.length);
        for (const [index, input] of provided.entries()) {
          copyNativeValue(arena, type, data + index * size, propertyInput(arena, input));
        }
        application = arena;
        try {
          arena.result("argand_binding_graph_apply", pointerSlot(arena, handle),
            pointerSlot(arena, data), sizeSlot(arena, provided.length));
        } finally {
          application = undefined;
          for (const handler of callbacks) {
            for (const cause of handler.takeErrors()) this.#failures.push({ phase: "bindingCompute", cause });
          }
        }
      }),
      close: () => {
        if (this.#busy) throw this.runtime.failure(6);
        if (!handle) return;
        this.runtime.raw.withArena(arena => {
          arena.result("argand_binding_graph_destroy", pointerSlot(arena, handle));
          handle = 0;
          for (const handler of callbacks) handler.close();
          callbacks.length = 0;
        });
      },
    };
  }

  configureSchedule(limits: ScheduleLimits): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandScheduleLimits";
      const native = arena.value(type);
      setNativeField(arena, native, type, "batches", toU32(limits.batches));
      setNativeField(arena, native, type, "subscriptions", toU32(limits.subscriptions));
      arena.result("argand_tree_schedule_configure", scope.handle(), native);
    });
  }

  scheduleBatch(owner: Node, deadline: bigint, assignments: readonly PropertyAssignment[]): bigint {
    return this.withNative(scope => {
      const arena = scope.arena;
      const out = arena.value("ArgandScheduleId");
      const entries = Array.from(assignments);
      arena.result("argand_tree_schedule_batch", scope.handle(), scope.node(owner), timeSlot(arena, deadline),
        pointerSlot(arena, assignmentArray(scope, entries)), sizeSlot(arena, entries.length),
        pointerSlot(arena, out));
      return arena.unsigned(out, arena.api.size("ArgandScheduleId"));
    });
  }

  cancelSchedule(id: bigint): void {
    this.#withTree(tree => this.runtime.raw.withArena(arena => {
      const status = arena.call("argand_tree_schedule_cancel", pointerSlot(arena, tree), timeSlot(arena, id));
      const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
      if (code === 0 || code === 5) this.#dropReceiver(id);
      this.runtime.check(code);
    }));
  }

  get nextScheduled(): bigint | undefined {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandDeadline";
      const out = arena.call("argand_tree_schedule_next", scope.handle());
      const { offset, size } = arena.api.field(type, "at");
      return nativeField(arena, out, type, "scheduled") ? arena.unsigned(out + offset, size) : undefined;
    });
  }

  runSchedule(now: bigint, budget: number): ScheduleRun {
    return this.withNative(scope => {
      const arena = scope.arena;
      const type = "ArgandScheduleRun";
      const out = arena.value(type);
      const status = arena.call("argand_tree_schedule_run", scope.handle(), timeSlot(arena, now),
        sizeSlot(arena, budget), pointerSlot(arena, out));
      const { offset, size } = arena.api.field(type, "failed");
      const report = { attempted: nativeField(arena, out, type, "attempted"), failed: arena.unsigned(out + offset, size) };
      const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
      if (code && report.failed) throw new ScheduleError(this.runtime.failure(code), report);
      this.runtime.check(code);
      return report;
    });
  }

  #intentSource(arena: RawArena, address: number): Node | undefined {
    return nativeField(arena, address, "ArgandNodeId", "tree") ? this.#nodeFromNative(arena, address) : undefined;
  }

  subscribeIntent(owner: Node, kind: number, receive: IntentReceiver): bigint {
    return this.#withTree(tree => this.runtime.raw.withArena(arena => {
      if (typeof receive !== "function") throw this.runtime.failure(1);
      const node = this.eventNode(arena, owner);
      const nativeKind = enumSlot(arena, "uint32_t", kind);
      const out = arena.value("ArgandScheduleId");
      const handler = this.runtime.raw.callbacks({
        ArgandIntentReceiver: frame => {
          try {
            const callbackArena = frame.arena;
            const callbackOwner = this.#nodeFromNative(callbackArena, frame.argument(0));
            const intent = readEventIntent(this.runtime, callbackArena, callbackArena.pointer(frame.argument(1)),
              address => this.#intentSource(callbackArena, address));
            this.runtime.withoutComponentContext(() =>
              synchronousCompositionValue(receive(callbackOwner, intent), "Intent receiver must return synchronously"));
          } catch (cause) {
            this.callbackFailure("intentReceive", cause);
          }
          return undefined;
        },
      });
      try {
        arena.result("argand_tree_schedule_subscribe", pointerSlot(arena, tree), node, nativeKind,
          pointerSlot(arena, handler.function("ArgandIntentReceiver")), pointerSlot(arena, handler.context),
          pointerSlot(arena, out));
        const id = arena.unsigned(out, arena.api.size("ArgandScheduleId"));
        this.#receivers.set(id, { owner, handler });
        return id;
      } catch (cause) {
        handler.close();
        throw cause;
      }
    }));
  }

  deliverIntents(budget: number): number {
    return this.#withTree(tree => this.runtime.raw.withArena(arena => {
      const out = sizeSlot(arena, 0);
      arena.result("argand_tree_schedule_deliver", pointerSlot(arena, tree),
        sizeSlot(arena, budget), pointerSlot(arena, out));
      const delivered = Number(arena.unsigned(out, arena.api.size("size_t")));
      const failures = this.#failures;
      this.#failures = [];
      if (failures.length) throw new IntentDeliveryError(delivered, failures);
      return delivered;
    }));
  }

  focusAdvance(reverse = false): void {
    this.withNative(scope => {
      const arena = scope.arena;
      const value = arena.value("_Bool");
      arena.setUnsigned(value, 1, reverse ? 1n : 0n);
      arena.result("argand_tree_focus_advance", scope.handle(), value);
    });
  }

  tick(now: bigint, motion: Motion = "full"): void {
    this.#withTree(tree => this.#finish(this.runtime.native.argand_wasm_tree_tick(tree,
      toU64(now), toU32(motionCode[motion]))));
  }

  get time(): bigint {
    return this.#withTree(tree => BigInt.asUintN(64, this.runtime.native.argand_wasm_tree_time(tree)));
  }

  get nextUpdate(): bigint | undefined {
    return this.#withTree(tree => this.runtime.withBuffer(4, out => {
      const next = this.runtime.native.argand_wasm_tree_next_update(tree, out);
      return this.runtime.view().getUint32(out, true) ? BigInt.asUintN(64, next) : undefined;
    }));
  }

  setFocus(node?: Node): void {
    this.#withTree(tree => {
      const id = node ? this.#validated(node) : { slot: 0, generation: 0 };
      this.#finish(this.runtime.native.argand_wasm_tree_set_focus(tree, id.slot, id.generation));
    });
  }

  get focus(): Node | undefined {
    return this.#withTree(tree => this.runtime.withBuffer(8, out => {
      this.runtime.native.argand_wasm_tree_focus(tree, out);
      return this.#node(this.runtime.view(), out);
    }));
  }

  read(options: ReadingOptions = {}): Reading {
    return this.withNative(scope => readTree(scope.arena, scope.handle(), options,
      address => this.#nodeFromNative(scope.arena, address)));
  }

  setName(node: Node, name: Utf8): void {
    this.withNative(scope => scope.arena.result("argand_tree_set_name", scope.handle(), scope.node(node), scope.arena.byteView(name)));
  }

  name(node: Node): string {
    return this.withNative(scope => {
      const arena = scope.arena, out = arena.value("ArgandByteView");
      arena.result("argand_tree_name", scope.handle(), scope.node(node), pointerSlot(arena, out));
      return readText(arena, out);
    });
  }

  get keysDown(): KeysDown {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readKeysDown(arena, arena.call("argand_tree_keys_down", pointerSlot(arena, tree)))));
  }

  get keyReleases(): boolean {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readTruth(arena, arena.call("argand_tree_key_releases", pointerSlot(arena, tree)))));
  }

  set keyReleases(come: boolean) {
    this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena => {
      return Number(arena.unsigned(arena.call("argand_tree_set_key_releases", pointerSlot(arena, tree), boolSlot(arena, come)), 4));
    })));
  }

  get keyHold(): Required<KeyHold> {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readKeyHold(arena, arena.call("argand_tree_key_hold", pointerSlot(arena, tree)))));
  }

  set keyHold(hold: KeyHold) {
    this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena =>
      Number(arena.unsigned(arena.call("argand_tree_set_key_hold", pointerSlot(arena, tree), keyHoldValue(arena, hold)), 4)))));
  }

  get fingerWheel(): Required<FingerWheel> {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readFingerWheel(arena, arena.call("argand_tree_finger_wheel", pointerSlot(arena, tree)))));
  }

  set fingerWheel(wheel: FingerWheel) {
    this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena =>
      Number(arena.unsigned(arena.call("argand_tree_set_finger_wheel", pointerSlot(arena, tree), fingerWheelValue(arena, wheel)), 4)))));
  }

  letGoKeys(now: bigint): void {
    this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena =>
      Number(arena.unsigned(arena.call("argand_tree_let_go_keys", pointerSlot(arena, tree), timeSlot(arena, now)), 4)))));
  }

  get copied(): string {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readText(arena, arena.call("argand_tree_copied", pointerSlot(arena, tree)))));
  }

  copy(value: Utf8): void {
    this.#withTree(tree => this.runtime.raw.withArena(arena =>
      arena.result("argand_tree_copy", pointerSlot(arena, tree), arena.byteView(value))));
  }

  takesText(): boolean {
    return this.#withTree(tree => this.runtime.raw.withArena(arena =>
      readTruth(arena, arena.call("argand_tree_takes_text", pointerSlot(arena, tree)))));
  }

  setTab(node: Node, use: TabUse): void {
    this.withNative(({ arena, handle, node: slot }) => arena.result("argand_tree_set_tab", handle(), slot(node), tabSlot(arena, use)));
  }

  tab(node: Node): TabUse {
    return this.withNative(({ arena, handle, node: slot }) => {
      const use = arena.call("argand_tree_tab", handle(), slot(node));
      return Number(arena.unsigned(use, arena.api.size("ArgandTabUse"))) as TabUse;
    });
  }

  setFocusReveal(node: Node, reveal?: FocusRevealer): void {
    this.#withCallbacks("focusReveal", (arena, keep) => {
      const fn = arena.value("pointer"), user = arena.value("pointer");
      if (reveal) {
        const made = focusRevealer(this.hookHost, reveal), callbacks = made.callbacks!;
        keep(made);
        arena.setPointer(fn, callbacks.function("ArgandFocusRevealer"));
        arena.setPointer(user, callbacks.context);
      }
      return [fn, user] as const;
    }, (scope, [fn, user]) => {
      scope.arena.result("argand_tree_set_focus_reveal", scope.handle(), scope.node(node), fn, user);
      return node;
    });
  }

  setFocusOptions(options: FocusOptions): void {
    this.withNative(scope => setFocusOptions(scope, options));
  }

  focusOptions(): Required<FocusOptions> {
    return this.withNative(focusOptions);
  }

  focusStop(): FocusedStop | undefined {
    return this.withNative(focusedStop);
  }

  stopAt(at: Point): PressedStop | undefined {
    return this.withNative(scope => stopAt(scope, at));
  }

  takePressedKey(): PressedKey | undefined {
    return this.withNative(({ arena, handle }) => takePressedKey(arena, handle()));
  }

  setFingerSize(cells: Size): void {
    this.withNative(({ arena, handle }) => setFingerSize(arena, handle(), cells));
  }

  fingerSize(): Size {
    return this.withNative(({ arena, handle }) => nativeSize(arena, arena.call("argand_tree_finger_size", handle())));
  }

  focusByKey(): boolean {
    return this.withNative(({ arena, handle }) => readTruth(arena, arena.call("argand_tree_focus_by_key", handle())));
  }

  tabLeaves(reverse = false): boolean {
    return this.withNative(({ arena, handle }) =>
      readTruth(arena, arena.call("argand_tree_tab_leaves", handle(), boolSlot(arena, reverse))));
  }

  focusOutside(): void {
    this.withNative(({ arena, handle }) => arena.result("argand_tree_focus_outside", handle()));
  }

  capture(pointer: bigint): Node | undefined {
    return this.#withTree(tree => this.runtime.withBuffer(8, out => {
      this.runtime.native.argand_wasm_tree_capture(tree, toU64(pointer), out);
      return this.#node(this.runtime.view(), out);
    }));
  }

  dispatch(now: bigint, input: Input, policy: DispatchPolicy = {}): Delivery {
    return this.#withTree(tree => this.runtime.withBuffer(inputBytes, value => {
      const text = storeInput(this.runtime, value, now, input);
      const chords = (policy.reserved ?? []).map(chord => [toU32(chord.code), toU32(chord.modifiers ?? 0)] as const);
      return this.runtime.withBytes(text, (bytes, count) => this.runtime.withBuffer(8 * chords.length, reserved => {
        const entries = this.runtime.view();
        chords.forEach(([key, modifiers], index) => {
          entries.setUint32(reserved + index * 8, key, true);
          entries.setUint32(reserved + index * 8 + 4, modifiers, true);
        });
        return this.runtime.withBuffer(28, out => {
          const status = this.runtime.native.argand_wasm_tree_dispatch(tree, value, bytes, count, reserved,
            chords.length, Number(Boolean(policy.traverseFocus)), Number(Boolean(policy.clipboard)), out);
          const data = this.runtime.view();
          const delivery: Delivery = {
            admitted: data.getUint32(out, true) !== 0,
            target: this.#node(data, out + 4),
            reserved: data.getUint32(out + 12, true) !== 0,
            consumed: data.getUint32(out + 16, true) !== 0,
            textDelivered: data.getUint32(out + 20, true) !== 0,
            copied: data.getUint32(out + 24, true) !== 0,
          };
          try {
            this.#finish(status);
          } catch (cause) {
            throw new DispatchError(cause, delivery);
          }
          return delivery;
        });
      }));
    }));
  }

  peekIntent(): Intent | undefined {
    return this.#withTree(tree => this.runtime.withBuffer(20, out => {
      if (!this.runtime.native.argand_wasm_tree_intent(tree, out)) return undefined;
      const data = this.runtime.view();
      const source = this.#node(data, out);
      const kind = data.getUint32(out + 8, true);
      const bytes = new Uint8Array(data.buffer, data.getUint32(out + 12, true), data.getUint32(out + 16, true));
      return { source, kind, payload: bytes.slice() };
    }));
  }

  peekEventIntent(): EventIntent | undefined {
    return this.#withTree(tree => this.runtime.raw.withArena(arena => {
      const out = arena.value("ArgandEventIntentView");
      const present = arena.call("argand_tree_peek_event_intent", pointerSlot(arena, tree), pointerSlot(arena, out));
      if (!arena.unsigned(present, arena.api.size("_Bool"))) return undefined;
      return readEventIntent(this.runtime, arena, out, address => this.#intentSource(arena, address));
    }));
  }

  popIntent(): void {
    this.#withTree(tree => this.runtime.native.argand_wasm_tree_pop_intent(tree));
  }

  publish(size: Size): void {
    this.#withTree(tree => {
      const status = this.runtime.native.argand_wasm_tree_publish(tree, toU32(size.columns), toU32(size.rows));
      if (status === 0) this.#publication = {};
      this.#finish(status);
    });
  }

  get frame(): Frame | undefined {
    return this.#withTree(tree => {
      if (this.runtime.native.argand_wasm_tree_has_frame(tree) === 0) return undefined;
      const publication = this.#publication;
      const frame = new PublishedFrame(this.runtime, call => this.#withTree(tree => {
        if (this.#publication !== publication) throw this.runtime.failure(5);
        return call(tree);
      }));
      frameSources.set(frame, { owner: this, runtime: this.runtime, publication,
        claim: destination => this.#claimFrame(publication, destination) });
      return frame;
    });
  }

  close(): void {
    if (this.#handle !== 0) {
      this.#withTree(tree => {
        this.runtime.native.argand_wasm_tree_destroy(tree);
        this.#handle = 0;
        for (const [node, resources] of this.#editorViews) this.#dropEditorView(node, resources);
        for (const id of this.#receivers.keys()) this.#dropReceiver(id);
        for (const entry of this.#nodeCallbacks.values()) {
          for (const registration of entry.slots.values()) registration.close();
        }
        this.#nodeCallbacks.clear();
        this.#postProcess?.close();
        this.#postProcess = undefined;
        this.#colorMap?.();
        this.#colorMap = undefined;
        this.#finish(0);
      });
    }
  }
}

/** Send the visible glyphs of a published frame to a line-oriented host. */
export function writeTerminalRows(frame: Frame, write: (row: string, index: number) => void): void {
  const size = frame.size;
  for (let y = 0; y < size.rows; y++) {
    const row: string[] = [];
    for (let x = 0; x < size.columns;) {
      const cell = frame.cell({ x, y });
      row.push(cell.columns ? cell.glyph : " ");
      x += Math.max(1, cell.columns);
    }
    write(row.join(""), y);
  }
}

function hostCallbacks(getRuntime: () => Runtime) {
  return {
    measure(id: number, context: number, minColumns: number, maxColumns: number, columnsBounded: number,
      minRows: number, maxRows: number, rowsBounded: number, out: number): number {
      const runtime = getRuntime();
      return runtime.invoke(id, "measure", (component, borrow) => {
        const measure: Measure = {
          get childCount() {
            borrow();
            return runtime.native.argand_wasm_measure_count(context) >>> 0;
          },
          child(index, limits) {
            borrow();
            return runtime.sizeCall(result => runtime.native.argand_wasm_measure_child(context, toU32(index),
              toU32(limits.columns.min), toU32(limits.columns.max ?? 0), Number(limits.columns.max !== undefined),
              toU32(limits.rows.min), toU32(limits.rows.max ?? 0), Number(limits.rows.max !== undefined), result));
          },
        };
        const limits = {
          columns: { min: minColumns >>> 0, max: columnsBounded ? maxColumns >>> 0 : undefined },
          rows: { min: minRows >>> 0, max: rowsBounded ? maxRows >>> 0 : undefined },
        };
        const preferred = component.measure?.(measure, limits) ?? { columns: limits.columns.min, rows: limits.rows.min };
        const columns = toU32(preferred.columns);
        const rows = toU32(preferred.rows);
        const data = runtime.view();
        data.setUint32(out >>> 0, columns, true);
        data.setUint32((out >>> 0) + 4, rows, true);
      });
    },
    layout(id: number, context: number, columns: number, rows: number): number {
      const runtime = getRuntime();
      return runtime.invoke(id, "layout", (component, borrow) => {
        const layout: Layout = {
          get childCount() {
            borrow();
            return runtime.native.argand_wasm_layout_count(context) >>> 0;
          },
          childSize(index) {
            borrow();
            return runtime.sizeCall(out => runtime.native.argand_wasm_layout_size(context, toU32(index), out));
          },
          placeClipped(index, bounds, clip, depth = 0) {
            borrow();
            runtime.raw.withArena(arena => {
              const layout = pointerSlot(arena, context);
              const child = arena.value("ArgandNodeId");
              const assigned = arena.value("ArgandCellRect"), visible = arena.value("ArgandCellRect");
              const z = arena.value("int32_t");
              writeNativeBounds(arena, assigned, bounds);
              writeNativeBounds(arena, visible, clip);
              arena.setUnsigned(z, arena.api.size("int32_t"), BigInt(toI32(depth)));
              arena.result("argand_layout_child_at", layout, sizeSlot(arena, toU32(index)), pointerSlot(arena, child));
              arena.result("argand_layout_place_clipped", layout, child, assigned, z, visible);
            });
          },
          place(index, bounds, depth = 0) {
            borrow();
            runtime.check(runtime.native.argand_wasm_layout_place(context, toU32(index),
              toI32(bounds.origin.x), toI32(bounds.origin.y), toU32(bounds.size.columns), toU32(bounds.size.rows),
              toI32(depth)));
          },
        };
        component.layout?.(layout, { columns: columns >>> 0, rows: rows >>> 0 });
      });
    },
    update(id: number, now: bigint, elapsed: bigint, motion: number, keys: number, out: number): number {
      const runtime = getRuntime();
      return runtime.invoke(id, "update", component => {
        const reply = component.update?.({ now: BigInt.asUintN(64, now), elapsed: BigInt.asUintN(64, elapsed),
          motion: motion === 0 ? "full" : "reduced",
          keys: keys ? runtime.raw.withArena(arena => readKeysDown(arena, keys)) : noKeysDown });
        const next = reply?.next;
        runtime.native.argand_wasm_update_reply(out, toU32(invalidationCode[reply?.invalidate ?? "none"]),
          Number(next !== undefined), toU64(next ?? 0n));
      });
    },
    paint(id: number, context: number, columns: number, rows: number): number {
      const runtime = getRuntime();
      return runtime.invoke(id, "paint", (component, borrow, owner) => {
        const paint = paintView(runtime, owner, context, borrow);
        component.paint?.(paint, { columns: columns >>> 0, rows: rows >>> 0 });
      });
    },
    event(id: number, context: number, input: number, reply: number, kind: number, at: bigint): number {
      const runtime = getRuntime();
      let staged = 0;
      let stagedCause: unknown;
      const status = runtime.invoke(id, "event", (component, borrow, owner) => {
        let preparing = false;
        const writable = () => {
          borrow();
          if (preparing) throw runtime.failure(6);
        };
        const stage = <T>(call: () => T): T => {
          writable();
          if (staged) throw stagedCause;
          preparing = true;
          try {
            return call();
          } catch (cause) {
            if (cause instanceof NativeError) {
              staged = cause.code;
            } else if (cause instanceof RangeError || cause instanceof TypeError) {
              staged = 1;
            } else {
              staged = 9;
              owner.callbackFailure("event", cause);
            }
            stagedCause = cause;
            throw cause;
          } finally {
            preparing = false;
          }
        };
        const phase = () => runtime.raw.withArena(arena => {
          const result = arena.call("argand_event_phase", pointerSlot(arena, context));
          return Number(arena.unsigned(result, arena.api.size("ArgandEventPhase"))) as EventPhaseValue;
        });
        const observedInput = () => runtime.raw.withArena(arena => readObservedInput(runtime, arena, input));
        const localPosition = () => runtime.withBuffer(8, out => {
          if (!runtime.native.argand_wasm_event_local(context, out)) return undefined;
          const data = runtime.view();
          return { x: data.getInt32(out, true), y: data.getInt32(out + 4, true) };
        });
        const clock = BigInt.asUintN(64, at);
        const ruleScope: EventScope = {
          context,
          observe: () => ({ input: observedInput(), at: clock, phase: phase(), localPosition: localPosition() }),
          node: (arena, node) => owner.eventNode(arena, node),
          fail: (phase, cause) => owner.callbackFailure(phase, cause),
        };
        const event: Event = {
          kind, at: clock,
          get input() { borrow(); return observedInput(); },
          get phase() { borrow(); return phase(); },
          get key() {
            borrow();
            return kind === EventKind.key ? (observedInput() as Extract<Input, { kind: 0 }>).key : undefined;
          },
          get keysDown() {
            borrow();
            return runtime.raw.withArena(arena => readKeysDown(arena, arena.call("argand_event_keys_down", pointerSlot(arena, context))));
          },
          get text() {
            borrow();
            if (kind !== EventKind.text && kind !== EventKind.paste) return undefined;
            return (observedInput() as { text: string }).text;
          },
          get localPosition() { borrow(); return localPosition(); },
          emit(kind, value) {
            stage(() => runtime.withBytes(value, (bytes, count) =>
              runtime.check(runtime.native.argand_wasm_event_emit(context, toU32(kind), bytes, count))));
          },
          emitFields(kind, fields) {
            stage(() => runtime.raw.withArena(arena => {
              const entries = Array.from(fields);
              const nativeKind = enumSlot(arena, "uint32_t", kind);
              const nativeFields = intentFieldArray(arena, entries);
              arena.result("argand_event_emit_fields", pointerSlot(arena, context), nativeKind,
                pointerSlot(arena, nativeFields), sizeSlot(arena, entries.length));
            }));
          },
          copy(value) {
            stage(() => runtime.raw.withArena(arena =>
              arena.result("argand_event_copy", pointerSlot(arena, context), arena.byteView(value))));
          },
          pressKey(key) {
            stage(() => runtime.raw.withArena(arena => {
              const type = "ArgandKeyInput", native = arena.value(type);
              setNativeField(arena, native, type, "key", toU32(key.code));
              setNativeField(arena, native, type, "modifiers", toU32(key.modifiers ?? 0));
              setNativeField(arena, native, type, "state", toU32(key.state ?? 0));
              arena.result("argand_event_press_key", pointerSlot(arena, context), pointerSlot(arena, native));
            }));
          },
          applyRules(rules) {
            return stage(() => applyEventRules(runtime, ruleScope, rules));
          },
          consume() {
            writable();
            runtime.native.argand_wasm_event_consume(reply);
          },
          invalidate(reason = "paint") {
            writable();
            runtime.native.argand_wasm_event_invalidate(reply, toU32(invalidationCode[reason]));
          },
          capture(request, yields = "keeps") {
            writable();
            runtime.native.argand_wasm_event_capture(reply, toU32(captureCode[request]));
            runtime.native.argand_wasm_event_yield(reply, toU32(yieldCode[yields]));
          },
          wakeAt(time) {
            writable();
            runtime.native.argand_wasm_event_wake(reply, time === undefined ? 0 : 1, toU64(time ?? 0n));
          },
          requestFocus() {
            writable();
            const focus = runtime.raw.field("ArgandEventReply", "focus");
            runtime.view().setUint8(reply + focus.offset, 1);
          },
        };
        try {
          component.event?.(event);
        } catch (cause) {
          if (!staged || !Object.is(cause, stagedCause)) throw cause;
        }
      });
      return status || staged;
    },
    dispose(id: number): void {
      const runtime = getRuntime();
      try {
        runtime.invoke(id, "dispose", component => component.dispose?.());
      } finally {
        runtime.release(id);
      }
    },
  };
}

/** The drawing surface of one live paint context, owned by the mounted node. */
function paintView(runtime: Runtime, owner: OwnedTree | undefined, context: number, borrow: () => void,
  host: HookHost | undefined = owner?.hookHost): Paint {
  let preparing = false;
  const writable = () => {
    borrow();
    if (preparing) throw runtime.failure(6);
  };
  const paint: Paint = {
    get clip() {
      writable();
      return runtime.raw.withArena(arena =>
        nativeBounds(arena, arena.call("argand_paint_clip", pointerSlot(arena, context))));
    },
    link(address) {
      writable();
      runtime.raw.withArena(arena => arena.result("argand_paint_link", pointerSlot(arena, context), arena.byteView(address)));
    },
    letters(letters) {
      writable();
      runtime.raw.withArena(arena => arena.result("argand_paint_letters", pointerSlot(arena, context), u32Slot(arena, letters)));
    },
    stop(stop) {
      writable();
      runtime.raw.withArena(arena => arena.result("argand_paint_stop", pointerSlot(arena, context), stopSlot(arena, stop)));
    },
    picture(bounds, picture, paint = {}) {
      writable();
      const failure = (code: number) => runtime.failure(code);
      runtime.raw.withArena(arena => arena.result("argand_paint_picture", pointerSlot(arena, context), boundsSlot(arena, bounds),
        pointerSlot(arena, pictureHandle(runtime.raw, picture, failure)), picturePaint(arena, paint, failure)));
    },
    eraseGlyph(at) {
      writable();
      runtime.raw.withArena(arena =>
        arena.result("argand_paint_erase_glyph", pointerSlot(arena, context), cellPointSlot(arena, at)));
    },
    glyph(at, value, columns, style) {
      writable();
      runtime.withBytes(value, (address, count) => {
        runtime.check(runtime.native.argand_wasm_paint_glyph(context, toI32(at.x), toI32(at.y), address, count,
          toU32(columns), packedColor(style.foreground), packedColor(style.background)));
      });
    },
    fill(bounds, fill) {
      writable();
      runtime.check(runtime.native.argand_wasm_paint_fill(context, toI32(bounds.origin.x), toI32(bounds.origin.y),
        toU32(bounds.size.columns), toU32(bounds.size.rows), packedColor(fill)));
    },
    paintText(at, layout, options) {
      writable();
      preparing = true;
      try {
        runtime.raw.withArena(arena => {
          const position = cellPointSlot(arena, at);
          const settings = textPaintOptions(runtime, arena, options);
          const styles = pointerSlot(arena, arena.value("ArgandTextStyles"));
          borrow();
          OwnedTextLayout.use(runtime, layout, handle =>
            arena.result("argand_paint_styled_text", pointerSlot(arena, context), position,
              pointerSlot(arena, handle), settings, styles));
        });
      } finally {
        preparing = false;
      }
    },
    paintStyledText(at, layout, options, styles) {
      writable();
      preparing = true;
      try {
        runtime.raw.withArena(arena => drawStyledText(runtime, arena, "argand_paint_styled_text",
          pointerSlot(arena, context), at, layout, options, styles, borrow));
      } finally {
        preparing = false;
      }
    },
    paintTextEffect(at, layout, options, effect) {
      writable();
      preparing = true;
      try {
        runtime.raw.withArena(arena =>
          drawTextEffect(runtime, arena, "argand_paint_text_effect", pointerSlot(arena, context),
            at, layout, options, effect, borrow));
      } finally {
        preparing = false;
      }
    },
    drawField(bounds, field, ink, now, motion = "full") {
      writable();
      preparing = true;
      try {
        runtime.raw.withArena(arena => {
          const rect = arena.value("ArgandCellRect");
          writeNativeBounds(arena, rect, bounds);
          const descriptor = fieldPointer(runtime, arena, field);
          const style = fieldInkPointer(arena, ink);
          const at = timeSlot(arena, now);
          const policy = enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion));
          borrow();
          arena.result("argand_field_draw", descriptor, style, pointerSlot(arena, context), rect, at, policy);
        });
      } finally {
        preparing = false;
      }
    },
    drawVisualBranch(options, now, glyph, width, motion = "full") {
      writable();
      preparing = true;
      try {
        runtime.raw.withArena(arena => {
          const spec = visualBranchOptions(arena, options);
          const at = timeSlot(arena, now);
          const policy = enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion));
          const ink = arena.byteView(glyph);
          const glyphWidth = arena.value("ArgandWidthPolicy");
          writeWidthPolicy(arena, glyphWidth, width);
          borrow();
          arena.result("argand_visual_branch_draw", spec, pointerSlot(arena, context), at, policy, ink, glyphWidth);
        });
      } finally {
        preparing = false;
      }
    },
    drawParticles(emitter, now, options = {}, motion = "full") {
      writable();
      const source = particleEmitterSources.get(emitter);
      if (source?.runtime !== runtime) throw runtime.failure(1);
      preparing = true;
      try {
        source.use((arena, native) => {
          const style = particlePaint(arena, options);
          const at = timeSlot(arena, now);
          const policy = enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion));
          borrow();
          arena.result("argand_particle_emitter_draw", native, pointerSlot(arena, context), at, policy,
            pointerSlot(arena, style));
        });
      } finally {
        preparing = false;
      }
    },
    projectPanels(layers) {
      writable();
      preparing = true;
      try {
        if (!owner) throw runtime.failure(7);
        projectPanelLayers(runtime, owner, context, layers);
      } finally {
        preparing = false;
      }
    },
    shade(bounds, shade) {
      writable();
      preparing = true;
      if (!host) throw runtime.failure(7);
      const made = cellShade(host, shade);
      try {
        runtime.raw.withArena(arena => {
          const rect = arena.value("ArgandCellRect");
          writeNativeBounds(arena, rect, bounds);
          borrow();
          arena.result("argand_paint_shade", pointerSlot(arena, context), rect, pointerSlot(arena, made.function),
            pointerSlot(arena, made.context));
        });
      } finally {
        made.registration.close();
        preparing = false;
      }
    },
    get now() {
      writable();
      return runtime.raw.withArena(arena =>
        arena.unsigned(arena.call("argand_paint_time", pointerSlot(arena, context)), 8));
    },
    get motion() {
      writable();
      return runtime.raw.withArena(arena => Number(arena.unsigned(arena.call("argand_paint_motion",
        pointerSlot(arena, context)), arena.api.size("ArgandMotionPolicy"))) === 0 ? "full" : "reduced");
    },
    paintRaster(raster, origin, mode) {
      writable();
      preparing = true;
      try {
        runtime.spatialMeshes.paint(raster, context, origin, mode, borrow);
      } finally {
        preparing = false;
      }
    },
  };
  return paint;
}

/** Instantiate the core SDK with browser-compatible WebAssembly imports. */
export async function loadArgand(source: BufferSource | WebAssembly.Module): Promise<Argand> {
  const module = source instanceof WebAssembly.Module ? source : await WebAssembly.compile(source);
  let memory: WebAssembly.Memory | undefined;
  let runtime: Runtime;
  const imports = {
    argand: {
      ...hostCallbacks(() => runtime),
      raw_callback(token: number, id: number, result: number, args: number, count: number): void {
        runtime.raw.invokeCallback(token, id, result, args, count);
      },
    },
    wasi_snapshot_preview1: {
      random_get(offset: number, length: number): number {
        if (!memory) return 21;
        const address = offset >>> 0;
        const count = length >>> 0;
        if (address + count > memory.buffer.byteLength) return 21;
        if (!globalThis.crypto) return 52;
        const destination = new Uint8Array(memory.buffer, address, count);
        for (let begin = 0; begin < count; begin += 65536) {
          crypto.getRandomValues(destination.subarray(begin, begin + 65536));
        }
        return 0;
      },
    },
  };
  const instance = await WebAssembly.instantiate(module, imports);
  const native = instance.exports as NativeWasm;
  memory = native.memory;
  native._initialize();
  runtime = new Runtime(native);
  const abiVersion = native.argand_wasm_abi_version();
  if (abiVersion !== 3) throw runtime.failure(7);
  const availableComponents: ArgandModule[] = ["argand"];
  if (native.argand_wasm_tree_mount_graph && native.argand_wasm_tree_set_graph) availableComponents.push("graph");
  if (native.argand_wasm_vector_cross && native.argand_wasm_vector_normalize) availableComponents.push("spatial");
  if (native.argand_wasm_water_sample) availableComponents.push("simulation");
  return {
    abiVersion,
    get unicodeVersion() {
      return runtime.raw.withArena(arena => {
        const version = runtime.decodeCString(arena.pointer(arena.call("argand_unicode_version")));
        if (version === null) throw runtime.failure(7);
        return version;
      });
    },
    availableComponents: Object.freeze(availableComponents),
    get raw() { return runtime.raw; },
    spatial: Object.freeze({ ...spatialGeometry(runtime.raw, code => runtime.failure(code)), ...runtime.spatialMeshes.methods,
      ...cameraPoses(runtime.raw, code => runtime.failure(code)), ...spatialGraphs(runtime.raw, code => runtime.failure(code)),
      ...layerRasterBindings(runtime.raw, code => runtime.failure(code), handle => new OwnedOffscreenFrame(runtime, handle)),
      ...backdropBindings(runtime.raw, code => runtime.failure(code), size => createOffscreen(runtime, size), (frame, use) => {
        const claim = frameSources.get(frame)!.claim();
        try {
          use(claim.handle);
        } finally {
          claim.release?.();
        }
      }) }),
    ...twinkleBindings(runtime.raw, code => runtime.failure(code)),
    math: deterministicMath(runtime.raw, code => runtime.failure(code)),
    ...flowSimulation(runtime.raw, code => runtime.failure(code)),
    ...surfaceTransportSimulation(runtime.raw, code => runtime.failure(code)),
    ...bodySimulation(runtime.raw, code => runtime.failure(code)),
    ...cellLayerBindings(runtime.raw, code => runtime.failure(code)),
    ...rowSourceBindings(runtime.raw, code => runtime.failure(code)),
    ...diffBindings(runtime.raw, code => runtime.failure(code)),
    ...terminalBindings(runtime.raw, code => runtime.failure(code)),
    ...assetBindings(runtime.raw, code => runtime.failure(code)),
    ...pictureBindings(runtime.raw, code => runtime.failure(code), imageView),
    ...paletteBindings(runtime.raw, code => runtime.failure(code)),
    ...colorPickerBindings(runtime.raw),
    ...depositBindings(runtime.raw, code => runtime.failure(code),
      (native, failures) => new CallError(native instanceof NativeError ? native : null, failures)),
    createText(value) {
      return createText(runtime, value);
    },
    editorStockKeys() {
      return runtime.raw.withArena(arena => {
        const map = arena.pointer(arena.call("argand_editor_stock_keys"));
        const type = "ArgandEditorKeyMap", bindingType = "ArgandEditorBinding", size = arena.api.size(bindingType);
        const view = arena.read(map, arena.api.size(type));
        const copy = arena.value(type);
        arena.write(copy, view);
        const base = nativeField(arena, copy, type, "bindings"), count = nativeField(arena, copy, type, "count");
        const moves = Object.keys(editorMove) as TextMove[];
        return { bindings: Array.from({ length: count }, (_, index): EditorBinding => {
          const entry = arena.value(bindingType);
          arena.write(entry, arena.read(base + index * size, size));
          const chord = entry + arena.api.field(bindingType, "chord").offset;
          return { chord: { code: nativeField(arena, chord, "ArgandKeyChord", "key"), modifiers: nativeField(arena, chord, "ArgandKeyChord", "modifiers") },
            action: nativeField(arena, entry, bindingType, "action") as EditorBinding["action"],
            move: moves[nativeField(arena, entry, bindingType, "move")], slot: nativeField(arena, entry, bindingType, "slot"),
            extend: nativeField(arena, entry, bindingType, "extend") !== 0, repeat: nativeField(arena, entry, bindingType, "repeat") !== 0 };
        }) };
      });
    },
    createModalEditor(editor, options) {
      return createModalEditor(runtime, editor, options);
    },
    createScene(options) {
      return createScene({ raw: runtime.raw, failure: code => runtime.failure(code),
        sceneError: (code, explanation) => new SceneError(code, (runtime.failure(code) as NativeError).nativeName, explanation),
        callError: (native, failures) => new CallError(native instanceof NativeError ? native : null, failures),
        isolate: call => runtime.withoutComponentContext(call),
        paint: (context, borrow, host) => paintView(runtime, undefined, context, borrow, host),
        frame: (frame, owner, publication, claim) => frameSources.set(frame, { runtime, owner, publication, claim }),
        ownFrame: address => new OwnedOffscreenFrame(runtime, address),
        sceneTrampoline: kind => runtime.native.argand_wasm_scene_op_trampoline(kind) >>> 0,
        sceneOpSize: runtime.native.argand_wasm_scene_op_size() >>> 0 }, options);
    },
    createSceneProject(document) {
      return createSceneProject({ raw: runtime.raw, failure: code => runtime.failure(code),
        sceneError: (code, explanation) => new SceneError(code, (runtime.failure(code) as NativeError).nativeName, explanation),
        ownFrame: address => new OwnedOffscreenFrame(runtime, address),
        prepare: runtime.native.argand_wasm_scene_project_prepare() >>> 0 }, document);
    },
    glyph(value) {
      return runtime.raw.withArena(arena => checkedGlyph(arena, value));
    },
    clipboardKey: key => clipboardKey(runtime.raw, key),
    focusMark: name => focusMark(runtime.raw, name),
    keyHints: text => keyHints(runtime.raw, text),
    keyHintStop: (hint, bounds, section) => keyHintStop(runtime.raw, hint, bounds, section),
    fingerCells: (cell, pixels) => fingerCells(runtime.raw, cell, pixels),
    copyToTerminal(value, write, limit = 0) {
      if (typeof write !== "function") throw runtime.failure(1);
      const { status, bytes } = clipboardSequence(runtime.raw, value, limit);
      if (bytes.length) write(bytes);
      return status;
    },
    glyphRamp(kind) {
      return runtime.raw.withArena(arena => glyphRamp(arena, kind));
    },
    glyphPattern(value, stepUs = 0n) {
      return runtime.raw.withArena(arena => glyphPattern(arena, value, stepUs));
    },
    borderGlyphs(style) {
      return runtime.raw.withArena(arena => borderGlyphs(arena, style));
    },
    defaultControlMarks() {
      return runtime.raw.withArena(arena => defaultControlMarks(arena));
    },
    lineBreaks(value) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandLineBreak";
        return readNativeRows(arena, "argand_line_breaks", type, [pointerSlot(arena, 0), arena.byteView(value)], row =>
          ({ offset: nativeField(arena, row, type, "offset"), mandatory: nativeField(arena, row, type, "mandatory") !== 0 }));
      });
    },
    scriptRuns(value) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandScriptRun";
        const script = arena.api.field(type, "script").offset;
        return readNativeRows(arena, "argand_script_runs", type, [pointerSlot(arena, 0), arena.byteView(value)], row =>
          ({ ...nativeSourceSpan(arena, row, type), script: runtime.decode(row + script, 4) }));
      });
    },
    createBidi(value, direction = "auto") {
      if (!Object.hasOwn(bidiDirection, direction)) throw runtime.failure(1);
      return runtime.raw.withArena(arena => {
        const base = arena.value("ArgandDirection");
        arena.setUnsigned(base, arena.api.size("ArgandDirection"), BigInt(bidiDirection[direction]));
        const out = arena.value("pointer");
        arena.result("argand_bidi_create", pointerSlot(arena, 0), arena.byteView(value), base, pointerSlot(arena, out));
        return new OwnedBidi(runtime, arena.pointer(out));
      });
    },
    measureGlyph(glyph, width) {
      return runtime.raw.withArena(arena => {
        const policy = arena.value("ArgandWidthPolicy");
        writeWidthPolicy(arena, policy, width);
        const type = "ArgandGlyphMetrics";
        const out = arena.value(type);
        arena.result("argand_glyph_measure", arena.byteView(glyph), policy, pointerSlot(arena, out));
        return { presentation: nativeField(arena, out, type, "presentation") as GlyphMetrics["presentation"],
          columns: nativeField(arena, out, type, "columns") };
      });
    },
    createTextLayout(text, options = {}) {
      return createTextLayout(runtime, text, options);
    },
    layoutText(value, options = {}) {
      const text = createText(runtime, value);
      try {
        return createTextLayout(runtime, text, options);
      } finally {
        text.close();
      }
    },
    createStyleSheet(rules) {
      return createStyleSheet(runtime, rules);
    },
    resolveStyle(sheets, subject, property) {
      return resolveStyle(runtime, sheets, subject, property);
    },
    importStateSnapshot(bytes) {
      return importStateSnapshot(runtime, bytes);
    },
    colorFromRGBA(color) {
      return runtime.raw.withArena(arena =>
        readPaintColor(arena, arena.call("argand_color_from_rgba", rgbaSlot(arena, color))));
    },
    colorToRGBA(color, gamut = GamutPolicy.clip) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandRgba");
        arena.result("argand_color_to_rgba", paintColorSlot(arena, color),
          enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    colorToRGBAWith(color, conversion) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandRgbaConversion", settings = arena.value(type), out = arena.value("ArgandRgba");
        setNativeField(arena, settings, type, "gamut", toU32(conversion.gamut ?? GamutPolicy.clip));
        setNativeField(arena, settings, type, "rounding", choiceCode(arena, ["encoded", "linear"], conversion.quantize));
        const steps = toU32(conversion.chromaSteps ?? 0);
        if (steps > 255) throw new RangeError("Expected an unsigned 8-bit integer");
        setNativeField(arena, settings, type, "chroma_steps", steps);
        if (conversion.math) setNativeField(arena, settings, type, "math",
          arena.pointer(mathPointer(arena, conversion.math, code => runtime.failure(code))));
        arena.result("argand_color_to_rgba_with", paintColorSlot(arena, color), settings, pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    convertColor(color, space, gamut = GamutPolicy.clip) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandColor");
        arena.result("argand_color_convert", paintColorSlot(arena, color), enumSlot(arena, "ArgandColorSpace", space),
          enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    mixColor(a, b, progress, interpolation) {
      return runtime.raw.withArena(arena => {
        const spec = arena.value("ArgandColorInterpolation");
        writeColorInterpolation(arena, spec, interpolation);
        const out = arena.value("ArgandColor");
        arena.result("argand_color_mix", paintColorSlot(arena, a), paintColorSlot(arena, b),
          floatSlot(arena, progress), spec, pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    parseBlendMode(name) {
      return parseNativeName(runtime, name, "ArgandBlendMode", "argand_blend_mode_parse") as BlendMode;
    },
    parseCompositeOperator(name) {
      return parseNativeName(runtime, name, "ArgandCompositeOperator", "argand_composite_operator_parse") as CompositeOperator;
    },
    compositeColor(backdrop, source, options) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandColor");
        arena.result("argand_color_composite", paintColorSlot(arena, backdrop), paintColorSlot(arena, source),
          compositePointer(arena, options), pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    applyColorEffects(color, effects) {
      return runtime.raw.withArena(arena => {
        const count = arena.value("size_t");
        arena.setUnsigned(count, arena.api.size("size_t"), BigInt(effects.length));
        return readRGBA(arena, arena.call("argand_rgba_apply_effects", rgbaSlot(arena, color),
          pointerSlot(arena, effectsArray(arena, effects)), count));
      });
    },
    colorEffectsValid(effects) {
      return runtime.raw.withArena(arena => {
        const count = arena.value("size_t");
        arena.setUnsigned(count, arena.api.size("size_t"), BigInt(effects.length));
        const valid = arena.call("argand_color_effects_valid", pointerSlot(arena, effectsArray(arena, effects)), count);
        return arena.unsigned(valid, arena.api.size("_Bool")) !== 0n;
      });
    },
    parseColorEffect(name) {
      return parseNativeName(runtime, name, "ArgandColorEffectKind", "argand_color_effect_parse") as ColorEffectKind;
    },
    compositeRGBA(backdrop, source, options) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandRgba");
        arena.result("argand_rgba_composite", rgbaSlot(arena, backdrop), rgbaSlot(arena, source),
          compositePointer(arena, options), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    lookupPalette(palette, index) {
      return runtime.raw.withArena(arena => {
        const colors = arena.value("ArgandPaletteView");
        writePalette(arena, colors, palette);
        const out = arena.value("ArgandRgba");
        arena.result("argand_palette_lookup", colors, sizeSlot(arena, index), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    nearestPalette(palette, color, gamut = GamutPolicy.clip) {
      return runtime.raw.withArena(arena => {
        const colors = arena.value("ArgandPaletteView");
        writePalette(arena, colors, palette);
        const out = arena.value("size_t");
        arena.result("argand_palette_nearest", colors, paintColorSlot(arena, color), enumSlot(arena, "ArgandGamutPolicy", gamut),
          pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size("size_t")));
      });
    },
    sampleGradient(gradient, coordinate) {
      return runtime.raw.withArena(arena => {
        const stops = arena.value("ArgandGradient");
        writeGradient(arena, stops, gradient);
        const out = arena.value("ArgandColor");
        arena.result("argand_gradient_sample", pointerSlot(arena, stops), floatSlot(arena, coordinate),
          pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    samplePalette(palette, coordinate) {
      return runtime.raw.withArena(arena => {
        const ramp = arena.value("ArgandPaletteRamp");
        writePaletteRamp(arena, ramp, palette);
        const out = arena.value("ArgandColor");
        arena.result("argand_palette_sample", pointerSlot(arena, ramp), floatSlot(arena, coordinate), pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    opticalFalloff(falloff, distance) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("double");
        arena.result("argand_optical_falloff", enumSlot(arena, "ArgandOpticalFalloff", falloff), floatSlot(arena, distance),
          pointerSlot(arena, out));
        return arena.float64(out);
      });
    },
    defaultRippleField() {
      return runtime.raw.withArena(arena => readRippleField(arena, arena.call("argand_ripple_field_default")));
    },
    defaultWaveField() {
      return runtime.raw.withArena(arena => readWaveField(arena, arena.call("argand_wave_field_default")));
    },
    sampleField(field, query) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandFieldSample", out = arena.value(type);
        arena.result("argand_field_sample", fieldPointer(runtime, arena, field), fieldQuerySlot(runtime, arena, query),
          pointerSlot(arena, out));
        return { value: arena.float64(out + arena.api.field(type, "value").offset),
          coverage: arena.float64(out + arena.api.field(type, "coverage").offset) };
      });
    },
    fieldColor(field, ink, query) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandRgba");
        arena.result("argand_field_color", fieldPointer(runtime, arena, field), fieldInkPointer(arena, ink),
          fieldQuerySlot(runtime, arena, query), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    fieldDeadline(field, now, frameIntervalUs, motion = "full") {
      return runtime.raw.withArena(arena => {
        const type = "ArgandDeadline", out = arena.value(type);
        arena.result("argand_field_deadline", fieldPointer(runtime, arena, field), timeSlot(arena, now),
          enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), timeSlot(arena, frameIntervalUs),
          pointerSlot(arena, out));
        const at = arena.api.field(type, "at");
        return nativeField(arena, out, type, "scheduled") ? arena.unsigned(out + at.offset, at.size) : undefined;
      });
    },
    paintCoordinate(field, sample) {
      return runtime.raw.withArena(arena => {
        const descriptor = arena.value("ArgandPaintField");
        writePaintField(arena, descriptor, field);
        const out = arena.value("double");
        arena.result("argand_paint_coordinate", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample),
          pointerSlot(arena, out));
        return arena.float64(out);
      });
    },
    samplePaint(paint, sample) {
      return runtime.raw.withArena(arena => {
        const descriptor = paintSourceAddress(runtime, arena, paint);
        const out = arena.value("ArgandColor");
        arena.result("argand_paint_sample", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample),
          pointerSlot(arena, out));
        return readPaintColor(arena, out);
      });
    },
    samplePaintIndexRGBA(paint, sample, index) {
      return runtime.raw.withArena(arena => {
        const descriptor = paintSourceAddress(runtime, arena, paint);
        const out = arena.value("ArgandRgba"), conversion = arena.value("ArgandRgbaConversion");
        arena.result("argand_paint_sample_index_rgba", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample),
          floatSlot(arena, index), conversion, pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    samplePaintRGBA(paint, sample, gamut = GamutPolicy.clip) {
      return runtime.raw.withArena(arena => {
        const descriptor = paintSourceAddress(runtime, arena, paint);
        const out = arena.value("ArgandRgba");
        arena.result("argand_paint_sample_rgba", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample),
          enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    textPoseMotion(sample, pose, motion) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandTextPose");
        writeTextPose(arena, out, pose);
        arena.result("argand_text_pose_motion", textEffectClock(arena, sample), textMotionSlot(arena, motion),
          pointerSlot(arena, out));
        return readTextPose(arena, out, pose.glyph);
      });
    },
    textPoseNoise(sample, pose, extent, intervalUs, smooth = false) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandTextPose"), axes = arena.value("ArgandPoint");
        writeTextPose(arena, out, pose);
        writeContinuousPoint(arena, axes, extent);
        arena.result("argand_text_pose_noise", textEffectClock(arena, sample), axes, timeSlot(arena, intervalUs),
          boolSlot(arena, smooth), pointerSlot(arena, out));
        return readTextPose(arena, out, pose.glyph);
      });
    },
    createEditor(value, options = {}) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandEditorOptions";
        const nativeOptions = arena.value(type);
        setNativeField(arena, nativeOptions, type, "lines", options.singleLine ? 1 : 0);
        setNativeField(arena, nativeOptions, type, "read_only", options.readOnly ? 1 : 0);
        const editor = arena.value("pointer");
        arena.result("argand_editor_create", pointerSlot(arena, 0), arena.byteView(value),
          pointerSlot(arena, nativeOptions), pointerSlot(arena, editor));
        return new OwnedEditor(runtime, arena.pointer(editor));
      });
    },
    createEditorRegisters(slots) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_editor_registers_create", pointerSlot(arena, 0), sizeSlot(arena, slots), pointerSlot(arena, out));
        return new OwnedEditorRegisters(runtime, arena.pointer(out));
      });
    },
    createTree() {
      return runtime.withBuffer(4, out => {
        runtime.check(native.argand_wasm_tree_create(out));
        return new OwnedTree(runtime, runtime.view().getUint32(out, true));
      });
    },
    resolveScroll(options, viewport, content) {
      return runtime.raw.withArena(arena => {
        const visible = arena.value("ArgandCellSize"), total = arena.value("ArgandCellSize");
        writeNativeSize(arena, visible, viewport);
        writeNativeSize(arena, total, content);
        return nativeSize(arena, arena.call("argand_scroll_resolve", viewportOptions(arena, options), visible, total));
      });
    },
    anchorRect(parent, child, horizontal, vertical, offset) {
      return runtime.raw.withArena(arena => {
        const available = arena.value("ArgandCellSize"), occupied = arena.value("ArgandCellSize");
        writeNativeSize(arena, available, parent);
        writeNativeSize(arena, occupied, child);
        const x = arena.value("ArgandAlign"), y = arena.value("ArgandAlign");
        const size = arena.api.size("ArgandAlign");
        arena.setUnsigned(x, size, BigInt(enumCode(runtime, textAlignCode, horizontal)));
        arena.setUnsigned(y, size, BigInt(enumCode(runtime, textAlignCode, vertical)));
        const out = arena.value("ArgandCellRect");
        arena.result("argand_anchor_rect", available, occupied, x, y, cellPointSlot(arena, offset), pointerSlot(arena, out));
        return nativeBounds(arena, out);
      });
    },
    xterm256Palette() {
      return runtime.raw.withArena(arena => {
        const count = 256, type = "ArgandRgba", size = arena.api.size(type), out = valueArray(arena, type, count);
        arena.result("argand_xterm256_palette", pointerSlot(arena, out), sizeSlot(arena, count));
        return Array.from({ length: count }, (_, index) => readRGBA(arena, out + index * size));
      });
    },
    writeAnsi(frame, now, options, write) {
      writeAnsi(runtime, frame, now, options, write);
    },
    createAnsiDiff: () => ownedAnsiDiff(runtime),
    createFingers: options => new Fingers(runtime.raw, options),
    createInputDecoder(options) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        let address = 0;
        if (options !== undefined) {
          const type = "ArgandInputOptions";
          address = arena.value(type);
          setNativeField(arena, address, type, "escape_delay", toU64(options.escapeDelayUs ?? 25000n));
          setNativeField(arena, address, type, "paste_limit", toU32(options.pasteLimit ?? 1048576));
          setNativeField(arena, address, type, "keyboard", enumCode(runtime, keyboardProtocols, options.keyboard ?? "xterm"));
        }
        arena.result("argand_input_create", pointerSlot(arena, 0), pointerSlot(arena, address), pointerSlot(arena, out));
        return ownedInputDecoder(runtime, arena.pointer(out));
      });
    },
    createCanvas(size) {
      return runtime.raw.withArena(arena => {
        const samples = arena.value("ArgandCellSize"), output = arena.value("pointer");
        writeNativeSize(arena, samples, size);
        arena.result("argand_canvas_create", pointerSlot(arena, 0), samples, pointerSlot(arena, output));
        return ownedCanvas(runtime, arena.pointer(output));
      });
    },
    parseGlyphStyle(name) {
      return glyphStyles[parseNativeName(runtime, name, "ArgandGlyphStyle", "argand_glyph_style_parse")];
    },
    fitCell(samples, grid, glyphs = []) {
      return runtime.raw.withArena(arena => {
        if (samples.length !== grid.columns * grid.rows || samples.length < 1 || samples.length > 32) throw runtime.failure(1);
        const size = arena.value("ArgandCellSize"), sets = arena.value("uint32_t"), out = arena.value("ArgandSampledCell");
        writeNativeSize(arena, size, grid);
        arena.setUnsigned(sets, 4, BigInt(cellGlyphs(glyphs)));
        arena.result("argand_cell_fit", cellSamples(arena, samples), size, sets, pointerSlot(arena, out));
        return sampledCell(runtime, arena, out);
      });
    },
    fitCellFor(samples, grid, options = {}) {
      return runtime.raw.withArena(arena => {
        if (samples.length !== grid.columns * grid.rows || samples.length < 1 || samples.length > 32) throw runtime.failure(1);
        return fitCellFor(arena, samples, grid, options, out => sampledCell(runtime, arena, out));
      });
    },
    cellShape(character, width, height) {
      const scalar = character.codePointAt(0);
      if (scalar === undefined) throw runtime.failure(1);
      return runtime.raw.withArena(arena => {
        const sides = [width, height].map(side => {
          if (!Number.isInteger(side) || side < 0 || side > 0xffffffff) throw runtime.failure(1);
          return u32Slot(arena, side);
        }) as [number, number];
        const drawn = arena.value("_Bool"), ask = (coverage: number, capacity: number) =>
          arena.result("argand_cell_shape", u32Slot(arena, scalar), ...sides, pointerSlot(arena, coverage),
            pointerSlot(arena, capacity), pointerSlot(arena, drawn));
        ask(0, 0);
        if (!arena.read(drawn, 1)[0]) return undefined;
        const coverage = arena.allocate(width * height);
        ask(coverage, width * height);
        return arena.read(coverage, width * height);
      });
    },
    reduceCellSamples(pixels, background, mode, cellRule) {
      return reduceCellSamples(runtime, pixels, background, mode, cellRule);
    },
    createOffscreenFrame(size) {
      return createOffscreen(runtime, size);
    },
    frameFromCells(size, cells) {
      return runtime.raw.withArena(arena => {
        const count = toU32(cells.length), bounds = arena.value("ArgandCellSize"), out = arena.value("pointer");
        writeNativeSize(arena, bounds, size);
        arena.result("argand_frame_from_cells", pointerSlot(arena, 0), bounds,
          contentCells(runtime, arena, cells, count), sizeSlot(arena, count), pointerSlot(arena, out));
        return new OwnedOffscreenFrame(runtime, arena.pointer(out));
      });
    },
    sampleImage(image, u, v, sampling = {}) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("ArgandRgba");
        arena.result("argand_image_sample", imageView(arena, image), imageSampling(arena, sampling),
          floatSlot(arena, u), floatSlot(arena, v), pointerSlot(arena, out));
        return readRGBA(arena, out);
      });
    },
    rasterizeImage(image, extent, options = {}) {
      return runtime.raw.withArena(arena => {
        const bounds = arena.value("ArgandCellSize"), out = arena.value("pointer");
        writeNativeSize(arena, bounds, extent);
        const mode = glyphStyles.indexOf(options.sampling ?? "cell");
        if (mode < 0) throw runtime.failure(1);
        const nativeMode = arena.value("ArgandGlyphStyle");
        arena.setUnsigned(nativeMode, arena.api.size("ArgandGlyphStyle"), BigInt(mode));
        arena.result("argand_image_rasterize", imageView(arena, image), imageSampling(arena, options), bounds,
          nativeMode, ownerSlot(arena, options.owner ?? 0n), pointerSlot(arena, 0), pointerSlot(arena, out));
        return new OwnedOffscreenFrame(runtime, arena.pointer(out));
      });
    },
    sampleVisualBranch(options, now, motion = "full") {
      return runtime.raw.withArena(arena => {
        const type = "ArgandVisualBranchSegment";
        const spec = visualBranchOptions(arena, options);
        const policy = enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion));
        return readNativeRows(arena, "argand_visual_branch_sample", type, [spec, timeSlot(arena, now), policy], address => ({
          id: nativeField(arena, address, type, "id"),
          parentId: nativeField(arena, address, type, "parent_id"),
          start: nativeCellPoint(arena, address + arena.api.field(type, "start").offset),
          end: nativeCellPoint(arena, address + arena.api.field(type, "end").offset),
          color: readRGBA(arena, address + arena.api.field(type, "color").offset),
        }));
      });
    },
    visualBranchDeadline(options, now, motion = "full", frameIntervalUs = 0n) {
      return runtime.raw.withArena(arena => particleDeadline(arena, runtime, visualBranchOptions(arena, options),
        "argand_visual_branch_deadline", now, motion, frameIntervalUs));
    },
    particleEffectRecipe(recipe) {
      return runtime.raw.withArena(arena => readParticleEffect(runtime, arena,
        arena.pointer(particleEffectRecipePointer(arena, recipe))));
    },
    createParticleEffectEmitter(effect) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_particle_effect_emitter_create", pointerSlot(arena, 0),
          authoredParticleEffectPointer(arena, effect, false), pointerSlot(arena, out));
        return ownedParticleEmitter(runtime, arena.pointer(out));
      });
    },
    createParticleEmitter(options = {}) {
      return runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_particle_emitter_create", pointerSlot(arena, 0),
          particleEmitterOptions(arena, options), pointerSlot(arena, out));
        return ownedParticleEmitter(runtime, arena.pointer(out));
      });
    },
    createTimeline(clips, options = {}) {
      const count = toU32(clips.length);
      if (count === 0) throw runtime.failure(1);
      return compileTimeline(runtime, options, (arena, root) => {
        const type = "ArgandTimelineNode";
        const size = arena.api.size(type);
        const children = arena.allocate(count * size);
        const values = Array.from({ length: count }, (_, index) => clips[index]);
        for (const [index, clip] of values.entries()) {
          writeTimelineNode(runtime, arena, children + index * size, {
            kind: "clip", delayUs: clip.delayUs, channel: clip.channel, spanUs: clip.spanUs,
            source: { kind: "tween", tween: clip.tween },
          }, 1);
        }
        const layouts = { sequence: 1, parallel: 2 } as const;
        setNativeField(arena, root, type, "kind", toU32(layouts[options.layout ?? "sequence"]));
        setNativeField(arena, root, type, "data.group.children", children);
        setNativeField(arena, root, type, "data.group.count", count);
      });
    },
    createTimelineTree(root, options = {}) {
      return compileTimeline(runtime, options, (arena, node) => writeTimelineNode(runtime, arena, node, root, 0));
    },
    limitTrackRate(requested, minimum, maximum) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandTrackRate";
        const request = arena.value(type), lower = arena.value(type), upper = arena.value(type), out = arena.value(type);
        writeTrackRate(arena, request, requested);
        writeTrackRate(arena, lower, minimum);
        writeTrackRate(arena, upper, maximum);
        arena.result("argand_track_rate_limit", request, lower, upper, pointerSlot(arena, out));
        return { numerator: nativeField(arena, out, type, "numerator"),
          denominator: nativeField(arena, out, type, "denominator") };
      });
    },
    mapTrackTime(timing, elapsedUs) {
      return runtime.raw.withArena(arena => {
        const native = arena.value("ArgandTrackTime");
        writeTrackTime(arena, native, timing);
        const out = arena.value("ArgandTimeUs");
        arena.result("argand_track_time", pointerSlot(arena, native), timeSlot(arena, elapsedUs), pointerSlot(arena, out));
        return arena.unsigned(out, arena.api.size("ArgandTimeUs"));
      });
    },
    sampleRandomTrack(track, atUs) {
      return runtime.raw.withArena(arena => {
        const native = arena.value("ArgandRandomTrack");
        writeRandomTrack(arena, native, track);
        const out = arena.value("double");
        arena.result("argand_random_track_sample", pointerSlot(arena, native), timeSlot(arena, atUs), pointerSlot(arena, out));
        return arena.float64(out);
      });
    },
    scheduleTrack(schedule, rank, item, spanUs) {
      return runtime.raw.withArena(arena => {
        const native = arena.value("ArgandTrackSchedule");
        writeTrackSchedule(arena, native, schedule);
        const out = arena.value("ArgandTrackSlot");
        arena.result("argand_track_schedule", pointerSlot(arena, native), timeSlot(arena, rank),
          timeSlot(arena, item), timeSlot(arena, spanUs), pointerSlot(arena, out));
        const delay = arena.api.field("ArgandTrackSlot", "delay_us"), span = arena.api.field("ArgandTrackSlot", "span_us");
        return { delayUs: arena.unsigned(out + delay.offset, delay.size), spanUs: arena.unsigned(out + span.offset, span.size) };
      });
    },
    ease(easing, progress) {
      return runtime.raw.withArena(arena => {
        const mode = arena.value("ArgandEasing");
        arena.setUnsigned(mode, arena.api.size("ArgandEasing"), BigInt(toU32(easing)));
        const out = arena.value("double");
        animationCall(runtime, arena, "argand_ease", mode, floatSlot(arena, progress), pointerSlot(arena, out));
        return arena.float64(out);
      });
    },
    sampleTween(tween, elapsedUs) {
      const sample = native.argand_wasm_tween_sample;
      if (!sample) throw runtime.failure(7);
      const { from, to } = tween;
      if (!Number.isFinite(from) || !Number.isFinite(to)) throw runtime.failure(1);
      const duration = toU64(tween.durationUs);
      const delay = toU64(tween.delayUs ?? 0n);
      const easing = toU32(tween.easing ?? Easing.linear);
      const repeat = toU32(tween.repeat ?? Repeat.once);
      const elapsed = toU64(elapsedUs);
      return runtime.withBuffer(32, out => {
        runtime.check(sample(from, to, duration, delay, easing, repeat, elapsed, out));
        const data = runtime.view();
        return {
          value: data.getFloat64(out, true),
          progress: data.getFloat64(out + 8, true),
          iteration: data.getBigUint64(out + 16, true),
          phase: data.getInt32(out + 24, true) as AnimationSample["phase"],
          direction: data.getInt32(out + 28, true) as AnimationSample["direction"],
        };
      });
    },
    sampleKeyframes(track, elapsedUs) {
      return runtime.raw.withArena(arena => {
        const nativeTrack = arena.value("ArgandKeyframeTrack");
        writeKeyframeTrack(arena, nativeTrack, track);
        const sample = "ArgandAnimationSample";
        const out = arena.value(sample);
        animationCall(runtime, arena, "argand_keyframes_sample", pointerSlot(arena, nativeTrack),
          timeSlot(arena, elapsedUs), pointerSlot(arena, out));
        const iteration = arena.api.field(sample, "iteration");
        return {
          value: arena.float64(out + arena.api.field(sample, "value").offset),
          progress: arena.float64(out + arena.api.field(sample, "progress").offset),
          iteration: arena.unsigned(out + iteration.offset, iteration.size),
          phase: nativeField(arena, out, sample, "phase") as AnimationSample["phase"],
          direction: nativeField(arena, out, sample, "direction", true) as AnimationSample["direction"],
        };
      });
    },
    createPlayback(nowUs) {
      return withAnimationValue(runtime, "ArgandPlayback", undefined, (arena, value, pointer) => {
        animationCall(runtime, arena, "argand_playback_init", pointer, timeSlot(arena, nowUs));
        return playbackFromNative(runtime, arena, value);
      });
    },
    createSpring({ tuning, value, velocity = 0, target, startUs }) {
      return withAnimationValue(runtime, "ArgandSpring", undefined, (arena, spring, pointer) => {
        const type = "ArgandSpringTuning";
        const settings = arena.value(type);
        setNativeField(arena, settings, type, "response_us", toU64(tuning.responseUs));
        arena.setFloat64(settings + arena.api.field(type, "position_tolerance").offset, tuning.positionTolerance);
        arena.setFloat64(settings + arena.api.field(type, "velocity_tolerance").offset, tuning.velocityTolerance);
        animationCall(runtime, arena, "argand_spring_init", pointer, settings, floatSlot(arena, value),
          floatSlot(arena, velocity), floatSlot(arena, target), timeSlot(arena, startUs));
        return springFromNative(runtime, arena, spring);
      });
    },
    pathLength(path) {
      return runtime.raw.withArena(arena => {
        const native = nativePath(arena, path);
        const out = arena.value("double");
        animationCall(runtime, arena, "argand_path_length", pointerSlot(arena, native), pointerSlot(arena, out));
        return arena.float64(out);
      });
    },
    samplePath(path, distance) {
      return runtime.raw.withArena(arena => {
        const native = nativePath(arena, path);
        const type = "ArgandPathSample";
        const out = arena.value(type);
        animationCall(runtime, arena, "argand_path_sample", pointerSlot(arena, native), floatSlot(arena, distance),
          pointerSlot(arena, out));
        return {
          position: readContinuousPoint(arena, out + arena.api.field(type, "position").offset),
          tangent: readContinuousPoint(arena, out + arena.api.field(type, "tangent").offset),
          distance: arena.float64(out + arena.api.field(type, "distance").offset),
          length: arena.float64(out + arena.api.field(type, "length").offset),
        };
      });
    },
    projectPanelPoint(pose, point) {
      return runtime.raw.withArena(arena => {
        const native = arena.value("ArgandPanelPose");
        writePanelPose(arena, native, pose);
        const input = arena.value("ArgandPoint"), out = arena.value("ArgandPoint");
        writeContinuousPoint(arena, input, point);
        arena.result("argand_panel_project_point", pointerSlot(arena, native), input, pointerSlot(arena, out));
        return readContinuousPoint(arena, out);
      });
    },
    samplePanelPose(transition, elapsedUs, motion = "full") {
      return runtime.raw.withArena(arena => {
        const type = "ArgandPanelTransition";
        const native = arena.value(type);
        writePanelPose(arena, native + arena.api.field(type, "from").offset, transition.from);
        writePanelPose(arena, native + arena.api.field(type, "to").offset, transition.to);
        setNativeField(arena, native, type, "delay_us", toU64(transition.delayUs ?? 0n));
        setNativeField(arena, native, type, "duration_us", toU64(transition.durationUs));
        setNativeField(arena, native, type, "easing", toU32(transition.easing ?? Easing.linear));
        const policy = arena.value("ArgandMotionPolicy");
        arena.setUnsigned(policy, arena.api.size("ArgandMotionPolicy"), BigInt(toU32(motionCode[motion])));
        const out = arena.value("ArgandPanelPose");
        arena.result("argand_panel_pose_at", pointerSlot(arena, native), timeSlot(arena, elapsedUs), policy,
          pointerSlot(arena, out));
        return readPanelPose(arena, out);
      });
    },
    projectPlot(view, point) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandPlotViewport";
        const viewport = arena.value(type);
        writePlotBounds(arena, viewport + arena.api.field(type, "domain").offset, view.domain);
        writeNativeBounds(arena, viewport + arena.api.field(type, "cells").offset, view.cells);
        arena.setFloat64(viewport + arena.api.field(type, "cell_aspect").offset, view.cellAspect ?? 0);
        setNativeField(arena, viewport, type, "equal_units", view.equalUnits ? 1 : 0);
        const input = arena.value("ArgandPoint"), out = arena.value("ArgandPoint");
        writeContinuousPoint(arena, input, point);
        arena.result("argand_plot_project", pointerSlot(arena, viewport), input, pointerSlot(arena, out));
        return readContinuousPoint(arena, out);
      });
    },
    clipPlotSegment(domain, segment) {
      return runtime.raw.withArena(arena => {
        const bounds = arena.value("ArgandPlotBounds");
        const first = arena.value("ArgandPoint"), last = arena.value("ArgandPoint");
        const visible = arena.value("_Bool");
        const outFirst = arena.value("ArgandPoint"), outLast = arena.value("ArgandPoint");
        writePlotBounds(arena, bounds, domain);
        writeContinuousPoint(arena, first, segment.first);
        writeContinuousPoint(arena, last, segment.last);
        arena.result("argand_plot_clip_segment", bounds, first, last, pointerSlot(arena, visible),
          pointerSlot(arena, outFirst), pointerSlot(arena, outLast));
        return arena.unsigned(visible, arena.api.size("_Bool")) === 0n ? undefined :
          { first: readContinuousPoint(arena, outFirst), last: readContinuousPoint(arena, outLast) };
      });
    },
    decodeMenuIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView";
        const native = arena.value(type), out = arena.value("ArgandMenuChosen");
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_menu_chosen_decode", native, pointerSlot(arena, out));
        const id = arena.api.field("ArgandMenuChosen", "id");
        return { id: arena.unsigned(out + id.offset, id.size), index: nativeField(arena, out, "ArgandMenuChosen", "index") };
      });
    },
    decodeTabsIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView";
        const native = arena.value(type), out = arena.value("size_t");
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_tabs_selected_decode", native, pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size("size_t")));
      });
    },
    decodePagesIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView";
        const native = arena.value(type), out = arena.value("size_t");
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_pages_chosen_decode", native, pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size("size_t")));
      });
    },
    decodeBreadcrumbIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView";
        const native = arena.value(type), out = arena.value("size_t");
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_breadcrumb_chosen_decode", native, pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size("size_t")));
      });
    },
    decodeAccordionIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView", toggled = "ArgandAccordionToggled";
        const native = arena.value(type), out = arena.value(toggled);
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_accordion_toggled_decode", native, pointerSlot(arena, out));
        return { index: nativeField(arena, out, toggled, "index"), open: nativeField(arena, out, toggled, "open") !== 0 };
      });
    },
    decodeSliderIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView", change = "ArgandSliderChange";
        const native = arena.value(type), out = arena.value(change);
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_slider_change_decode", native, pointerSlot(arena, out));
        return { value: arena.float64(out + arena.api.field(change, "value").offset),
          high: arena.float64(out + arena.api.field(change, "high").offset), thumb: nativeField(arena, out, change, "thumb"),
          done: nativeField(arena, out, change, "done") !== 0 };
      });
    },    decodeSplitIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView", move = "ArgandSplitMove";
        const native = arena.value(type), out = arena.value(move);
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_split_move_decode", native, pointerSlot(arena, out));
        return { edge: nativeField(arena, out, move, "edge"), at: nativeField(arena, out, move, "at"),
          done: nativeField(arena, out, move, "done") !== 0 };
      });
    },

    place(anchor, columns, rows, area, wanted = "below", align = "start") {
      return runtime.raw.withArena(arena => {
        const rect = (r: CellRect) => {
          const at = arena.value("ArgandCellRect");
          const origin = arena.api.field("ArgandCellRect", "origin").offset, size = arena.api.field("ArgandCellRect", "size").offset;
          setNativeField(arena, at + origin, "ArgandCellPoint", "x", r.x | 0);
          setNativeField(arena, at + origin, "ArgandCellPoint", "y", r.y | 0);
          setNativeField(arena, at + size, "ArgandCellSize", "columns", toU32(r.columns));
          setNativeField(arena, at + size, "ArgandCellSize", "rows", toU32(r.rows));
          return at;
        };
        const size = arena.value("ArgandCellSize");
        setNativeField(arena, size, "ArgandCellSize", "columns", toU32(columns));
        setNativeField(arena, size, "ArgandCellSize", "rows", toU32(rows));
        const out = arena.value("ArgandPlaced");
        const choice = (type: string, index: number) => {
          const at = arena.value(type);
          arena.setUnsigned(at, arena.api.size(type), BigInt(index < 0 ? 0xffffffff : index));
          return at;
        };
        arena.result("argand_place", rect(anchor), size, rect(area), choice("ArgandPlaceSide", placeSides.indexOf(wanted)),
          choice("ArgandAlign", placeAligns.indexOf(align)), pointerSlot(arena, out));
        const at = out + arena.api.field("ArgandPlaced", "rect").offset;
        const origin = at + arena.api.field("ArgandCellRect", "origin").offset, extent = at + arena.api.field("ArgandCellRect", "size").offset;
        return {
          rect: { x: nativeField(arena, origin, "ArgandCellPoint", "x", true), y: nativeField(arena, origin, "ArgandCellPoint", "y", true),
            columns: nativeField(arena, extent, "ArgandCellSize", "columns"), rows: nativeField(arena, extent, "ArgandCellSize", "rows") },
          side: placeSides[nativeField(arena, out, "ArgandPlaced", "side")],
          moved: nativeField(arena, out, "ArgandPlaced", "moved") !== 0,
          smaller: nativeField(arena, out, "ArgandPlaced", "smaller") !== 0,
        };
      });
    },
    decodeControlIntent(intent) {
      return runtime.raw.withArena(arena => {
        const type = "ArgandIntentView";
        const native = arena.value(type), out = arena.value("ArgandControlEvent");
        setNativeField(arena, native, type, "kind", toU32(intent.kind));
        const payload = arena.api.field(type, "payload");
        arena.write(native + payload.offset, arena.read(arena.byteView(intent.payload), payload.size));
        arena.result("argand_control_event_decode", native, pointerSlot(arena, out));
        const value = arena.api.field("ArgandControlEvent", "value");
        return { kind: nativeField(arena, out, "ArgandControlEvent", "kind") as ControlEvent["kind"],
          value: arena.unsigned(out + value.offset, value.size) };
      });
    },
    layoutGraph(graph) {
      return graphSnapshot(runtime, graph);
    },
    decodeGraphIntent(intent) {
      requireGraph(runtime);
      if (intent?.kind !== GraphSelectionIntent || intent.payloadKind !== "fields") throw runtime.failure(1);
      const entries = intent.fields;
      if (entries.length !== 2) throw runtime.failure(1);
      const fields = Array.from({ length: 2 }, (_, index) => {
        const { id, value } = entries[index];
        if (value.kind !== "unsigned") throw runtime.failure(1);
        return { id, value: { kind: "unsigned", value: value.value } } as const;
      });
      return runtime.raw.withArena(arena => {
        const type = "ArgandEventIntentView", native = arena.value(type), out = arena.value("ArgandGraphHit");
        const view = native + arena.api.field(type, "intent").offset;
        setNativeField(arena, view, "ArgandIntentView", "kind", GraphSelectionIntent);
        setNativeField(arena, native, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS")!);
        setNativeField(arena, native, type, "fields", intentFieldArray(arena, fields));
        setNativeField(arena, native, type, "field_count", fields.length);
        arena.result("argand_graph_event_decode", native, pointerSlot(arena, out));
        return graphHit(arena, out);
      });
    },
    decodeTableIntent: intent => runtime.raw.withArena(arena => {
      const type = "ArgandTableEvent", out = arena.value(type);
      arena.result("argand_table_event_decode", eventIntentInput(arena, intent), pointerSlot(arena, out));
      const field = (name: string) => nativeField(arena, out, type, name);
      return { kind: tableEvents[field("kind")], index: field("index"), order: tableOrders[field("order")],
        column: field("column"), width: field("width") };
    }),
    decodeLanesIntent: intent => runtime.raw.withArena(arena => lanesEvent(arena, eventIntentInput(arena, intent))),
    decodeDiffIntent: intent => runtime.raw.withArena(arena => diffEvent(arena, eventIntentInput(arena, intent))),
    decodeTerminalIntent: intent => runtime.raw.withArena(arena => terminalEvent(arena, eventIntentInput(arena, intent))),
    decodeNotificationIntent(intent) {
      if (intent.kind !== NotificationIntentKind || intent.payloadKind !== "fields") throw runtime.failure(1);
      const entries = intent.fields;
      if (entries.length !== 3) throw runtime.failure(1);
      const fields = Array.from({ length: 3 }, (_, index) => {
        const { id, value } = entries[index];
        if (value.kind !== "unsigned") throw runtime.failure(1);
        return { id, value: { kind: "unsigned", value: value.value } } as const;
      });
      return runtime.raw.withArena(arena => {
        const type = "ArgandEventIntentView", resultType = "ArgandNotificationEvent";
        const native = arena.value(type), out = arena.value(resultType);
        const view = native + arena.api.field(type, "intent").offset;
        setNativeField(arena, view, "ArgandIntentView", "kind", NotificationIntentKind);
        setNativeField(arena, native, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS")!);
        setNativeField(arena, native, type, "fields", intentFieldArray(arena, fields));
        setNativeField(arena, native, type, "field_count", fields.length);
        arena.result("argand_notification_event_decode", native, pointerSlot(arena, out));
        return { kind: nativeField(arena, out, resultType, "kind") as NotificationEventKind,
          notification: unsignedNativeField(arena, out, resultType, "notification"),
          action: unsignedNativeField(arena, out, resultType, "action") };
      });
    },
    crossVector(left, right) {
      const cross = native.argand_wasm_vector_cross;
      if (!cross) throw runtime.failure(7);
      return runtime.withBuffer(24, out => {
        runtime.check(cross(left.x, left.y, left.z, right.x, right.y, right.z, out));
        return vectorAt(runtime.view(), out);
      });
    },
    normalizeVector(vector) {
      const normalize = native.argand_wasm_vector_normalize;
      if (!normalize) throw runtime.failure(7);
      return runtime.withBuffer(24, out => {
        runtime.check(normalize(vector.x, vector.y, vector.z, out));
        return vectorAt(runtime.view(), out);
      });
    },
    sampleWater(waves, x, z, seconds) {
      const sample = native.argand_wasm_water_sample;
      if (!sample) throw runtime.failure(7);
      const count = toU32(waves.length);
      if (count > 32) throw runtime.failure(2);
      const values = Array.from({ length: count }, (_, index) => {
        const { amplitude, cyclesPerX, cyclesPerZ, cyclesPerSecond, phase } = waves[index];
        return [amplitude, cyclesPerX, cyclesPerZ, cyclesPerSecond, phase];
      });
      return runtime.withBuffer(40 * count + 64, address => {
        const input = runtime.view();
        for (const [index, wave] of values.entries()) {
          wave.forEach((value, field) => input.setFloat64(address + 40 * index + 8 * field, value, true));
        }
        const out = address + 40 * count;
        runtime.check(sample(count ? address : 0, count, x, z, seconds, out));
        const data = runtime.view();
        return {
          height: data.getFloat64(out, true),
          gradientX: data.getFloat64(out + 8, true),
          gradientZ: data.getFloat64(out + 16, true),
          normal: vectorAt(data, out + 24),
          verticalVelocity: data.getFloat64(out + 48, true),
          laplacian: data.getFloat64(out + 56, true),
        };
      });
    },
    sampleFlowSection(section, rate) {
      if (!native.argand_wasm_water_sample) throw runtime.failure(7);
      return runtime.raw.withArena(arena => {
        const type = "ArgandFlowSection";
        const input = arena.value(type);
        arena.setFloat64(input + arena.api.field(type, "width").offset, section.width);
        arena.setFloat64(input + arena.api.field(type, "speed").offset, section.speed);
        arena.setFloat64(input + arena.api.field(type, "maximum_depth").offset, section.maximumDepth);
        const sample = "ArgandFlowSectionSample";
        const out = arena.value(sample);
        arena.result("argand_flow_section_sample", pointerSlot(arena, input), floatSlot(arena, rate), pointerSlot(arena, out));
        return { depth: arena.float64(out + arena.api.field(sample, "depth").offset),
          carriedRate: arena.float64(out + arena.api.field(sample, "carried_rate").offset),
          excessRate: arena.float64(out + arena.api.field(sample, "excess_rate").offset) };
      });
    },
    exchangeHeat(stores, conductance, elapsedUs) {
      if (!native.argand_wasm_water_sample) throw runtime.failure(7);
      return runtime.raw.withArena(arena => {
        const type = "ArgandThermalPair";
        const input = arena.value(type);
        const first = arena.api.field(type, "first").offset;
        const second = arena.api.field(type, "second").offset;
        for (const [offset, store] of [[first, stores.first], [second, stores.second]] as const) {
          arena.setFloat64(input + offset + arena.api.field("ArgandThermalStore", "heat_capacity").offset, store.heatCapacity);
          arena.setFloat64(input + offset + arena.api.field("ArgandThermalStore", "energy").offset, store.energy);
        }
        const elapsed = arena.value("ArgandTimeUs");
        arena.setUnsigned(elapsed, arena.api.size("ArgandTimeUs"), toU64(elapsedUs));
        const out = arena.value(type);
        arena.result("argand_thermal_exchange", pointerSlot(arena, input), floatSlot(arena, conductance),
          elapsed, pointerSlot(arena, out));
        return { first: thermalStore(arena, out + first), second: thermalStore(arena, out + second) };
      });
    },
  };
}
