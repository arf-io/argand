import { RawAPI, type RawArena } from "./raw.js";
import { type FrameColorMap, type LentFrame } from "./hooks.js";
export type { FrameColor, FrameColorMap, LentFrame } from "./hooks.js";
import { type CellShade, type HookPhase, type PaintHook, type SurfaceTap } from "./hooks.js";
export type { PaintBlendCell, PaintBlendResult, PaintCell, PaintCellChange, PaintFillCell, PaintFillChange, CellShade, PaintHook, ShadeCell, ShadeSample, SurfaceTap, SurfaceTapBlend, SurfaceTapFill, SurfaceTapGlyph } from "./hooks.js";
import { type MixRounding, type MixRules } from "./charts.js";
import { type CellRule, type DigitsCellFace, type DigitsInk, type LineRule, type PlotGround, type PlotInk, type SampleAverage } from "./charts.js";
export type { CellRule, DigitsCellFace, DigitsInk, DigitsSegment, Flatten, LineRule, MixRounding, MixRules, PlotGround, PlotInk, PlotInkAt, SampleAverage } from "./charts.js";
import { type Scene, type SceneOptions } from "./scene.js";
export type { Scene, SceneArg, SceneArgs, SceneCallback, SceneContext, SceneFeedOptions, SceneFeeds, SceneField, SceneFieldType, SceneDispatchPolicy, SceneInput, SceneNativeScope, SceneOp, SceneOptions, PackLimits } from "./scene.js";
export type { ModelPicture, ShaderFrame, ShaderPainter } from "./painter.js";
import { type CellLayers } from "./cell_layer.js";
export type { CellCompositeOptions, CellLayer, CellLayers, LayerCell } from "./cell_layer.js";
import { type CameraPoses, type DeterministicMath, type MathSource } from "./math.js";
export type { CameraPose, CameraPoses, DeterministicMath, FlightPlan, FlightStep, MathSource } from "./math.js";
import { type Twinkles } from "./twinkle.js";
export type { CellStar, CellStars, Twinkle, TwinkleLevel, TwinkleShape, Twinkles } from "./twinkle.js";
import { type BackdropOptions, type Backdrops } from "./backdrop.js";
export type { BackdropLayer, BackdropOptions, BackdropView, Backdrops, CellStarsLayer, StarDrift, StarLayer, StarStyle } from "./backdrop.js";
import { type Assets, type CellArt, type CellArtOptions } from "./assets.js";
export type { AnsiArtOptions, ArtCell, Assets, CellArt, CellArtOptions, NamedPalette } from "./assets.js";
import { type ColorMap, type GlyphStyle, type Palettes } from "./palettes.js";
export { glyphStyles, pageRoles } from "./palettes.js";
export type { ColorMap, GlyphStyle, PagePalette, PageRole, Palettes } from "./palettes.js";
import { type ColorPickerOptions, type ColorPickers } from "./color_picker.js";
export { ColorPickerIntent, colorPickerWords } from "./color_picker.js";
export type { ColorChannel, ColorPickerChange, ColorPickerEvent, ColorPickerForm, ColorPickerOptions, ColorPickerPart, ColorPickers, ColorPickerWord, PaletteSet } from "./color_picker.js";
import { type SpatialGraphs } from "./graph3d.js";
export type { SpatialGraphEdge, SpatialGraphLayout, SpatialGraphLayoutOptions, SpatialGraphNode, SpatialGraphPlacement, SpatialGraphs } from "./graph3d.js";
import { type LayerRasters } from "./layer_raster.js";
export type { LayerCamera, LayerFragment, LayerInk, LayerRaster, LayerRasterOptions, LayerRasters, LayerTag } from "./layer_raster.js";
import { type DepositStores } from "./deposits.js";
export type { Deposit, DepositRules, Deposits, DepositShape, DepositsOptions, DepositStores, DepositTile, StoredDeposit } from "./deposits.js";
import { type SimulationViewOptions } from "./simulation_view.js";
export type { SimCamera, SimTriangle, SimulationOptions, SimulationViewOptions } from "./simulation_view.js";
import { type InputEffect, type ModalEditorOptions, type PromptLook } from "./prompt.js";
export type { CaretChange, CaretOptions, CaretShape, CaretState, InputEffect, InputEffectOptions, ModalBinding, ModalEditorOptions, ModalMode, PromptLabel, PromptLook } from "./prompt.js";
import type { HostEvent } from "./native.js";
export type { HostEvent } from "./native.js";
export type { BorderGlyphs, BorderGlyphSet, BorderStyle, ControlMarks, Glyph, GlyphPattern, GlyphRamp, GlyphRampKind } from "./skin.js";
import { type BorderGlyphs, type BorderGlyphSet, type BorderStyle, type ControlMarks, type Glyph, type GlyphPattern, type GlyphRamp, type GlyphRampKind } from "./skin.js";
import { type SpatialGeometry } from "./spatial.js";
import { type SpatialCellSampling, type SpatialCellHit, type SpatialLight, type SpatialLines, type SpatialMesh, type SpatialMeshes, type SpatialPoints, type SpatialRaster, type SpatialShade } from "./spatial_mesh.js";
import { type FlowSimulation } from "./simulation_flow.js";
import { type SurfaceTransportSimulation } from "./simulation_transport.js";
import { type BodySimulation } from "./simulation_body.js";
export { RawAPI, type RawArena, type RawArgument, type RawCallback, type RawCallbackFrame, type RawCallbacks, type RawField, type RawSignature } from "./raw.js";
export type { SpatialCamera, SpatialClippedSegment, SpatialClipVertex, SpatialGeometry, SpatialHit, SpatialPath, SpatialPathOptions, SpatialPathSample, SpatialPickTriangle, SpatialProjected, SpatialProjection, SpatialScreen, SpatialTransform, SpatialTransformOptions, SpatialTriangle, SpatialContact, SpatialSurfaceMotion, SpatialSurfaceSample, SpatialSweepTriangle } from "./spatial.js";
export type { Flow, FlowInput, FlowPort, FlowSample, FlowStage, SprayBatch, SprayOptions, SpraySample } from "./simulation_flow.js";
export type { TransportBudget, TransportCell, TransportCellOptions, TransportEdge, TransportOptions, TransportStep } from "./simulation_transport.js";
export type { AngularPair, AngularStore, BodyLoad, Buoyancy, DragResult, FloatingBody, Hull, HullGeometry, HullImmersion, HullTriangle, LinearPair, LinearStore, WaterPlane, WaterTriangle } from "./simulation_body.js";
export type { SpatialCellHit, SpatialCellSampling, SpatialFace, SpatialFragment, SpatialLight, SpatialLines, SpatialMesh, SpatialMeshData, SpatialMeshInstance, SpatialMeshes, SpatialObjOptions, SpatialPoints, SpatialRaster, SpatialRasterOptions, SpatialRasterSample, SpatialSampling, SpatialShade, SpatialTexture, SpatialVertex } from "./spatial_mesh.js";
import { type SpatialCamera, type SpatialProjection, type SpatialTransform } from "./spatial.js";
export declare class NativeError extends Error {
    readonly code: number;
    readonly nativeName: string | null;
    constructor(code: number, nativeName: string | null);
}
export type Utf8 = string | Uint8Array;
export declare const Easing: Readonly<{
    readonly linear: 0;
    readonly easeIn: 1;
    readonly easeOut: 2;
    readonly easeInOut: 3;
    readonly smooth: 4;
    readonly smoother: 5;
    readonly sine: 6;
    readonly stepStart: 7;
    readonly stepEnd: 8;
}>;
export declare const Repeat: Readonly<{
    readonly once: 0;
    readonly loop: 1;
    readonly pingPong: 2;
}>;
export declare const AnimationPhase: Readonly<{
    readonly delayed: 0;
    readonly running: 1;
    readonly finished: 2;
}>;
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
export declare const PlaybackState: Readonly<{
    readonly playing: 0;
    readonly paused: 1;
    readonly cancelled: 2;
}>;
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
export declare const RetargetPolicy: Readonly<{
    readonly keepVelocity: 0;
    readonly resetVelocity: 1;
    readonly settle: 2;
}>;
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
export type SurfaceMask = {
    readonly kind: "rectangle" | "ellipse" | "diamond";
    readonly bounds: Bounds;
} | {
    readonly kind: "roundedRectangle";
    readonly bounds: Bounds;
    readonly radius: number;
} | {
    readonly kind: "alpha";
    readonly bounds: Bounds;
    readonly alpha: Uint8Array;
    readonly stride: number;
};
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
export type SurfaceOwners = "clear" | "shared" | {
    readonly map: (owner: bigint) => bigint;
};
export interface SurfaceLayer {
    readonly source: Frame;
    readonly region: Bounds;
    readonly position: Point;
    readonly opacity?: number;
    readonly mask?: SurfaceMask;
    readonly owners?: SurfaceOwners;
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
export type TimelineSource = {
    readonly kind: "tween";
    readonly tween: Tween;
} | {
    readonly kind: "keyframes";
    readonly keyframes: KeyframeTrack;
} | {
    readonly kind: "random";
    readonly random: RandomTrack;
};
export type TimelineNode = {
    readonly kind: "clip";
    readonly delayUs?: bigint;
    readonly channel: bigint;
    readonly spanUs: bigint;
    readonly timing?: TrackTime;
    readonly source: TimelineSource;
} | {
    readonly kind: "sequence" | "parallel";
    readonly delayUs?: bigint;
    readonly children: readonly TimelineNode[];
};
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
export declare const BidiRemovedLevel = 255;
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
export declare const GlyphPresentation: Readonly<{
    readonly text: 0;
    readonly emoji: 1;
    readonly isolatedMark: 2;
    readonly replacement: 3;
    readonly invisible: 4;
    readonly tab: 5;
    readonly lineBreak: 6;
}>;
export interface GlyphMetrics {
    readonly presentation: typeof GlyphPresentation[keyof typeof GlyphPresentation];
    readonly columns: number;
}
export type WrapMode = "none" | "word" | "cluster";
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
export type TextMove = "previousCluster" | "nextCluster" | "lineStart" | "lineEnd" | "documentStart" | "documentEnd";
export declare const EditorAction: Readonly<{
    readonly move: 0;
    readonly deletePrevious: 1;
    readonly deleteNext: 2;
    readonly newline: 3;
    readonly undo: 4;
    readonly redo: 5;
    readonly historyOlder: 6;
    readonly historyNewer: 7;
    readonly registerCopy: 8;
    readonly registerPaste: 9;
}>;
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
declare const terminalColors: {
    readonly mono: 0;
    readonly indexed: 1;
    readonly truecolor: 2;
};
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
export declare const ColorSpace: Readonly<{
    readonly srgb: 0;
    readonly linearSrgb: 1;
    readonly hsl: 2;
    readonly hsv: 3;
    readonly oklab: 4;
    readonly oklch: 5;
    readonly cmyk: 6;
}>;
export type ColorSpace = typeof ColorSpace[keyof typeof ColorSpace];
export declare const GamutPolicy: Readonly<{
    readonly clip: 0;
    readonly reduceChroma: 1;
    readonly reject: 2;
}>;
export type GamutPolicy = typeof GamutPolicy[keyof typeof GamutPolicy];
export declare const HueInterpolation: Readonly<{
    readonly shorter: 0;
    readonly longer: 1;
    readonly increasing: 2;
    readonly decreasing: 3;
}>;
export type HueInterpolation = typeof HueInterpolation[keyof typeof HueInterpolation];
export declare const AlphaInterpolation: Readonly<{
    readonly premultiplied: 0;
    readonly straight: 1;
}>;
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
export declare const PaintAddress: Readonly<{
    readonly pad: 0;
    readonly repeat: 1;
    readonly reflect: 2;
}>;
export type PaintAddress = typeof PaintAddress[keyof typeof PaintAddress];
export interface ContentCell {
    readonly position: Point;
    readonly columns: 0 | 1 | 2;
    readonly glyph?: Utf8;
    readonly style: Style;
    readonly owner?: bigint;
}
export declare const ImageFilter: Readonly<{
    readonly nearest: 0;
    readonly bilinear: 1;
}>;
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
export declare const BlendMode: Readonly<{
    readonly normal: 0;
    readonly multiply: 1;
    readonly screen: 2;
    readonly overlay: 3;
    readonly darken: 4;
    readonly lighten: 5;
    readonly colorDodge: 6;
    readonly colorBurn: 7;
    readonly hardLight: 8;
    readonly softLight: 9;
    readonly difference: 10;
    readonly exclusion: 11;
    readonly hue: 12;
    readonly saturation: 13;
    readonly color: 14;
    readonly luminosity: 15;
    readonly add: 16;
    readonly subtract: 17;
    readonly divide: 18;
    readonly linearBurn: 19;
    readonly linearLight: 20;
    readonly vividLight: 21;
    readonly pinLight: 22;
    readonly hardMix: 23;
    readonly darkerColor: 24;
    readonly lighterColor: 25;
    readonly dissolve: 26;
}>;
export type BlendMode = typeof BlendMode[keyof typeof BlendMode];
export declare const CompositeOperator: Readonly<{
    readonly sourceOver: 0;
    readonly source: 1;
    readonly destination: 2;
    readonly clear: 3;
    readonly sourceIn: 4;
    readonly sourceOut: 5;
    readonly sourceAtop: 6;
    readonly destinationOver: 7;
    readonly destinationIn: 8;
    readonly destinationOut: 9;
    readonly destinationAtop: 10;
    readonly xor: 11;
    readonly lighter: 12;
}>;
export type CompositeOperator = typeof CompositeOperator[keyof typeof CompositeOperator];
export interface CompositeOptions {
    readonly blend?: BlendMode;
    readonly operation?: CompositeOperator;
    readonly space?: ColorSpace;
    readonly gamut?: GamutPolicy;
    readonly hue?: HueInterpolation;
    readonly seed?: bigint;
    readonly sampleIndex?: bigint;
}
/** One adjustment of a color (<argand/color.h>). invert, opacity, grayscale and threshold take 0 to 1;
 * exposure is in photographic stops; contrast, saturate and brightness are not negative (1 is unchanged); gamma
 * is positive; posterize is 2 to 256 levels; hue is degrees in OKLCH. Only opacity changes alpha. */
export declare const ColorEffectKind: Readonly<{
    readonly invert: 0;
    readonly opacity: 1;
    readonly grayscale: 2;
    readonly exposure: 3;
    readonly contrast: 4;
    readonly gamma: 5;
    readonly posterize: 6;
    readonly threshold: 7;
    readonly hue: 8;
    readonly saturate: 9;
    readonly brightness: 10;
}>;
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
export declare const paintTrackConstant: (value: number) => PaintTrack;
/** Channel tracks in a color space. With perIndex the tracks advance by the sample index, and hueStep turns the
 * hue by that many degrees per index, so a material's index step walks a hue along a label. */
export interface PaintChannels {
    readonly space: ColorSpace;
    readonly channel: readonly [PaintTrack, PaintTrack, PaintTrack, PaintTrack];
    readonly alpha?: PaintTrack;
    readonly perIndex?: boolean;
    readonly hueStep?: number;
}
export declare const PaletteFilter: Readonly<{
    readonly linear: 0;
    readonly step: 1;
}>;
export type PaletteFilter = typeof PaletteFilter[keyof typeof PaletteFilter];
export interface PaletteRamp {
    readonly palette: readonly Color[];
    readonly filter?: PaletteFilter;
    readonly address?: PaintAddress;
    readonly interpolation?: ColorInterpolation;
    readonly easing?: Keyframe["easing"];
}
export declare const OpticalFalloff: Readonly<{
    readonly linear: 0;
    readonly gaussian: 1;
    readonly inverseQuadratic: 2;
}>;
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
export declare const PaintPattern: Readonly<{
    readonly linear: 0;
    readonly radial: 1;
    readonly conic: 2;
    readonly wave: 3;
    readonly plasma: 4;
    readonly moire: 5;
    readonly aurora: 6;
    readonly interference: 7;
    readonly chevrons: 8;
    readonly diamond: 9;
    readonly checker: 10;
    readonly uniform: 11;
}>;
export type PaintPattern = typeof PaintPattern[keyof typeof PaintPattern];
export declare const PaintRotation: Readonly<{
    readonly fixed: 0;
    readonly spin: 1;
    readonly swing: 2;
}>;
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
} & ({
    readonly kind: "solid";
    readonly color: PaintColor;
} | {
    readonly kind: "gradient";
    readonly gradient: Gradient;
    readonly field: PaintField;
} | {
    readonly kind: "palette";
    readonly palette: PaletteRamp;
    readonly field: PaintField;
} | {
    readonly kind: "channels";
    readonly channels: PaintChannels;
    readonly field?: PaintField;
});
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
export declare const TextEffectOrder: Readonly<{
    readonly logical: 0;
    readonly reverseLogical: 1;
    readonly visual: 2;
    readonly reverseVisual: 3;
}>;
export type TextEffectOrder = typeof TextEffectOrder[keyof typeof TextEffectOrder];
export declare const TextVisibility: Readonly<{
    readonly reveal: 0;
    readonly hide: 1;
    readonly visible: 2;
}>;
export type TextVisibility = typeof TextVisibility[keyof typeof TextVisibility];
export declare const TextGlyphEffectKind: Readonly<{
    readonly original: 0;
    readonly scramble: 1;
    readonly flipboard: 2;
}>;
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
export type TextSchedule = (sample: TextEffectSample, slot: {
    readonly startUs: number;
    readonly durationUs: number;
}) => {
    readonly startUs: number;
    readonly durationUs: number;
} | undefined | void;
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
}
export interface Cell {
    readonly owner: bigint;
    readonly glyph: string;
    readonly lead: Point;
    readonly columns: number;
    readonly style: Style;
}
export interface Frame {
    readonly size: Size;
    cell(at: Point): Cell;
}
export interface CellBackground {
    readonly color: Color;
    readonly owner: bigint;
}
/** A mutable frame whose read operations see its current cells. */
export interface OffscreenFrame extends Frame {
    background(at: Point): CellBackground;
    resize(size: Size): void;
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
export declare const NotificationStatus: Readonly<{
    readonly active: 0;
    readonly expired: 1;
    readonly dismissed: 2;
}>;
export type NotificationStatus = typeof NotificationStatus[keyof typeof NotificationStatus];
export interface NotificationState {
    readonly id: bigint;
    readonly selectedAction: bigint;
    readonly expiresAt: bigint;
    readonly status: NotificationStatus;
}
export declare const NotificationIntentKind = 1313734657;
export declare const NotificationEventKind: Readonly<{
    readonly performed: 1;
    readonly dismissed: 2;
}>;
export type NotificationEventKind = typeof NotificationEventKind[keyof typeof NotificationEventKind];
export interface NotificationEvent {
    readonly kind: NotificationEventKind;
    readonly notification: bigint;
    readonly action: bigint;
}
declare const choiceKinds: readonly ["list", "radio", "select"];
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
export declare const menuIntentKind = 1314193409;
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
export declare const tabsIntentKind = 1314193410;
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
export declare const ToastsCorner: {
    readonly bottomEnd: 0;
    readonly bottomStart: 1;
    readonly bottomCenter: 2;
    readonly topEnd: 3;
    readonly topStart: 4;
    readonly topCenter: 5;
};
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
export declare const pagesIntentKind = 1314193415;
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
export declare const breadcrumbIntentKind = 1314193414;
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
export declare const accordionIntentKind = 1314193413;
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
export declare const sliderIntentKind = 1314193411;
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
export declare const splitIntentKind = 1314193412;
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
export declare const placeSides: readonly ["below", "above", "right", "left"];
export declare const placeAligns: readonly ["start", "center", "end"];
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
    readonly padding?: {
        readonly left?: number;
        readonly top?: number;
        readonly right?: number;
        readonly bottom?: number;
    };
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
declare const windowModes: readonly ["normal", "minimized", "maximized"];
declare const windowDocks: readonly ["float", "left", "right", "top", "bottom"];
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
export declare const damageReasons: readonly ["partial", "first", "resize", "layout", "unnamed", "explicit", "postProcess", "motion", "glyphs", "colors", "hook", "overlap", "beneath", "many", "replan", "gap"];
export type DamageReason = typeof damageReasons[number];
/** What a publish changed. With "partial" every cell outside `rects` is the generation before's; with any other reason
 * every cell may differ. */
export interface Damage {
    readonly generation: bigint;
    readonly reason: DamageReason;
    readonly rects: readonly Bounds[];
}
declare const plotKinds: readonly ["bars", "pie", "donut", "scatter", "line", "edges"];
/** A set of characters that fitCell may choose from; finest is every set but the octants, which many fonts lack. */
export type CellGlyphs = "quadrants" | "sextants" | "octants" | "eighths" | "wedges" | "finest" | "shapes" | "shades" | "shapesSextants" | "glow";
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
    /** Segments face: thickness in samples; zero selects 2. */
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
    readonly camera?: {
        readonly pose: SpatialCamera;
        readonly projection: SpatialProjection;
    };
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
declare const particleRecipes: readonly ["burst", "nova", "glitter", "rain", "snow", "embers", "leaves", "sparks", "firework"];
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
export interface ParticleRange {
    readonly min: Point;
    readonly max: Point;
}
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
export interface ParticleTrailOptions {
    readonly spacingUs: bigint;
    readonly samples: number;
    readonly maxSamples?: number;
}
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
export declare const VisualBranchNoParent = 4294967295;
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
    readonly padding?: {
        readonly left?: number;
        readonly top?: number;
        readonly right?: number;
        readonly bottom?: number;
    };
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
export declare const Property: Readonly<{
    readonly text: 1;
    readonly value: 2;
    readonly checked: 3;
    readonly selected: 4;
    readonly offset: 5;
    readonly foreground: 6;
    readonly background: 7;
}>;
export type PropertyValue = {
    readonly kind: "bool";
    readonly value: boolean;
} | {
    readonly kind: "signed";
    readonly value: bigint;
} | {
    readonly kind: "unsigned";
    readonly value: bigint;
} | {
    readonly kind: "real";
    readonly value: number;
} | {
    readonly kind: "text";
    readonly value: string;
} | {
    readonly kind: "color";
    readonly value: Color;
};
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
    readonly characters?: {
        readonly first: number;
        readonly last: number;
    };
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
export declare const StateSchemaVersion = 1;
/** An immutable, encoded property list that can outlive its source tree. */
export interface StateSnapshot {
    /** Each read returns an independent copy of the versioned binary encoding. */
    readonly bytes: Uint8Array;
    close(): void;
}
export type BindingCompute = (inputs: readonly PropertyValue[]) => PropertyValue | number;
export type BindingValue = {
    readonly kind: PropertyValue["kind"];
    readonly source: "input";
} | {
    readonly kind: PropertyValue["kind"];
    readonly source: "property";
    readonly property: PropertyRef;
} | {
    readonly kind: PropertyValue["kind"];
    readonly source: "computed";
    readonly dependencies: readonly number[];
    readonly compute: BindingCompute;
};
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
export declare class SceneError extends NativeError {
    readonly explanation: string;
    constructor(code: number, nativeName: string | null, explanation: string);
}
export declare class ScheduleError extends NativeError {
    readonly report: ScheduleRun;
    constructor(cause: NativeError, report: ScheduleRun);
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
}
export interface UpdateReply {
    readonly invalidate?: Invalidation;
    readonly next?: bigint;
}
export declare const EventKind: Readonly<{
    readonly key: 0;
    readonly text: 1;
    readonly paste: 2;
    readonly pointerDown: 3;
    readonly pointerMove: 4;
    readonly pointerUp: 5;
    readonly wheel: 6;
    readonly pointerCancel: 7;
    readonly focusGain: 8;
    readonly focusLoss: 9;
    readonly hostCancel: 10;
    readonly resize: 11;
}>;
export declare const EventPhase: Readonly<{
    readonly preview: 0;
    readonly target: 1;
    readonly bubble: 2;
}>;
export type EventPhaseValue = typeof EventPhase[keyof typeof EventPhase];
export type EventKindValue = typeof EventKind[keyof typeof EventKind];
export declare const KeyState: Readonly<{
    readonly press: 0;
    readonly repeat: 1;
    readonly release: 2;
}>;
export declare const NamedKey: Readonly<{
    readonly escape: 1114112;
    readonly enter: 1114113;
    readonly tab: 1114114;
    readonly backspace: 1114115;
    readonly insert: 1114116;
    readonly delete: 1114117;
    readonly home: 1114118;
    readonly end: 1114119;
    readonly pageUp: 1114120;
    readonly pageDown: 1114121;
    readonly up: 1114122;
    readonly down: 1114123;
    readonly left: 1114124;
    readonly right: 1114125;
    readonly f1: 1114126;
    readonly f2: 1114127;
    readonly f3: 1114128;
    readonly f4: 1114129;
    readonly f5: 1114130;
    readonly f6: 1114131;
    readonly f7: 1114132;
    readonly f8: 1114133;
    readonly f9: 1114134;
    readonly f10: 1114135;
    readonly f11: 1114136;
    readonly f12: 1114137;
}>;
export declare const KeyModifier: Readonly<{
    readonly shift: 1;
    readonly alt: number;
    readonly control: number;
    readonly super: number;
    readonly hyper: number;
    readonly meta: number;
    readonly capsLock: number;
    readonly numLock: number;
}>;
export interface KeyChord {
    readonly code: number;
    readonly modifiers?: number;
}
export interface KeyInput extends KeyChord {
    readonly state?: number;
}
export type Input = {
    readonly kind: typeof EventKind.key;
    readonly key: KeyInput;
    readonly text?: Utf8;
} | {
    readonly kind: typeof EventKind.text | typeof EventKind.paste;
    readonly text: Utf8;
} | {
    readonly kind: typeof EventKind.pointerDown | typeof EventKind.pointerMove | typeof EventKind.pointerUp;
    readonly pointer: bigint;
    readonly at?: Point;
    readonly button?: number;
    readonly pressed?: number;
    readonly modifiers?: number;
} | {
    readonly kind: typeof EventKind.pointerCancel;
    readonly pointer: bigint;
    readonly reason?: number;
} | {
    readonly kind: typeof EventKind.hostCancel;
    readonly reason?: number;
} | {
    readonly kind: typeof EventKind.wheel;
    readonly at: Point;
    readonly dx: number;
    readonly dy: number;
    readonly modifiers?: number;
} | {
    readonly kind: typeof EventKind.resize;
    readonly size: Size;
};
export interface DispatchPolicy {
    readonly reserved?: readonly KeyChord[];
    readonly traverseFocus?: boolean;
}
export interface Delivery {
    readonly admitted: boolean;
    readonly target?: Node;
    readonly reserved: boolean;
    readonly consumed: boolean;
    readonly textDelivered: boolean;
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
export type EventIntent = Intent & ({
    readonly payloadKind: "bytes";
} | {
    readonly payloadKind: "fields";
    readonly fields: readonly IntentField[];
});
export type IntentReceiver = (owner: Node, intent: EventIntent) => void;
export type ObservedInput = Input | {
    readonly kind: typeof EventKind.focusGain | typeof EventKind.focusLoss;
};
declare const keyboardProtocols: {
    readonly xterm: 0;
    readonly kitty: 1;
};
export interface InputDecoderOptions {
    readonly escapeDelayUs?: bigint;
    readonly pasteLimit?: number;
    readonly keyboard?: keyof typeof keyboardProtocols;
}
export type InputRead = {
    readonly status: "pending" | "discarded";
    readonly consumed: number;
} | {
    readonly status: "ready";
    readonly consumed: number;
    readonly at: bigint;
    readonly input: Input;
};
/** Allocation failure can report an accepted prefix for the caller to retain. */
export declare class InputReadError extends NativeError {
    readonly partial: InputRead;
    constructor(error: NativeError, partial: InputRead);
}
export interface InputDecoder {
    /** Read at most one record. Advance by consumed, including when it is zero. */
    read(bytes: Uint8Array, now: bigint): InputRead;
    deadline(): bigint | undefined;
    expectCursorReport(expected: boolean): void;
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
export declare const ControlIntentKind = 1313013761;
export declare const ControlEventKind: Readonly<{
    readonly activated: 0;
    readonly itemChanged: 1;
    readonly checkboxChanged: 2;
    readonly choiceChanged: 3;
    readonly scrollChanged: 4;
    readonly editorChanged: 5;
    readonly editorSubmitted: 6;
}>;
export interface ControlEvent {
    readonly kind: typeof ControlEventKind[keyof typeof ControlEventKind];
    readonly value: bigint;
}
export declare class DispatchError extends Error {
    readonly cause: unknown;
    readonly delivery: Delivery;
    constructor(cause: unknown, delivery: Delivery);
}
export interface Event {
    readonly kind: number;
    readonly at: bigint;
    readonly input: ObservedInput;
    readonly phase: EventPhaseValue;
    readonly key?: KeyInput;
    readonly text?: string;
    readonly localPosition?: Point;
    emit(kind: number, value: Utf8): void;
    emitFields(kind: number, fields: readonly IntentField[]): void;
    applyRules(rules: readonly EventRule[]): number;
    consume(): void;
    invalidate(reason?: Invalidation): void;
    capture(request: "keep" | "take" | "release"): void;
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
    readonly phase: keyof Component | "bindingCompute" | "eventPredicate" | "eventDerive" | "intentReceive" | "propertyRead" | "propertyPrepare" | "propertyFinish" | HookPhase;
    readonly cause: unknown;
}
export declare class CallError extends Error {
    readonly native: NativeError | null;
    readonly callbacks: readonly CallbackFailure[];
    constructor(native: NativeError | null, callbacks: readonly CallbackFailure[]);
}
/** Receiver failures accompany the number of FIFO items already consumed. */
export declare class IntentDeliveryError extends CallError {
    readonly delivered: number;
    constructor(delivered: number, callbacks: readonly CallbackFailure[]);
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
declare const graphHitKinds: readonly ["none", "node", "edge"];
export interface GraphHit {
    readonly kind: typeof graphHitKinds[number];
    readonly id: bigint;
}
export declare const GraphSelectionIntent = 1313275905;
export interface Graph {
    readonly nodes: readonly GraphNode[];
    readonly edges: readonly GraphEdge[];
    readonly layout?: "layered" | "radial" | "force";
    readonly forceIterations?: number;
    readonly preferred?: Size;
    readonly labels?: readonly GraphLabel[];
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
    simulationClock(node: Node): {
        readonly step: bigint;
        readonly atUs: bigint;
    };
    simulationParticleCount(node: Node): number;
    /** A leaf that measures to its art and draws it; the cells are copied. */
    mountCellArt(art: CellArt, draw?: CellArtOptions, options?: MountOptions): Node;
    updateCellArt(node: Node, art: CellArt, draw?: CellArtOptions): void;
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
    mountLabel(value: Utf8, options?: MountOptions, style?: Style): Node;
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
    mountViewport(viewport: ViewportOptions, options?: MountOptions): Node;
    setViewport(node: Node, viewport: ViewportOptions): void;
    viewport(node: Node): ViewportState;
    mountWindowWorkspace(preferred: Size, options?: MountOptions): Node;
    mountWindow(window: WindowOptions, options: MountOptions & {
        readonly parent: Node;
    }): Node;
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
    setLabel(node: Node, value: Utf8, style?: Style): void;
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
    capture(pointer: bigint): Node | undefined;
    dispatch(now: bigint, input: Input, policy?: DispatchPolicy): Delivery;
    peekIntent(): Intent | undefined;
    peekEventIntent(): EventIntent | undefined;
    popIntent(): void;
    publish(size: Size): void;
    close(): void;
}
export interface Argand extends FlowSimulation, SurfaceTransportSimulation, BodySimulation, CellLayers, Assets, Palettes, ColorPickers, DepositStores, Twinkles {
    readonly abiVersion: number;
    readonly unicodeVersion: string;
    readonly availableComponents: readonly ArgandModule[];
    readonly raw: RawAPI;
    readonly spatial: SpatialGeometry & SpatialMeshes & CameraPoses & SpatialGraphs & LayerRasters & Backdrops;
    /** Bundled deterministic math: the same bits on every host. */
    readonly math: DeterministicMath;
    createText(value: Utf8): Text;
    /** The conventional editor key map (argand_editor_stock_keys), as bindings to pass or change. */
    editorStockKeys(): EditorKeyMap;
    /** Modal editing over an editor; mode tables are copied. Close it before the editor's last use. */
    createModalEditor(editor: Editor, options: ModalEditorOptions): ModalEditor;
    /** A retained scene driven by JSON commands, with the stock vocabulary of every linked library. */
    createScene(options?: SceneOptions): Scene;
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
    resolveScroll(options: ViewportOptions, viewport: Size, content: Size): Size;
    anchorRect(parent: Size, child: Size, horizontal: BoxAlign, vertical: BoxAlign, offset: Point): Bounds;
    xterm256Palette(): readonly Color[];
    /** Present one frame synchronously to a caller-owned byte writer. */
    writeAnsi(frame: Frame, now: bigint, options: AnsiOptions, write: (bytes: Uint8Array) => void): void;
    createCanvas(size: Size): Canvas;
    /** Resolve the native name, including "half-block" for the "halfBlock" mode. */
    parseGlyphStyle(name: string): GlyphStyle;
    /** The character and the two colors closest to the samples of a cell, row by row from the upper left on a grid of
     *  2 x 2, 2 x 3, 2 x 4 or 4 x 8. No sets are the finest. */
    fitCell(samples: readonly Color[], grid: Size, glyphs?: readonly CellGlyphs[]): SampledCell;
    /** Reduce eight row-major final pixels and their underlying background colors. */
    /** Reduce eight samples to a cell; options choose the average, and a cell rule what a covered tile writes. */
    reduceCellSamples(pixels: readonly CanvasPixel[], background: readonly Color[], mode: GlyphStyle | SampleOptions, cellRule?: CellRule): SampledCell;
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
    place(anchor: CellRect, columns: number, rows: number, area: CellRect, wanted?: typeof placeSides[number], align?: typeof placeAligns[number]): Placed;
    /** Decode a typed notification FIFO item. */
    decodeNotificationIntent(intent: EventIntent): NotificationEvent;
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
    register(name: string): {
        readonly text: string;
        readonly linewise: boolean;
    };
    readonly pending: {
        readonly count: number;
        readonly register: string;
        readonly operating: boolean;
        readonly naming: boolean;
    };
    /** Undo or redo steps with the carets the modal editor recorded. */
    history(redo: boolean, steps?: number): void;
    close(): void;
}
/** Send the visible glyphs of a published frame to a line-oriented host. */
export declare function writeTerminalRows(frame: Frame, write: (row: string, index: number) => void): void;
/** Instantiate the core SDK with browser-compatible WebAssembly imports. */
export declare function loadArgand(source: BufferSource | WebAssembly.Module): Promise<Argand>;
