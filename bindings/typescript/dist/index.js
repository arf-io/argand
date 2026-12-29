import { RawAPI } from "./raw.js";
import { mapFrameColors, postProcessCallbacks } from "./hooks.js";
import { cellShade, guarded, paintHookRecord, Registration, surfaceTapRecord } from "./hooks.js";
import { mixRoundings } from "./charts.js";
import { averageCode, cellRuleCode, writeMixRules, digitsCellFaceRecord, digitsInkRecord, lineRuleCode, plotInkRecord, plotTurnRecord, writeGround } from "./charts.js";
import { createScene } from "./scene.js";
import { createSceneProject } from "./scene_project.js";
import { rowSourceBindings, rowSourceHandle } from "./rows.js";
import { laneMarkPlace, lanesEvent, lanesOptions, lanesState, lanesView } from "./lanes.js";
export { LanesIntent } from "./lanes.js";
import { diffBindings, diffEvent, diffState, diffViewOptions, readDiffLines, readDiffSections, readDiffShown } from "./diff.js";
export { DiffIntent } from "./diff.js";
import { readTerminalShown, terminalBindings, terminalEvent, terminalLineSlot, terminalRange, terminalViewOptions } from "./terminal.js";
export { TerminalIntent } from "./terminal.js";
import { cellLayerBindings } from "./cell_layer.js";
import { cameraPoses, deterministicMath, mathPointer } from "./math.js";
import { twinkleBindings, writeCellStars } from "./twinkle.js";
import { backdropBindings, writeBackdropOptions } from "./backdrop.js";
import { assetBindings, cellArtOptions } from "./assets.js";
import { copyFrame, pictureBindings, pictureHandle, picturePaint, pictureView, readPicture, setTreeCellPixels, treeCellPixels } from "./pictures.js";
export { PictureError } from "./pictures.js";
import { cellGlyphs, cellSamples, compositePointer, fitCellFor, gradientFill, gradientText, setTreeTerminalColors, treeTerminalColors, writeColorInterpolation, writeGradient, writePalette } from "./gradients.js";
export { colorDepths, compositeMethods, gradientShapes, gradientTargets } from "./gradients.js";
import { blendedCells, glassPanelPointer, glassPointer } from "./glass.js";
import { colorMapHandle, glyphStyles, paletteBindings } from "./palettes.js";
export { glyphStyles, pageRoles } from "./palettes.js";
import { colorPickerBindings, colorPickerOptions } from "./color_picker.js";
export { ColorPickerIntent, colorPickerWords } from "./color_picker.js";
import { spatialGraphs } from "./graph3d.js";
import { layerRasterBindings } from "./layer_raster.js";
import { depositBindings } from "./deposits.js";
import { writeRecord } from "./simulation_view.js";
import { readInputEffect, writeModalOptions, writePromptLook } from "./prompt.js";
export { CopyStatus } from "./clipboard.js";
import { fingerCells, focusedStop, focusMark, focusOptions, focusRevealer, keyHints, keyHintStop, setFingerSize, setFocusOptions, stopAt, stopSlot, tabSlot, takePressedKey } from "./focus.js";
export { fingerPixels, FocusMark, revealAfter, revealBefore, StopKind, TabUse } from "./focus.js";
import { readTree } from "./reading.js";
export { readingStates, roles } from "./reading.js";
export { KeysDown } from "./keys_down.js";
export { Fingers } from "./fingers.js";
export { PointerDevice } from "./native.js";
import { borderGlyphs, defaultControlMarks, glyph as checkedGlyph, glyphPattern, glyphRamp, readGlyph, readRamp, writeBorder, writeGlyph, writeMarks, writePattern, writeRamp } from "./skin.js";
import { writeTint } from "./native.js";
import { nonzero, readPointerDevice, writeEvent } from "./native.js";
import { Fingers, fingerWheelValue, readFingerWheel } from "./fingers.js";
import { clipboardKey, clipboardSequence, readLinks, readText, readTruth } from "./clipboard.js";
import { keyHoldValue, noKeysDown, readKeyHold, readKeysDown } from "./keys_down.js";
import { boolSlot, cellPointSlot, colorAt, copyNativeValue, enumSlot, floatSlot, nativeBounds, nativeCellPoint, nativeField, nativeSize, packedColor, paintColorSlot, pointerSlot, readCellStyle, readPaintColor, readRGBA, rgbaSlot, setNativeField, setRealField, setTextField, sizeSlot, timeSlot, toI32, toI64, toU32, toU64, valueArray, writeCellPoint, writeCellStyle, writeNativeBounds, writeNativeSize, writePaintColor } from "./native.js";
import { spatialGeometry } from "./spatial.js";
import { geometryArray, spatialMeshBindings, spatialShade, writeLight, writeSampleOptions as writeSpatialSampleOptions } from "./spatial_mesh.js";
import { flowSimulation } from "./simulation_flow.js";
import { surfaceTransportSimulation } from "./simulation_transport.js";
import { bodySimulation } from "./simulation_body.js";
export { RawAPI } from "./raw.js";
import { cameraPointer, transformPointer, writeProjection } from "./spatial.js";
const encoder = new TextEncoder();
const decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });
export class NativeError extends Error {
    code;
    nativeName;
    constructor(code, nativeName) {
        super(`${nativeName ?? "unknown Argand result"} (${code})`);
        this.code = code;
        this.nativeName = nativeName;
        this.name = "NativeError";
    }
}
export const Easing = Object.freeze({
    linear: 0, easeIn: 1, easeOut: 2, easeInOut: 3, smooth: 4,
    smoother: 5, sine: 6, stepStart: 7, stepEnd: 8,
    cubicInOut: 9, bounceOut: 10, spring: 11,
});
export const Repeat = Object.freeze({ once: 0, loop: 1, pingPong: 2 });
export const AnimationPhase = Object.freeze({ delayed: 0, running: 1, finished: 2 });
export const PlaybackState = Object.freeze({ playing: 0, paused: 1, cancelled: 2 });
export const RetargetPolicy = Object.freeze({ keepVelocity: 0, resetVelocity: 1, settle: 2 });
/** The logical level of a scalar omitted from visual order by rule X9. */
export const BidiRemovedLevel = 255;
export const GlyphPresentation = Object.freeze({
    text: 0, emoji: 1, isolatedMark: 2, replacement: 3, invisible: 4, tab: 5, lineBreak: 6,
});
export const EditorAction = Object.freeze({
    move: 0, deletePrevious: 1, deleteNext: 2, newline: 3, undo: 4, redo: 5,
    historyOlder: 6, historyNewer: 7, registerCopy: 8, registerPaste: 9,
    deleteWordPrevious: 10, deleteWordNext: 11,
});
const terminalColors = { mono: 0, indexed: 1, truecolor: 2, sixteen: 3 };
/** The ways pictures go to a terminal: characters, which every one shows, the kitty graphics protocol with placeholders,
 * the inline images of iTerm2, and sixels, which need a cell. "ask" is for a host that asks: InputDecoder.askPictures. */
export const pictureWays = ["characters", "ask", "kitty", "iterm", "sixel"];
export const ColorSpace = Object.freeze({
    srgb: 0, linearSrgb: 1, hsl: 2, hsv: 3, oklab: 4, oklch: 5, cmyk: 6,
    /** No space of a color. In options it stands for oklab, or oklch where a direction of hue is named. */
    default: 7,
});
export const GamutPolicy = Object.freeze({ clip: 0, reduceChroma: 1, reject: 2, /** reduceChroma. */ default: 3 });
export const HueInterpolation = Object.freeze({ shorter: 0, longer: 1, increasing: 2, decreasing: 3 });
export const AlphaInterpolation = Object.freeze({ premultiplied: 0, straight: 1 });
export const PaintAddress = Object.freeze({ pad: 0, repeat: 1, reflect: 2 });
export const ImageFilter = Object.freeze({ nearest: 0, bilinear: 1 });
export const BlendMode = Object.freeze({
    normal: 0, multiply: 1, screen: 2, overlay: 3, darken: 4,
    lighten: 5, colorDodge: 6, colorBurn: 7, hardLight: 8, softLight: 9,
    difference: 10, exclusion: 11, hue: 12, saturation: 13, color: 14,
    luminosity: 15, add: 16, subtract: 17, divide: 18, linearBurn: 19,
    linearLight: 20, vividLight: 21, pinLight: 22, hardMix: 23, darkerColor: 24,
    lighterColor: 25, dissolve: 26,
});
export const CompositeOperator = Object.freeze({
    sourceOver: 0, source: 1, destination: 2, clear: 3,
    sourceIn: 4, sourceOut: 5, sourceAtop: 6, destinationOver: 7,
    destinationIn: 8, destinationOut: 9, destinationAtop: 10, xor: 11,
    lighter: 12,
});
/** One adjustment of a color (<argand/color.h>). invert, opacity, grayscale and threshold take 0 to 1;
 * exposure is in photographic stops; contrast, saturate and brightness are not negative (1 is unchanged); gamma
 * is positive; posterize is 2 to 256 levels; hue is degrees in OKLCH. Only opacity changes alpha. */
export const ColorEffectKind = Object.freeze({
    invert: 0, opacity: 1, grayscale: 2, exposure: 3, contrast: 4, gamma: 5, posterize: 6, threshold: 7, hue: 8,
    saturate: 9, brightness: 10,
});
/** A fixed track value. */
export const paintTrackConstant = (value) => ({ initial: value, minimum: value, maximum: value });
export const PaletteFilter = Object.freeze({ linear: 0, step: 1 });
export const OpticalFalloff = Object.freeze({ linear: 0, gaussian: 1, inverseQuadratic: 2 });
export const PaintPattern = Object.freeze({
    linear: 0, radial: 1, conic: 2, wave: 3, plasma: 4, moire: 5, aurora: 6,
    interference: 7, chevrons: 8, diamond: 9, checker: 10, uniform: 11,
});
export const PaintRotation = Object.freeze({ fixed: 0, spin: 1, swing: 2 });
export const TextEffectOrder = Object.freeze({ logical: 0, reverseLogical: 1, visual: 2, reverseVisual: 3,
    rows: 4, columns: 5, diagonals: 6, rings: 7, spiral: 8, random: 9, spread: 10 });
export const TextVisibility = Object.freeze({ reveal: 0, hide: 1, visible: 2 });
export const TextGlyphEffectKind = Object.freeze({ original: 0, scramble: 1, flipboard: 2 });
/** How the letters of a glyph look, beside its two colors: any of these together, Letters.bold | Letters.underline, and
 * zero for plain. A terminal shows those it knows, a window and a page draw them. A mark that is none of these is
 * refused. */
export const Letters = { plain: 0, bold: 1, italic: 2, underline: 4, strike: 8, all: 15 };
export const NotificationStatus = Object.freeze({ active: 0, expired: 1, dismissed: 2 });
export const NotificationIntentKind = 0x4e4e0001;
export const NotificationEventKind = Object.freeze({ performed: 1, dismissed: 2 });
const choiceKinds = ["list", "radio", "select"];
const choiceNone = 0xffffffff;
export const menuIntentKind = 0x4e550001;
export const tabsIntentKind = 0x4e550002;
/** Where toasts stack their cards; zero is the bottom end. */
export const ToastsCorner = {
    bottomEnd: 0, bottomStart: 1, bottomCenter: 2, topEnd: 3, topStart: 4, topCenter: 5,
};
export const pagesIntentKind = 0x4e550007;
export const breadcrumbIntentKind = 0x4e550006;
export const accordionIntentKind = 0x4e550005;
export const sliderIntentKind = 0x4e550003;
export const splitIntentKind = 0x4e550004;
export const placeSides = ["below", "above", "right", "left"];
export const placeAligns = ["start", "center", "end"];
const tableOrders = ["unsorted", "ascending", "descending"];
const tableKinds = ["text", "number", "time", "bar", "sparkline", "state"];
const tableEvents = ["selected", "scrolled", "sorted", "resized", "movedSideways"];
export const TableIntent = 0x4e540001;
const windowModes = ["normal", "minimized", "maximized"];
const windowDocks = ["float", "left", "right", "top", "bottom"];
/** Why a publish changed every cell, or "partial" when only its rectangles changed; by the number of their
 * ARGAND_DAMAGE_ constant. */
export const damageReasons = ["partial", "first", "resize", "layout", "unnamed", "explicit", "postProcess", "motion", "glyphs",
    "colors", "hook", "overlap", "beneath", "many", "replan", "gap"];
const plotKinds = ["bars", "pie", "donut", "scatter", "line", "edges"];
export const pinStates = ["nowhere", "shown", "outside", "behind", "crowded"];
const particleRecipes = ["burst", "nova", "glitter", "rain", "snow", "embers", "leaves", "sparks", "firework"];
export const VisualBranchNoParent = 0xffffffff;
export const Property = Object.freeze({ text: 1, value: 2, checked: 3, selected: 4,
    offset: 5, foreground: 6, background: 7 });
export const StateSchemaVersion = 1;
/** An admitted run consumed the failed batch represented in report. */
/** A refused scene command, advance, render or restore, with the scene's "where: why" explanation. */
export class SceneError extends NativeError {
    explanation;
    constructor(code, nativeName, explanation) {
        super(code, nativeName);
        this.explanation = explanation;
        this.name = "SceneError";
        if (explanation)
            this.message = `${nativeName ?? "unknown Argand result"} (${code}): ${explanation}`;
    }
}
export class ScheduleError extends NativeError {
    report;
    constructor(cause, report) {
        super(cause.code, cause.nativeName);
        this.report = report;
        this.name = "ScheduleError";
    }
}
export const EventKind = Object.freeze({
    key: 0, text: 1, paste: 2, pointerDown: 3, pointerMove: 4, pointerUp: 5, wheel: 6,
    pointerCancel: 7, focusGain: 8, focusLoss: 9, hostCancel: 10, resize: 11,
    copy: 12, cut: 13, selectAll: 14,
});
export const EventPhase = Object.freeze({ preview: 0, target: 1, bubble: 2 });
export const KeyState = Object.freeze({ press: 0, repeat: 1, release: 2 });
export const NamedKey = Object.freeze({
    escape: 0x110000, enter: 0x110001, tab: 0x110002, backspace: 0x110003, insert: 0x110004, delete: 0x110005,
    home: 0x110006, end: 0x110007, pageUp: 0x110008, pageDown: 0x110009,
    up: 0x11000a, down: 0x11000b, left: 0x11000c, right: 0x11000d,
    f1: 0x11000e, f2: 0x11000f, f3: 0x110010, f4: 0x110011, f5: 0x110012, f6: 0x110013,
    f7: 0x110014, f8: 0x110015, f9: 0x110016, f10: 0x110017, f11: 0x110018, f12: 0x110019,
});
export const KeyModifier = Object.freeze({
    shift: 1, alt: 1 << 1, control: 1 << 2, super: 1 << 3,
    hyper: 1 << 4, meta: 1 << 5, capsLock: 1 << 6, numLock: 1 << 7,
});
const keyboardProtocols = { xterm: 0, kitty: 1 };
// Check the typed array brand across realms without invoking a caller-defined tag.
const typedArrayPrototype = Object.getPrototypeOf(Uint8Array.prototype);
const typedArrayTag = Object.getOwnPropertyDescriptor(typedArrayPrototype, Symbol.toStringTag).get;
const typedArrayLength = Object.getOwnPropertyDescriptor(typedArrayPrototype, "length").get;
const typedArrayOffset = Object.getOwnPropertyDescriptor(typedArrayPrototype, "byteOffset").get;
const typedArrayBuffer = Object.getOwnPropertyDescriptor(typedArrayPrototype, "buffer").get;
/** Allocation failure can report an accepted prefix for the caller to retain. */
export class InputReadError extends NativeError {
    partial;
    constructor(error, partial) {
        super(error.code, error.nativeName);
        this.partial = partial;
        this.name = "InputReadError";
    }
}
export const ControlIntentKind = 0x4e430001;
export const ControlEventKind = Object.freeze({
    activated: 0, itemChanged: 1, checkboxChanged: 2, choiceChanged: 3,
    scrollChanged: 4, editorChanged: 5, editorSubmitted: 6,
});
export class DispatchError extends Error {
    cause;
    delivery;
    constructor(cause, delivery) {
        super(cause instanceof Error ? cause.message : "Argand dispatch failed");
        this.cause = cause;
        this.delivery = delivery;
        this.name = "DispatchError";
    }
}
export class CallError extends Error {
    native;
    callbacks;
    constructor(native, callbacks) {
        super(native ? native.message : "Argand callback failed during the native call");
        this.native = native;
        this.callbacks = callbacks;
        this.name = "CallError";
    }
}
/** Receiver failures accompany the number of FIFO items already consumed. */
export class IntentDeliveryError extends CallError {
    delivered;
    constructor(delivered, callbacks) {
        super(null, callbacks);
        this.delivered = delivered;
        this.name = "IntentDeliveryError";
    }
}
const graphHitKinds = ["none", "node", "edge"];
export const GraphSelectionIntent = 0x4e470001;
class Runtime {
    native;
    #components = new Map();
    #lastComponent = 0;
    #currentContext;
    #raw;
    #spatialMeshes;
    constructor(native) {
        this.native = native;
    }
    get raw() {
        return this.#raw ??= new RawAPI(this.native, code => this.failure(code));
    }
    get spatialMeshes() {
        return this.#spatialMeshes ??= spatialMeshBindings(this.raw, code => this.failure(code), handle => new OwnedOffscreenFrame(this, handle), { composite: compositePointer,
            callError: (native, failures) => new CallError(native instanceof NativeError ? native : null, failures) });
    }
    view() {
        return new DataView(this.native.memory.buffer);
    }
    decode(start, count) {
        return decoder.decode(new Uint8Array(this.native.memory.buffer, start, count));
    }
    decodeCString(address) {
        if (address === 0)
            return null;
        const tail = new Uint8Array(this.native.memory.buffer, address);
        const count = tail.indexOf(0);
        return count >= 0 ? this.decode(address, count) : null;
    }
    failure(code) {
        return new NativeError(code, this.decodeCString(this.native.argand_wasm_result_name(code) >>> 0));
    }
    check(code) {
        if (code !== 0)
            throw this.failure(code);
    }
    withBuffer(count, call) {
        const address = this.native.argand_wasm_allocate(toU32(Math.max(1, count))) >>> 0;
        if (address === 0)
            throw this.failure(3);
        try {
            return call(address);
        }
        finally {
            this.native.argand_wasm_release(address);
        }
    }
    withBytes(input, call) {
        if (typeof input === "string" && /[\uD800-\uDFFF]/u.test(input))
            throw this.failure(1);
        const bytes = typeof input === "string" ? encoder.encode(input) : input;
        if (bytes.length === 0)
            return call(0, 0);
        return this.withBuffer(bytes.length, address => {
            new Uint8Array(this.native.memory.buffer, address, bytes.length).set(bytes);
            return call(address, bytes.length);
        });
    }
    retain(component, owner, save) {
        if (this.#lastComponent === 0xffffffff)
            throw this.failure(3);
        const id = ++this.#lastComponent;
        this.#components.set(id, { component, owner, save });
        return id;
    }
    release(id) {
        this.#components.delete(id >>> 0);
    }
    invoke(id, phase, call) {
        const state = this.#components.get(id >>> 0);
        if (!state)
            return 5;
        const previous = this.#currentContext;
        const current = Symbol();
        this.#currentContext = current;
        let active = true;
        const borrow = () => {
            if (!active)
                throw this.failure(5);
            if (this.#currentContext !== current)
                throw this.failure(6);
        };
        try {
            call(state.component, borrow, state.owner);
            return 0;
        }
        catch (cause) {
            state.save({ phase, cause });
            return 9;
        }
        finally {
            active = false;
            this.#currentContext = previous;
        }
    }
    withoutComponentContext(call) {
        const previous = this.#currentContext;
        this.#currentContext = undefined;
        try {
            return call();
        }
        finally {
            this.#currentContext = previous;
        }
    }
    sizeCall(call) {
        return this.withBuffer(8, out => {
            this.check(call(out));
            const data = this.view();
            return { columns: data.getUint32(out, true), rows: data.getUint32(out + 4, true) };
        });
    }
}
const graphLayout = { layered: 0, radial: 1, force: 2 };
function vectorAt(data, address) {
    return {
        x: data.getFloat64(address, true),
        y: data.getFloat64(address + 8, true),
        z: data.getFloat64(address + 16, true),
    };
}
class OwnedText {
    #runtime;
    #handle;
    #busy = false;
    constructor(runtime, handle) {
        this.#runtime = runtime;
        this.#handle = handle;
    }
    static handle(runtime, text) {
        if (!text || typeof text !== "object" || !(#handle in text) || text.#runtime !== runtime) {
            throw runtime.failure(1);
        }
        return text.#borrow();
    }
    #borrow() {
        if (this.#handle === 0)
            throw this.#runtime.failure(5);
        return this.#handle;
    }
    get value() {
        const handle = this.#borrow();
        return this.#runtime.withBuffer(8, out => {
            this.#runtime.native.argand_wasm_text_value(handle, out);
            const data = this.#runtime.view();
            return this.#runtime.decode(data.getUint32(out, true), data.getUint32(out + 4, true));
        });
    }
    get count() {
        return this.#runtime.native.argand_wasm_text_count(this.#borrow()) >>> 0;
    }
    cluster(index) {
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
    replace(begin, end, value) {
        const handle = this.#borrow();
        if (this.#busy)
            throw this.#runtime.failure(6);
        this.#busy = true;
        try {
            this.#runtime.withBytes(value, (address, count) => {
                this.#runtime.check(this.#runtime.native.argand_wasm_text_replace(handle, toU32(begin), toU32(end), address, count));
            });
        }
        finally {
            this.#busy = false;
        }
    }
    close() {
        if (this.#busy)
            throw this.#runtime.failure(6);
        if (this.#handle !== 0) {
            this.#runtime.native.argand_wasm_text_destroy(this.#handle);
            this.#handle = 0;
        }
    }
}
function createText(runtime, value) {
    return runtime.withBytes(value, (address, count) => runtime.withBuffer(4, out => {
        runtime.check(runtime.native.argand_wasm_text_create(address, count, out));
        return new OwnedText(runtime, runtime.view().getUint32(out, true));
    }));
}
const boxKind = { row: 0, column: 1, stack: 2 };
const motionCode = { full: 0, reduced: 1 };
const invalidationCode = { none: 0, paint: 1, layout: 2 };
const captureCode = { keep: 0, take: 1, release: 2 };
const yieldCode = { keeps: 0, two: 1, one: 2 };
const defaultStyle = { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] };
function mountFlags(options) {
    return (options.enabled === false ? 0 : 1) | (options.focusable ? 2 : 0) | (options.hitTestable ? 4 : 0);
}
function readNativeRows(arena, name, type, args, decode) {
    const count = arena.value("size_t");
    const out = pointerSlot(arena, count);
    arena.result(name, ...args, pointerSlot(arena, 0), sizeSlot(arena, 0), out);
    const needed = Number(arena.unsigned(count, arena.api.size("size_t")));
    if (needed === 0)
        return [];
    const stride = arena.api.size(type);
    const rows = arena.allocate(needed * stride);
    arena.result(name, ...args, pointerSlot(arena, rows), sizeSlot(arena, needed), out);
    return Array.from({ length: Number(arena.unsigned(count, arena.api.size("size_t"))) }, (_, index) => decode(rows + index * stride));
}
function nativeSourceSpan(arena, address, type) {
    const span = address + arena.api.field(type, "source").offset;
    return { begin: nativeField(arena, span, "ArgandByteSpan", "begin"),
        end: nativeField(arena, span, "ArgandByteSpan", "end") };
}
const bidiDirection = { auto: 0, ltr: 1, rtl: 2 };
const wrapCode = { none: 0, word: 1, cluster: 2, group: 3 };
const textAlignCode = { start: 0, center: 1, end: 2 };
function writeWidthPolicy(arena, address, width) {
    const ambiguous = width?.ambiguous ?? 0;
    const emoji = width?.emoji ?? 0;
    setNativeField(arena, address, "ArgandWidthPolicy", "ambiguous", ambiguous === 0 ? 1 : toU32(ambiguous));
    setNativeField(arena, address, "ArgandWidthPolicy", "emoji", emoji === 0 ? 2 : toU32(emoji));
}
function enumCode(runtime, codes, value) {
    if (typeof value !== "string" || !Object.hasOwn(codes, value))
        throw runtime.failure(1);
    return codes[value];
}
function writeExtent(arena, address, extent) {
    const max = extent?.max;
    setNativeField(arena, address, "ArgandExtentRange", "min", toU32(extent?.min ?? 0));
    setNativeField(arena, address, "ArgandExtentRange", "max", toU32(max ?? 0));
    setNativeField(arena, address, "ArgandExtentRange", "bounded", max === undefined ? 0 : 1);
}
function createTextLayout(runtime, text, options) {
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
        arena.result("argand_text_layout_create", pointerSlot(arena, 0), pointerSlot(arena, handle), pointerSlot(arena, settings), pointerSlot(arena, out));
        return new OwnedTextLayout(runtime, arena.pointer(out));
    });
}
class OwnedTextLayout {
    #runtime;
    #handle;
    #uses = 0;
    #closed = false;
    constructor(runtime, handle) {
        this.#runtime = runtime;
        this.#handle = handle;
    }
    static use(runtime, layout, call) {
        if (!layout || typeof layout !== "object" || !(#handle in layout) || layout.#runtime !== runtime) {
            throw runtime.failure(1);
        }
        return layout.#use(call);
    }
    #use(call) {
        if (this.#closed)
            throw this.#runtime.failure(5);
        this.#uses++;
        try {
            return call(this.#handle);
        }
        finally {
            this.#uses--;
            this.#destroyIfUnused();
        }
    }
    #call(call) {
        return this.#use(handle => this.#runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle))));
    }
    get source() {
        return this.#call((arena, handle) => readByteView(this.#runtime, arena, arena.call("argand_text_layout_source", handle)));
    }
    get size() {
        return this.#call((arena, handle) => nativeSize(arena, arena.call("argand_text_layout_size", handle)));
    }
    get count() {
        return this.#call((arena, handle) => Number(arena.unsigned(arena.call("argand_text_layout_cluster_count", handle), arena.api.size("size_t"))));
    }
    cluster(index) {
        return this.#call((arena, handle) => {
            const type = "ArgandClusterView";
            const out = arena.value(type);
            arena.result("argand_text_layout_cluster", handle, sizeSlot(arena, index), pointerSlot(arena, out));
            return readLayoutCluster(this.#runtime, arena, out);
        });
    }
    hit({ x, y }) {
        return this.#call((arena, handle) => {
            const out = arena.value("ArgandCaret");
            arena.result("argand_text_layout_hit", handle, cellPointSlot(arena, { x, y }), pointerSlot(arena, out));
            return readCaret(arena, out);
        });
    }
    caretPosition({ offset, affinity }) {
        return this.#call((arena, handle) => {
            const caret = arena.value("ArgandCaret");
            writeCaret(arena, caret, { offset, affinity });
            const out = arena.value("ArgandCellPoint");
            arena.result("argand_text_layout_caret_position", handle, caret, pointerSlot(arena, out));
            return nativeCellPoint(arena, out);
        });
    }
    close() {
        this.#closed = true;
        this.#destroyIfUnused();
    }
    #destroyIfUnused() {
        if (this.#closed && this.#uses === 0 && this.#handle !== 0) {
            this.#runtime.raw.withArena(arena => arena.call("argand_text_layout_destroy", pointerSlot(arena, this.#handle)));
            this.#handle = 0;
        }
    }
}
function readLayoutCluster(runtime, arena, address) {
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
class OwnedBidi {
    runtime;
    #handle;
    constructor(runtime, handle) {
        this.runtime = runtime;
        this.#handle = handle;
    }
    #call(call) {
        if (this.#handle === 0)
            throw this.runtime.failure(5);
        return this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, this.#handle)));
    }
    get count() {
        return this.#call((arena, handle) => Number(arena.unsigned(arena.call("argand_bidi_count", handle), arena.api.size("size_t"))));
    }
    scalar(index) {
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
    reorderLine(begin, end) {
        return this.#call((arena, handle) => {
            const line = arena.value("ArgandByteSpan");
            setNativeField(arena, line, "ArgandByteSpan", "begin", toU32(begin));
            setNativeField(arena, line, "ArgandByteSpan", "end", toU32(end));
            const type = "ArgandBidiVisual";
            return readNativeRows(arena, "argand_bidi_reorder_line", type, [handle, line], value => ({ ...nativeSourceSpan(arena, value, type), logicalIndex: nativeField(arena, value, type, "logical_index"),
                displayScalar: nativeField(arena, value, type, "display_scalar"), level: nativeField(arena, value, type, "level") }));
        });
    }
    close() {
        if (this.#handle !== 0) {
            this.#call((arena, handle) => arena.call("argand_bidi_destroy", handle));
            this.#handle = 0;
        }
    }
}
function animationCall(runtime, arena, name, ...args) {
    const result = arena.call(name, ...args);
    runtime.check(Number(arena.unsigned(result, arena.api.size("ArgandStatus"))) | 0);
}
function withAnimationValue(runtime, type, bytes, call) {
    return runtime.raw.withArena(arena => {
        const value = arena.value(type);
        if (bytes)
            arena.write(value, bytes);
        return call(arena, value, pointerSlot(arena, value));
    });
}
function playbackFromNative(runtime, arena, address) {
    const type = "ArgandPlayback";
    const bytes = arena.read(address, arena.api.size(type));
    const transition = (name, nowUs, ...times) => withAnimationValue(runtime, type, bytes, (arena, value, pointer) => {
        animationCall(runtime, arena, name, pointer, timeSlot(arena, nowUs), ...times.map(time => timeSlot(arena, time)));
        return playbackFromNative(runtime, arena, value);
    });
    return Object.freeze({
        state: nativeField(arena, address, type, "state"),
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
function springFromNative(runtime, arena, address) {
    const type = "ArgandSpring";
    const bytes = arena.read(address, arena.api.size(type));
    return Object.freeze({
        sample(nowUs, reducedMotion = false) {
            return withAnimationValue(runtime, type, bytes, (arena, _value, pointer) => {
                const sample = "ArgandSpringSample";
                const out = arena.value(sample);
                animationCall(runtime, arena, "argand_spring_sample", pointer, timeSlot(arena, nowUs), boolSlot(arena, reducedMotion), pointerSlot(arena, out));
                return {
                    value: arena.float64(out + arena.api.field(sample, "value").offset),
                    velocity: arena.float64(out + arena.api.field(sample, "velocity").offset),
                    phase: nativeField(arena, out, sample, "phase"),
                };
            });
        },
        retarget(nowUs, target, policy) {
            return withAnimationValue(runtime, type, bytes, (arena, value, pointer) => {
                const policySlot = arena.value("ArgandRetargetPolicy");
                arena.setUnsigned(policySlot, arena.api.size("ArgandRetargetPolicy"), BigInt(toU32(policy)));
                animationCall(runtime, arena, "argand_spring_retarget", pointer, timeSlot(arena, nowUs), floatSlot(arena, target), policySlot);
                return springFromNative(runtime, arena, value);
            });
        },
    });
}
function thermalStore(arena, address) {
    const type = "ArgandThermalStore";
    return { heatCapacity: arena.float64(address + arena.api.field(type, "heat_capacity").offset),
        energy: arena.float64(address + arena.api.field(type, "energy").offset) };
}
function nativeNode(scope, address) {
    return nativeField(scope.arena, address, "ArgandNodeId", "tree") ? scope.adopt(address) : undefined;
}
function nativeGeometry(scope, address) {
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
const propertyKind = { bool: 0, signed: 1, unsigned: 2, real: 3, text: 4, color: 5 };
function propertyReference(scope, node, id) {
    const arena = scope.arena;
    const type = "ArgandPropertyRef";
    const reference = arena.value(type);
    const { offset, size } = arena.api.field(type, "node");
    arena.write(reference + offset, arena.read(scope.node(node), size));
    setNativeField(arena, reference, type, "id", toU32(id));
    return reference;
}
function propertyInput(arena, input) {
    const type = "ArgandValue";
    const address = arena.value(type);
    setNativeField(arena, address, type, "kind", toU32(propertyKind[input.kind]));
    switch (input.kind) {
        case "bool":
            if (typeof input.value !== "boolean")
                throw new TypeError("Expected a Boolean property value");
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
function writePropertyRef(scope, address, property) {
    copyNativeValue(scope.arena, "ArgandPropertyRef", address, propertyReference(scope, property.node, property.id));
}
function propertyRefArray(scope, properties) {
    const arena = scope.arena;
    const type = "ArgandPropertyRef";
    const size = arena.api.size(type);
    const refs = valueArray(arena, type, properties.length);
    for (const [i, property] of properties.entries()) {
        writePropertyRef(scope, refs + i * size, property);
    }
    return refs;
}
function assignmentArray(scope, assignments) {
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
function bindingTargetArray(scope, targets) {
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
const bindingSource = { input: 0, property: 1, computed: 2 };
function bindingValueArray(scope, values, retain) {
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
        }
        else if (value.source === "computed") {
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
function callbackProperties(runtime, frame, index) {
    const arena = frame.arena;
    const args = arena.pointer(frame.argument(index));
    const count = Number(arena.unsigned(frame.argument(index + 1), arena.api.size("size_t")));
    const size = arena.api.size("ArgandValue");
    return Array.from({ length: count }, (_, i) => propertyOutput(runtime, arena, args + i * size));
}
function callbackFailureStatus(runtime, frame, code) {
    if (code === 0)
        throw runtime.failure(1);
    const arena = frame.arena;
    const result = arena.value("ArgandResult");
    arena.setUnsigned(result, arena.api.size("ArgandResult"), BigInt(toI32(code)));
    return frame.returnValue(result);
}
function writeCallbackProperty(frame, outer, index, value) {
    // The callback frame expires before C copies borrowed text.
    const native = propertyInput(outer, value);
    const arena = frame.arena;
    const out = arena.value("ArgandValue");
    copyNativeValue(arena, "ArgandValue", out, native);
    frame.writeOutput(index, out, arena.api.size("ArgandValue"));
}
function bindingEvaluator(runtime, compute, applicationArena) {
    if (typeof compute !== "function")
        throw runtime.failure(1);
    return runtime.raw.callbacks({
        ArgandBindingCompute(frame) {
            const result = synchronousCompositionValue(compute(callbackProperties(runtime, frame, 0)), "Binding compute must return synchronously");
            if (typeof result === "number")
                return callbackFailureStatus(runtime, frame, result);
            writeCallbackProperty(frame, applicationArena(), 2, result);
        },
    });
}
function propertyOutput(runtime, arena, address) {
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
            return { kind: "text", value: runtime.decode(nativeField(arena, view, "ArgandByteView", "data"), nativeField(arena, view, "ArgandByteView", "count")) };
        }
        case propertyKind.color: {
            const { offset, size } = arena.api.field(type, "as.rgba");
            return { kind: "color", value: colorAt(new DataView(arena.read(address + offset, size).buffer), 0) };
        }
        default:
            throw runtime.failure(7);
    }
}
const propertyKindNames = new Map(Object.entries(propertyKind).map(([kind, code]) => [code, kind]));
const propertyInvalidations = new Map(Object.entries(invalidationCode).map(([kind, code]) => [code, kind]));
function propertyProvider(runtime, descriptors, failure) {
    const pending = new Map();
    const id = (frame) => Number(frame.arena.unsigned(frame.argument(0), frame.arena.api.size("ArgandPropertyId")));
    const invoke = (frame, phase, work) => {
        try {
            return runtime.withoutComponentContext(work);
        }
        catch (cause) {
            failure(phase, cause);
            if (phase !== "propertyFinish")
                return callbackFailureStatus(runtime, frame, 9);
        }
    };
    const handlers = runtime.raw.callbacks({
        ArgandPropertyProviderRead(frame) {
            return invoke(frame, "propertyRead", () => {
                const descriptor = descriptors.get(id(frame));
                const value = synchronousCompositionValue(descriptor.read(), "Property read must return synchronously");
                if (typeof value === "number")
                    return callbackFailureStatus(runtime, frame, value);
                const arena = frame.arena;
                return frame.returnValue(arena.call("argand_property_output_set", frame.argument(1), propertyInput(arena, value)));
            });
        },
        ArgandPropertyProviderPrepare(frame) {
            return invoke(frame, "propertyPrepare", () => {
                const prepare = descriptors.get(id(frame)).prepare;
                if (!prepare)
                    return undefined;
                const arena = frame.arena;
                const result = synchronousCompositionValue(prepare(propertyOutput(runtime, arena, frame.argument(1))), "Property preparation must return synchronously");
                if (result === undefined || result === 0)
                    return undefined;
                if (typeof result === "number")
                    return callbackFailureStatus(runtime, frame, result);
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
                const finish = descriptors.get(id(frame)).finish;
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
class OwnedStateSnapshot {
    #runtime;
    #handle;
    #uses = 0;
    #closed = false;
    constructor(runtime, handle) {
        this.#runtime = runtime;
        this.#handle = handle;
    }
    static use(runtime, snapshot, call) {
        if (!snapshot || typeof snapshot !== "object" || !(#handle in snapshot) || snapshot.#runtime !== runtime) {
            throw runtime.failure(1);
        }
        return snapshot.#use(call);
    }
    #use(call) {
        if (this.#closed)
            throw this.#runtime.failure(5);
        this.#uses++;
        try {
            return call(this.#handle);
        }
        finally {
            this.#uses--;
            this.#destroyIfUnused();
        }
    }
    get bytes() {
        return this.#use(handle => this.#runtime.raw.withArena(arena => {
            const view = arena.call("argand_state_snapshot_bytes", pointerSlot(arena, handle));
            return readByteViewBytes(arena, view);
        }));
    }
    #destroyIfUnused() {
        if (!this.#closed || this.#uses || !this.#handle)
            return;
        this.#runtime.raw.withArena(arena => arena.call("argand_state_snapshot_destroy", pointerSlot(arena, this.#handle)));
        this.#handle = 0;
    }
    close() {
        this.#closed = true;
        this.#destroyIfUnused();
    }
}
function importStateSnapshot(runtime, bytes) {
    if (!ArrayBuffer.isView(bytes) || Object.prototype.toString.call(bytes) !== "[object Uint8Array]") {
        throw runtime.failure(1);
    }
    return runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_state_snapshot_import", pointerSlot(arena, 0), arena.byteView(bytes), pointerSlot(arena, out));
        return new OwnedStateSnapshot(runtime, arena.pointer(out));
    });
}
function writeByteSpan(arena, address, span) {
    setNativeField(arena, address, "ArgandByteSpan", "begin", toU32(span.begin));
    setNativeField(arena, address, "ArgandByteSpan", "end", toU32(span.end));
}
function writeStyleTags(arena, address, type, value) {
    setNativeField(arena, address, type, "role", toU64(value.role ?? 0n));
    setNativeField(arena, address, type, "region", toU64(value.region ?? 0n));
}
function writeStyleElement(arena, address, element) {
    const type = "ArgandStyleElement";
    writeStyleTags(arena, address, type, element);
    setNativeField(arena, address, type, "states", toU64(element.states ?? 0n));
}
function writeStyleCondition(arena, address, condition) {
    const type = "ArgandStyleCondition";
    writeStyleTags(arena, address, type, condition);
    setNativeField(arena, address, type, "require", toU64(condition.require ?? 0n));
    setNativeField(arena, address, type, "forbid", toU64(condition.forbid ?? 0n));
}
const styleRelation = { self: 0, parent: 1, ancestor: 2 };
function writeStyleSelector(runtime, arena, address, selector) {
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
function createStyleSheet(runtime, rules) {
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
        arena.result("argand_style_sheet_create", pointerSlot(arena, 0), pointerSlot(arena, data), sizeSlot(arena, entries.length), pointerSlot(arena, out));
        return new OwnedStyleSheet(runtime, arena.pointer(out));
    });
}
class OwnedStyleSheet {
    #runtime;
    #handle;
    #uses = 0;
    #closed = false;
    constructor(runtime, handle) {
        this.#runtime = runtime;
        this.#handle = handle;
    }
    static acquire(runtime, sheet) {
        if (!sheet || typeof sheet !== "object" || !(#handle in sheet) || sheet.#runtime !== runtime) {
            throw runtime.failure(1);
        }
        if (sheet.#closed)
            throw runtime.failure(5);
        sheet.#uses++;
        return {
            handle: sheet.#handle,
            release: () => {
                sheet.#uses--;
                sheet.#destroyIfUnused();
            },
        };
    }
    #destroyIfUnused() {
        if (!this.#closed || this.#uses || !this.#handle)
            return;
        this.#runtime.raw.withArena(arena => arena.call("argand_style_sheet_destroy", pointerSlot(arena, this.#handle)));
        this.#handle = 0;
    }
    close() {
        this.#closed = true;
        this.#destroyIfUnused();
    }
}
function withStyleSheets(runtime, arena, address, sheets, call) {
    const entries = Array.from(sheets);
    const size = arena.api.size("pointer");
    const items = valueArray(arena, "pointer", entries.length);
    const releases = [];
    try {
        for (const [index, sheet] of entries.entries()) {
            const { handle, release } = OwnedStyleSheet.acquire(runtime, sheet);
            releases.push(release);
            arena.setPointer(items + index * size, handle);
        }
        setNativeField(arena, address, "ArgandStyleSheets", "items", items);
        setNativeField(arena, address, "ArgandStyleSheets", "count", entries.length);
        return call();
    }
    finally {
        for (let index = releases.length - 1; index >= 0; index--)
            releases[index]();
    }
}
function writeStylePath(arena, address, path) {
    const type = "ArgandStylePath";
    writeStyleElement(arena, address + arena.api.field(type, "element").offset, path.element ?? {});
    const entries = Array.from(path.ancestors ?? []);
    const size = arena.api.size("ArgandStyleElement");
    const data = valueArray(arena, "ArgandStyleElement", entries.length);
    for (const [i, ancestor] of entries.entries())
        writeStyleElement(arena, data + i * size, ancestor);
    setNativeField(arena, address, type, "ancestors", data);
    setNativeField(arena, address, type, "ancestor_count", entries.length);
}
function writeStyleRegions(arena, address, containerType, regions) {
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
function resolveStyle(runtime, sheets, subject, property) {
    return runtime.raw.withArena(arena => {
        const type = "ArgandStyleSubject";
        const input = arena.value(type);
        writeStylePath(arena, input + arena.api.field(type, "path").offset, subject.path ?? {});
        copyNativeValue(arena, "ArgandByteView", input + arena.api.field(type, "source").offset, arena.byteView(subject.source ?? ""));
        const text = subject.text;
        if (text !== undefined)
            writeByteSpan(arena, input + arena.api.field(type, "text").offset, text);
        setNativeField(arena, input, type, "cluster_id", toU64(subject.clusterId ?? 0n));
        writeStyleRegions(arena, input, type, subject.regions ?? []);
        const nativeSheets = arena.value("ArgandStyleSheets");
        const propertySlot = enumSlot(arena, "ArgandPropertyId", property);
        const matched = boolSlot(arena, false);
        const out = arena.value("ArgandValue");
        return withStyleSheets(runtime, arena, nativeSheets, sheets, () => {
            arena.result("argand_style_resolve", nativeSheets, pointerSlot(arena, input), propertySlot, pointerSlot(arena, matched), pointerSlot(arena, out));
            return arena.unsigned(matched, arena.api.size("_Bool")) !== 0n ? propertyOutput(runtime, arena, out) : undefined;
        });
    });
}
function drawStyledText(runtime, arena, name, view, at, layout, options, styles, beforeDraw) {
    const type = "ArgandTextStyles";
    const spec = arena.value(type);
    const position = cellPointSlot(arena, at);
    const settings = textPaintOptions(runtime, arena, options);
    writeStylePath(arena, spec + arena.api.field(type, "path").offset, styles.path ?? {});
    writeStyleRegions(arena, spec, type, styles.regions ?? []);
    withStyleSheets(runtime, arena, spec + arena.api.field(type, "sheets").offset, styles.sheets, () => {
        beforeDraw?.();
        OwnedTextLayout.use(runtime, layout, handle => arena.result(name, view, position, pointerSlot(arena, handle), settings, pointerSlot(arena, spec)));
    });
}
function intentFieldArray(arena, fields) {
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
function eventIntentInput(arena, intent) {
    const type = "ArgandEventIntentView", viewType = "ArgandIntentView", out = arena.value(type);
    const view = out + arena.api.field(type, "intent").offset;
    setNativeField(arena, view, viewType, "kind", toU32(intent.kind));
    setTextField(arena, view, viewType, "payload", intent.payload);
    if (intent.payloadKind === "fields") {
        setNativeField(arena, out, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS"));
        setNativeField(arena, out, type, "fields", intentFieldArray(arena, intent.fields));
        setNativeField(arena, out, type, "field_count", intent.fields.length);
    }
    return out;
}
function readEventIntent(runtime, arena, address, node) {
    const type = "ArgandEventIntentView";
    const viewType = "ArgandIntentView";
    const intent = address + arena.api.field(type, "intent").offset;
    const view = intent + arena.api.field(viewType, "payload").offset;
    const common = {
        source: node(intent + arena.api.field(viewType, "source").offset),
        kind: nativeField(arena, intent, viewType, "kind"),
        payload: readByteViewBytes(arena, view),
    };
    if (nativeField(arena, address, type, "payload_kind") === 0)
        return { ...common, payloadKind: "bytes" };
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
function readObservedInput(runtime, arena, address) {
    const type = "ArgandEvent";
    const kind = nativeField(arena, address, type, "kind");
    const at = (field) => address + arena.api.field(type, "data." + field).offset;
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
function eventRuleHandlers(runtime, outer, event, predicate, derives) {
    let next = 0;
    const handlers = {};
    if (predicate)
        handlers.ArgandEventPredicate = frame => {
            try {
                const matched = synchronousCompositionValue(predicate(event.observe(), callbackProperties(runtime, frame, 1)), "Event predicate must return synchronously");
                if (typeof matched === "number")
                    return callbackFailureStatus(runtime, frame, matched);
                if (typeof matched !== "boolean")
                    throw new TypeError("Expected a Boolean event predicate");
                frame.writeOutput(3, boolSlot(frame.arena, matched), frame.arena.api.size("_Bool"));
                return undefined;
            }
            catch (cause) {
                event.fail("eventPredicate", cause);
                return callbackFailureStatus(runtime, frame, 9);
            }
        };
    if (derives.length)
        handlers.ArgandEventDerive = frame => {
            try {
                const result = synchronousCompositionValue(derives[next++](event.observe(), callbackProperties(runtime, frame, 1)), "Event derivation must return synchronously");
                if (typeof result === "number")
                    return callbackFailureStatus(runtime, frame, result);
                writeCallbackProperty(frame, outer, 3, result);
                return undefined;
            }
            catch (cause) {
                event.fail("eventDerive", cause);
                return callbackFailureStatus(runtime, frame, 9);
            }
        };
    return runtime.raw.callbacks(handlers);
}
function applyEventRules(runtime, event, rules) {
    const callbacks = [];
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
                    const nodes = { arena, node: (node) => event.node(arena, node) };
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
                if (predicate !== undefined && typeof predicate !== "function")
                    throw runtime.failure(1);
                if (predicate || fields.length) {
                    const handler = eventRuleHandlers(runtime, arena, event, predicate, derives);
                    callbacks.push(handler);
                    setNativeField(arena, address, type, "context", handler.context);
                    if (predicate)
                        setNativeField(arena, address, type, "predicate", handler.function("ArgandEventPredicate"));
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
            arena.result("argand_event_apply_rules", pointerSlot(arena, event.context), pointerSlot(arena, rulesData), sizeSlot(arena, items.length), pointerSlot(arena, emitted));
            return Number(arena.unsigned(emitted, arena.api.size("size_t")));
        });
    }
    finally {
        for (const handler of callbacks)
            handler.close();
    }
}
function readCaret(arena, address) {
    return {
        offset: nativeField(arena, address, "ArgandCaret", "offset"),
        affinity: nativeField(arena, address, "ArgandCaret", "affinity") === 0 ? "leading" : "trailing",
    };
}
function writeCaret(arena, address, caret) {
    setNativeField(arena, address, "ArgandCaret", "offset", toU32(caret.offset));
    setNativeField(arena, address, "ArgandCaret", "affinity", toU32(({ leading: 0, trailing: 1 })[caret.affinity]));
}
const editorMove = {
    previousCluster: 0, nextCluster: 1, lineStart: 2, lineEnd: 3, documentStart: 4, documentEnd: 5,
    rowUp: 6, rowDown: 7, lineFirst: 8, lineLast: 9, wordNext: 10, wordPrevious: 11, wordEnd: 12,
};
function readByteViewBytes(arena, address) {
    return arena.read(nativeField(arena, address, "ArgandByteView", "data"), nativeField(arena, address, "ArgandByteView", "count"));
}
function readByteView(runtime, arena, address) {
    return runtime.decode(nativeField(arena, address, "ArgandByteView", "data"), nativeField(arena, address, "ArgandByteView", "count"));
}
function editorKeyMap(arena, map, registers) {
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
    runtime;
    destroy;
    destroyed;
    #handle;
    #owner;
    #views = 0;
    #closed = false;
    constructor(runtime, handle, destroy, destroyed) {
        this.runtime = runtime;
        this.destroy = destroy;
        this.destroyed = destroyed;
        this.#handle = handle;
    }
    use(call) {
        if (this.#closed)
            throw this.runtime.failure(5);
        this.borrow(this);
        try {
            return call(this.#handle);
        }
        finally {
            this.release(this);
        }
    }
    borrow(owner) {
        if (this.#owner !== undefined && this.#owner !== owner)
            throw this.runtime.failure(6);
        if (this.#owner === this)
            throw this.runtime.failure(6);
        this.#owner = owner;
    }
    release(owner) {
        if (this.#owner === owner)
            this.#owner = undefined;
    }
    retainView(owner) {
        if (this.#closed)
            throw this.runtime.failure(5);
        this.borrow(owner);
        this.#views++;
        return this.#handle;
    }
    dropView() {
        this.#views--;
        this.#destroyClosedHandle();
    }
    close() {
        if (this.#owner === this)
            throw this.runtime.failure(6);
        this.#closed = true;
        this.#destroyClosedHandle();
    }
    #destroyClosedHandle() {
        if (this.#closed && this.#views === 0 && this.#handle) {
            this.runtime.raw.withArena(arena => arena.call(this.destroy, pointerSlot(arena, this.#handle)));
            this.#handle = 0;
            this.destroyed?.();
        }
    }
}
const editorResources = new WeakMap();
const modalResources = new WeakMap();
class OwnedModalEditor {
    #resource;
    #editor;
    #runtime;
    #failures;
    constructor(runtime, handle, editor, registrations, failures) {
        this.#runtime = runtime;
        this.#editor = editor;
        this.#failures = failures;
        this.#resource = new EditorResource(runtime, handle, "argand_modal_editor_destroy", () => {
            for (const registration of registrations)
                registration.close();
            editor.dropView();
        });
        modalResources.set(this, this.#resource);
    }
    #use(call) {
        return this.#resource.use(handle => {
            this.#editor.borrow(this.#resource);
            try {
                return this.#runtime.raw.withArena(arena => {
                    try {
                        return call(arena, pointerSlot(arena, handle));
                    }
                    catch (cause) {
                        const causes = this.#failures.splice(0);
                        if (causes.length)
                            throw new CallError(cause instanceof NativeError ? cause : null, causes);
                        throw cause;
                    }
                });
            }
            finally {
                this.#editor.release(this.#resource);
            }
        });
    }
    input(event, rows) {
        let view;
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
                            }
                            catch (cause) {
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
        }
        finally {
            view?.close();
        }
    }
    get mode() {
        return this.#use((arena, modal) => Number(arena.unsigned(arena.call("argand_modal_editor_mode", modal), 4)));
    }
    setMode(mode) {
        this.#use((arena, modal) => {
            const slot = arena.value("uint32_t");
            arena.setUnsigned(slot, 4, BigInt(toU32(mode)));
            arena.result("argand_modal_editor_set_mode", modal, slot);
        });
    }
    get commandLine() {
        return this.#use((arena, modal) => readByteView(this.#runtime, arena, arena.call("argand_modal_editor_command_line", modal)));
    }
    get message() {
        return this.#use((arena, modal) => readByteView(this.#runtime, arena, arena.call("argand_modal_editor_message", modal)));
    }
    setMessage(message) {
        this.#use((arena, modal) => arena.result("argand_modal_editor_set_message", modal, arena.byteView(message)));
    }
    register(name) {
        return this.#use((arena, modal) => {
            const scalar = name.codePointAt(0);
            if (scalar === undefined || [...name].length !== 1)
                throw this.#runtime.failure(1);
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
    history(redo, steps = 1) {
        this.#use((arena, modal) => {
            const count = arena.value("uint32_t");
            arena.setUnsigned(count, 4, BigInt(toU32(steps)));
            arena.result("argand_modal_editor_history", modal, boolSlot(arena, redo), count);
        });
    }
    close() {
        this.#resource.close();
    }
}
function createModalEditor(runtime, editor, options) {
    const resource = sameRuntimeResource(runtime, editorResources.get(editor));
    const registrations = [], failures = [];
    const host = { raw: runtime.raw, fail: (phase, cause) => failures.push({ phase, cause }),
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
            options.execute.call(options, line, { setMessage(message) {
                    frame.arena.result("argand_modal_editor_set_message", pointerSlot(frame.arena, modal), frame.arena.byteView(message));
                } });
        });
        const out = lasting.value("pointer");
        lasting.result("argand_modal_editor_create", pointerSlot(lasting, 0), pointerSlot(lasting, handle), pointerSlot(lasting, record), pointerSlot(lasting, out));
        // Mode tables and bindings are copied; mode labels, the not-found message and the
        // callbacks are borrowed, so they live as long as the modal editor.
        registrations.push(new Registration(undefined, undefined, [], lasting));
        return new OwnedModalEditor(runtime, lasting.pointer(out), resource, registrations, failures);
    }
    catch (cause) {
        for (const registration of registrations)
            registration.close();
        if (retained)
            resource.dropView();
        lasting.close();
        throw cause;
    }
}
const registerResources = new WeakMap();
function sameRuntimeResource(runtime, resource) {
    if (!resource || resource.runtime !== runtime)
        throw runtime.failure(1);
    return resource;
}
class OwnedEditorRegisters {
    #resource;
    constructor(runtime, handle) {
        this.#resource = new EditorResource(runtime, handle, "argand_editor_registers_destroy");
        registerResources.set(this, this.#resource);
    }
    read(slot) {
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
    write(slot, value) {
        const resource = this.#resource;
        resource.use(handle => resource.runtime.raw.withArena(arena => arena.result("argand_editor_register_write", pointerSlot(arena, handle), sizeSlot(arena, slot), arena.byteView(value))));
    }
    close() { this.#resource.close(); }
}
class OwnedEditor {
    runtime;
    #resource;
    constructor(runtime, handle) {
        this.runtime = runtime;
        this.#resource = new EditorResource(runtime, handle, "argand_editor_destroy");
        editorResources.set(this, this.#resource);
    }
    #call(call) {
        return this.#resource.use(handle => this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle))));
    }
    get value() {
        return this.#call((arena, editor) => readByteView(this.runtime, arena, arena.call("argand_text_bytes", arena.call("argand_editor_text", editor))));
    }
    get selection() {
        return this.#call((arena, editor) => {
            const result = arena.call("argand_editor_selection", editor);
            return {
                anchor: readCaret(arena, result + arena.api.field("ArgandEditorSelection", "anchor").offset),
                active: readCaret(arena, result + arena.api.field("ArgandEditorSelection", "active").offset),
            };
        });
    }
    get selectedText() {
        return this.#call((arena, editor) => readByteView(this.runtime, arena, arena.call("argand_editor_selected_text", editor)));
    }
    setSelection(selection) {
        this.#call((arena, editor) => {
            const type = "ArgandEditorSelection";
            const value = arena.value(type);
            writeCaret(arena, value + arena.api.field(type, "anchor").offset, selection.anchor);
            writeCaret(arena, value + arena.api.field(type, "active").offset, selection.active);
            arena.result("argand_editor_set_selection", editor, value);
        });
    }
    move(direction, extend = false) {
        this.#call((arena, editor) => {
            const type = "ArgandTextMove";
            const value = arena.value(type);
            arena.setUnsigned(value, arena.api.size(type), BigInt(toU32(editorMove[direction])));
            arena.result("argand_editor_move", editor, value, boolSlot(arena, extend));
        });
    }
    selectAt(layout, cell, extend = false) {
        this.#call((arena, editor) => {
            const position = cellPointSlot(arena, cell);
            OwnedTextLayout.use(this.runtime, layout, handle => arena.result("argand_editor_select_at", editor, pointerSlot(arena, handle), position, boolSlot(arena, extend)));
        });
    }
    caretPosition(layout) {
        return this.#call((arena, editor) => {
            const out = arena.value("ArgandCellPoint");
            OwnedTextLayout.use(this.runtime, layout, handle => arena.result("argand_editor_caret_position", editor, pointerSlot(arena, handle), pointerSlot(arena, out)));
            return nativeCellPoint(arena, out);
        });
    }
    get private() {
        return this.#call((arena, editor) => readTruth(arena, arena.call("argand_editor_private", editor)));
    }
    set private(value) {
        this.#call((arena, editor) => arena.result("argand_editor_set_private", editor, boolSlot(arena, value)));
    }
    replaceSelection(value) {
        this.#call((arena, editor) => arena.result("argand_editor_replace_selection", editor, arena.byteView(value)));
    }
    delete(backward) {
        this.#call((arena, editor) => arena.result("argand_editor_delete", editor, boolSlot(arena, backward)));
    }
    setUndoLimit(count) {
        this.#call((arena, editor) => arena.result("argand_editor_set_undo_limit", editor, sizeSlot(arena, count)));
    }
    get undoState() {
        return this.#call((arena, editor) => {
            const out = arena.call("argand_editor_undo_state", editor);
            return { undoCount: nativeField(arena, out, "ArgandEditorUndoState", "undo_count"),
                redoCount: nativeField(arena, out, "ArgandEditorUndoState", "redo_count") };
        });
    }
    #journal(name) {
        return this.#call((arena, editor) => {
            const out = arena.value("_Bool");
            arena.result(name, editor, pointerSlot(arena, out));
            return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
        });
    }
    undo() { return this.#journal("argand_editor_undo"); }
    redo() { return this.#journal("argand_editor_redo"); }
    setHistoryLimit(count) {
        this.#call((arena, editor) => arena.result("argand_editor_set_history_limit", editor, sizeSlot(arena, count)));
    }
    addHistory(value) {
        this.#call((arena, editor) => arena.result("argand_editor_history_add", editor, arena.byteView(value)));
    }
    get historyCount() {
        return this.#call((arena, editor) => Number(arena.unsigned(arena.call("argand_editor_history_count", editor), arena.api.size("size_t"))));
    }
    historyEntry(index) {
        return this.#call((arena, editor) => {
            const out = arena.value("ArgandByteView");
            arena.result("argand_editor_history_entry", editor, sizeSlot(arena, index), pointerSlot(arena, out));
            return readByteView(this.runtime, arena, out);
        });
    }
    stepHistory(older) {
        return this.#call((arena, editor) => {
            const changed = arena.value("_Bool");
            arena.result("argand_editor_history_step", editor, boolSlot(arena, older), pointerSlot(arena, changed));
            return arena.unsigned(changed, arena.api.size("_Bool")) !== 0n;
        });
    }
    handleKey(key, keymap) {
        return this.#call((arena, editor) => {
            const run = (registers) => {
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
            if (registers === undefined)
                return run(0);
            return sameRuntimeResource(this.runtime, registerResources.get(registers)).use(run);
        });
    }
    close() { this.#resource.close(); }
}
function writeTrackRate(arena, address, rate) {
    setNativeField(arena, address, "ArgandTrackRate", "numerator", toU32(rate.numerator));
    setNativeField(arena, address, "ArgandTrackRate", "denominator", toU32(rate.denominator));
}
function writeTrackTime(arena, address, timing) {
    const type = "ArgandTrackTime";
    const { rate, edits = [], quantumUs = 0n } = timing;
    if (rate)
        writeTrackRate(arena, address + arena.api.field(type, "rate").offset, rate);
    const count = toU32(edits.length);
    const editType = "ArgandTrackEdit";
    const size = arena.api.size(editType);
    const array = count ? arena.allocate(count * size) : 0;
    const values = Array.from({ length: count }, (_, index) => edits[index]);
    const kinds = { dwell: 0, skip: 1 };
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
function writeRandomTrack(arena, address, track) {
    const type = "ArgandRandomTrack";
    arena.setFloat64(address + arena.api.field(type, "from").offset, track.from);
    arena.setFloat64(address + arena.api.field(type, "to").offset, track.to);
    setNativeField(arena, address, type, "interval_us", toU64(track.intervalUs));
    setNativeField(arena, address, type, "seed", toU64(track.seed ?? 0n));
    setNativeField(arena, address, type, "stream", toU64(track.stream ?? 0n));
    setNativeField(arena, address, type, "smooth", track.smooth ? 1 : 0);
}
function writeKeyframeTrack(arena, address, track) {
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
function writeTween(arena, address, tween) {
    const type = "ArgandTween";
    arena.setFloat64(address + arena.api.field(type, "from").offset, tween.from);
    arena.setFloat64(address + arena.api.field(type, "to").offset, tween.to);
    setNativeField(arena, address, type, "duration_us", toU64(tween.durationUs));
    setNativeField(arena, address, type, "delay_us", toU64(tween.delayUs ?? 0n));
    setNativeField(arena, address, type, "easing", toU32(tween.easing ?? Easing.linear));
    setNativeField(arena, address, type, "repeat", toU32(tween.repeat ?? Repeat.once));
}
function writeTimelineSource(runtime, arena, address, source) {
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
function writeTimelineNode(runtime, arena, address, node, depth) {
    // Match the native depth limit while marshalling, including cyclic descriptions.
    if (depth === 128)
        throw runtime.failure(2);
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
            if (timing)
                writeTrackTime(arena, clip + arena.api.field(clipType, "timing").offset, timing);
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
function compileTimeline(runtime, options, writeRoot) {
    return runtime.raw.withArena(arena => {
        const node = arena.value("ArgandTimelineNode");
        writeRoot(arena, node);
        const type = "ArgandTimelineOptions";
        const settings = arena.value(type);
        setNativeField(arena, settings, type, "delay_us", toU64(options.delayUs ?? 0n));
        setNativeField(arena, settings, type, "repeat", toU32(options.repeat ?? Repeat.once));
        setNativeField(arena, settings, type, "reverse", options.reverse ? 1 : 0);
        const out = arena.value("pointer");
        arena.result("argand_timeline_create", pointerSlot(arena, 0), pointerSlot(arena, node), pointerSlot(arena, settings), pointerSlot(arena, out));
        return new OwnedTimeline(runtime, arena.pointer(out));
    });
}
class OwnedTimeline {
    runtime;
    #handle;
    constructor(runtime, handle) {
        this.runtime = runtime;
        this.#handle = handle;
    }
    #call(call) {
        if (this.#handle === 0)
            throw this.runtime.failure(5);
        return this.runtime.raw.withArena(arena => call(arena, pointerSlot(arena, this.#handle)));
    }
    get durationUs() {
        return this.#call((arena, handle) => arena.unsigned(arena.call("argand_timeline_duration", handle), arena.api.size("ArgandTimeUs")));
    }
    get channelCount() {
        return this.#call((arena, handle) => Number(arena.unsigned(arena.call("argand_timeline_channel_count", handle), arena.api.size("size_t"))));
    }
    channelAt(index) {
        return this.#call((arena, handle) => {
            const out = arena.value("uint64_t");
            arena.result("argand_timeline_channel_at", handle, sizeSlot(arena, index), pointerSlot(arena, out));
            return arena.unsigned(out, arena.api.size("uint64_t"));
        });
    }
    sample(channel, elapsedUs) {
        return this.#call((arena, handle) => {
            const channelSlot = arena.value("uint64_t"), elapsedSlot = arena.value("ArgandTimeUs");
            arena.setUnsigned(channelSlot, 8, toU64(channel));
            arena.setUnsigned(elapsedSlot, 8, toU64(elapsedUs));
            const type = "ArgandTimelineSample";
            const out = arena.value(type);
            arena.result("argand_timeline_sample", handle, channelSlot, elapsedSlot, pointerSlot(arena, out));
            const wide = (name) => {
                const field = arena.api.field(type, name);
                return arena.unsigned(out + field.offset, field.size);
            };
            return { value: arena.float64(out + arena.api.field(type, "value").offset),
                playheadUs: wide("playhead_us"), sourceUs: wide("source_us"), iteration: wide("iteration"),
                phase: nativeField(arena, out, type, "phase"),
                clipPhase: nativeField(arena, out, type, "clip_phase"),
                direction: nativeField(arena, out, type, "direction", true) };
        });
    }
    close() {
        if (!this.#handle)
            return;
        this.#call((arena, handle) => arena.call("argand_timeline_destroy", handle));
        this.#handle = 0;
    }
}
function contentCells(runtime, arena, cells, count) {
    const type = "ArgandPlacedGlyph", size = arena.api.size(type);
    const native = valueArray(arena, type, count);
    for (let index = 0; index < count; index++) {
        const address = native + index * size;
        const { position, columns, glyph = "", style, owner = 0n } = cells[index];
        if (columns !== 0 && columns !== 1 && columns !== 2)
            throw runtime.failure(1);
        writeCellPoint(arena, address + arena.api.field(type, "position").offset, position);
        copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "glyph").offset, arena.byteView(glyph));
        setNativeField(arena, address, type, "columns", columns);
        writeCellStyle(arena, address + arena.api.field(type, "style").offset, style);
        setNativeField(arena, address, type, "owner", toU64(owner));
    }
    return pointerSlot(arena, native);
}
function imageView(arena, image) {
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
function imageSampling(arena, sampling) {
    const type = "ArgandImageSampling", address = arena.value(type);
    setNativeField(arena, address, type, "filter", toU32(sampling.filter ?? ImageFilter.nearest));
    setNativeField(arena, address, type, "horizontal", toU32(sampling.horizontal ?? PaintAddress.pad));
    setNativeField(arena, address, type, "vertical", toU32(sampling.vertical ?? PaintAddress.pad));
    return address;
}
function parseNativeName(runtime, name, type, operation) {
    if (typeof name !== "string" || name.includes("\0"))
        throw runtime.failure(1);
    const bytes = encoder.encode(name);
    return runtime.raw.withArena(arena => {
        const input = arena.allocate(bytes.length + 1);
        arena.write(input, bytes);
        const out = arena.value(type);
        arena.result(operation, pointerSlot(arena, input), pointerSlot(arena, out));
        return Number(arena.unsigned(out, arena.api.size(type)));
    });
}
function writePaletteRamp(arena, address, ramp) {
    const type = "ArgandPaletteRamp";
    writePalette(arena, address + arena.api.field(type, "palette").offset, ramp.palette);
    setNativeField(arena, address, type, "filter", toU32(ramp.filter ?? PaletteFilter.linear));
    setNativeField(arena, address, type, "address", toU32(ramp.address ?? PaintAddress.pad));
    setNativeField(arena, address, type, "easing", toU32(ramp.easing ?? Easing.linear));
    writeColorInterpolation(arena, address + arena.api.field(type, "interpolation").offset, ramp.interpolation);
}
const rippleNumbers = { firstRadius: "first_radius", lastRadius: "last_radius", width: "width", peak: "peak" };
const rippleTimes = { startUs: "start_us", lifetimeUs: "lifetime_us", spacingUs: "spacing_us" };
function readRippleField(arena, address) {
    const type = "ArgandRippleField";
    const offset = (name) => address + arena.api.field(type, name).offset;
    return {
        kind: "ripple", origin: readContinuousPoint(arena, offset("origin")), aspect: readContinuousPoint(arena, offset("aspect")),
        firstRadius: arena.float64(offset("first_radius")), lastRadius: arena.float64(offset("last_radius")),
        width: arena.float64(offset("width")), peak: arena.float64(offset("peak")),
        startUs: arena.unsigned(offset("start_us"), 8), lifetimeUs: arena.unsigned(offset("lifetime_us"), 8),
        spacingUs: arena.unsigned(offset("spacing_us"), 8), rings: nativeField(arena, address, type, "rings"),
        falloff: nativeField(arena, address, type, "falloff"),
        fade: nativeField(arena, address, type, "fade"),
        maxRings: nativeField(arena, address, type, "max_rings"),
    };
}
function readWaveField(arena, address) {
    const type = "ArgandWaveField";
    const offset = (name) => address + arena.api.field(type, name).offset;
    return { kind: "wave", origin: readContinuousPoint(arena, offset("origin")),
        cyclesPerUnit: readContinuousPoint(arena, offset("cycles_per_unit")), phaseTurns: arena.float64(offset("phase_turns")),
        startUs: arena.unsigned(offset("start_us"), 8), periodUs: arena.unsigned(offset("period_us"), 8) };
}
function fieldPointer(runtime, arena, field) {
    const value = arena.value("ArgandField");
    const kind = field.kind;
    if (kind === "ripple") {
        const type = "ArgandRippleField", address = value + arena.api.field("ArgandField", "as.ripple").offset;
        setNativeField(arena, value, "ArgandField", "kind", Number(arena.api.constant("ARGAND_FIELD_RIPPLE")));
        writeContinuousPoint(arena, address + arena.api.field(type, "origin").offset, field.origin);
        writeContinuousPoint(arena, address + arena.api.field(type, "aspect").offset, field.aspect);
        for (const key of Object.keys(rippleNumbers)) {
            arena.setFloat64(address + arena.api.field(type, rippleNumbers[key]).offset, field[key]);
        }
        for (const key of Object.keys(rippleTimes)) {
            setNativeField(arena, address, type, rippleTimes[key], toU64(field[key]));
        }
        setNativeField(arena, address, type, "rings", toU32(field.rings));
        setNativeField(arena, address, type, "max_rings", toU32(field.maxRings ?? 0));
        setNativeField(arena, address, type, "falloff", toU32(field.falloff));
        setNativeField(arena, address, type, "fade", toU32(field.fade ?? Easing.linear));
    }
    else if (kind === "wave") {
        const type = "ArgandWaveField", address = value + arena.api.field("ArgandField", "as.wave").offset;
        setNativeField(arena, value, "ArgandField", "kind", Number(arena.api.constant("ARGAND_FIELD_WAVE")));
        writeContinuousPoint(arena, address + arena.api.field(type, "origin").offset, field.origin);
        writeContinuousPoint(arena, address + arena.api.field(type, "cycles_per_unit").offset, field.cyclesPerUnit);
        arena.setFloat64(address + arena.api.field(type, "phase_turns").offset, field.phaseTurns);
        setNativeField(arena, address, type, "start_us", toU64(field.startUs));
        setNativeField(arena, address, type, "period_us", toU64(field.periodUs));
    }
    else
        throw runtime.failure(1);
    return pointerSlot(arena, value);
}
function fieldQuerySlot(runtime, arena, query) {
    const type = "ArgandFieldQuery", address = arena.value(type);
    writeContinuousPoint(arena, address + arena.api.field(type, "position").offset, query.position);
    setNativeField(arena, address, type, "now", toU64(query.now));
    setNativeField(arena, address, type, "motion", enumCode(runtime, motionCode, query.motion ?? "full"));
    return address;
}
function fieldInkPointer(arena, ink) {
    const type = "ArgandFieldInk", address = arena.value(type);
    const palette = ink.palette;
    const ramp = palette ? arena.value("ArgandPaletteRamp") : 0;
    if (palette)
        writePaletteRamp(arena, ramp, palette);
    setNativeField(arena, address, type, "palette", ramp);
    setNativeField(arena, address, type, "color", packedColor(ink.color));
    arena.setFloat64(address + arena.api.field(type, "opacity").offset, ink.opacity);
    return pointerSlot(arena, address);
}
function paintSampleSlot(runtime, arena, sample) {
    const type = "ArgandPaintSample";
    const address = arena.value(type);
    const { x, y } = sample.position;
    arena.setFloat64(address + arena.api.field(type, "x").offset, x);
    arena.setFloat64(address + arena.api.field(type, "y").offset, y);
    setNativeField(arena, address, type, "elapsed_us", toU64(sample.elapsedUs ?? 0n));
    setNativeField(arena, address, type, "motion", enumCode(runtime, motionCode, sample.motion ?? "full"));
    return address;
}
function writePaintField(arena, address, field) {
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
function writePaintTrack(arena, address, track) {
    const type = "ArgandPaintTrack";
    for (const name of ["initial", "step", "rate", "minimum", "maximum"]) {
        arena.setFloat64(address + arena.api.field(type, name).offset, track[name] ?? 0);
    }
    setNativeField(arena, address, type, "period_us", toU64(track.periodUs ?? 0n));
    setNativeField(arena, address, type, "boundary", toU32(track.boundary ?? 0));
    setNativeField(arena, address, type, "easing", toU32(track.easing ?? 0));
    setNativeField(arena, address, type, "seed", toU32(track.seed ?? 0));
}
function effectsArray(arena, effects) {
    if (!effects?.length)
        return 0;
    const type = "ArgandColorEffect", size = arena.api.size(type), base = arena.allocate(size * effects.length);
    effects.forEach((effect, index) => {
        setNativeField(arena, base + index * size, type, "kind", toU32(effect.kind));
        arena.setFloat64(base + index * size + arena.api.field(type, "amount").offset, effect.amount);
    });
    return base;
}
function paintSourceAddress(runtime, arena, paint) {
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
            if (paint.field)
                writePaintField(arena, address + arena.api.field(type, "field").offset, paint.field);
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
function writeTextPaintStyle(runtime, arena, address, style) {
    const type = "ArgandTextPaintStyle";
    const { color, foreground, background } = style;
    writeCellStyle(arena, address + arena.api.field(type, "color").offset, color);
    setNativeField(arena, address, type, "owner", toU64(style.owner ?? 0n));
    if (foreground !== undefined)
        setNativeField(arena, address, type, "foreground", paintSourceAddress(runtime, arena, foreground));
    if (background !== undefined)
        setNativeField(arena, address, type, "background", paintSourceAddress(runtime, arena, background));
    if (style.link !== undefined)
        copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "link").offset, arena.byteView(style.link));
    setNativeField(arena, address, type, "letters", toU32(style.letters ?? 0));
}
function textPaintOptions(runtime, arena, options) {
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
function writeTrackSchedule(arena, address, schedule = {}) {
    const type = "ArgandTrackSchedule";
    setNativeField(arena, address, type, "stagger_us", toU64(schedule.staggerUs ?? 0n));
    setNativeField(arena, address, type, "jitter_us", toU64(schedule.jitterUs ?? 0n));
    setNativeField(arena, address, type, "duration_variation_us", toU64(schedule.durationVariationUs ?? 0n));
    setNativeField(arena, address, type, "batch_size", toU64(schedule.batchSize ?? 0n));
    setNativeField(arena, address, type, "seed", toU64(schedule.seed ?? 0n));
}
function textEffectAddress(arena, effect) {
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
    if (effect.orderFrom !== undefined)
        writeContinuousPoint(arena, out + arena.api.field(type, "order_from").offset, effect.orderFrom);
    setNativeField(arena, out, type, "order_reverse", effect.orderReverse ? 1 : 0);
    setNativeField(arena, out, type, "order_span_us", toU64(effect.orderSpanUs ?? 0n));
    if (effect.path !== undefined)
        writeTextPath(arena, out + arena.api.field(type, "path").offset, effect.path);
    if (effect.light !== undefined)
        writeTextLight(arena, out + arena.api.field(type, "light").offset, effect.light);
    if (effect.sparks !== undefined)
        writeTextSparks(arena, out + arena.api.field(type, "sparks").offset, effect.sparks);
    writeRecords(arena, out, type, "extras", "extra_count", "ArgandTextExtra", effect.extras, writeTextExtra);
    return out;
}
/** Writes an array of records and the pointer and count that lead to it. */
function writeRecords(arena, address, type, field, countField, itemType, items, write) {
    const count = toU32(items?.length ?? 0);
    if (!count)
        return;
    const size = arena.api.size(itemType);
    const array = arena.allocate(count * size);
    for (let index = 0; index < count; index++)
        write(arena, array + index * size, items[index]);
    setNativeField(arena, address, type, field, array);
    setNativeField(arena, address, type, countField, count);
}
function writeUtf8(arena, address, text) {
    copyNativeValue(arena, "ArgandByteView", address, arena.byteView(text));
}
function writeColor(arena, address, color) {
    copyNativeValue(arena, "ArgandRgba", address, rgbaSlot(arena, color));
}
function writeNumber(arena, address, type, field, value) {
    arena.setFloat64(address + arena.api.field(type, field).offset, value ?? 0);
}
function writeTextWaypoint(arena, address, point) {
    const type = "ArgandTextWaypoint";
    const places = ["home", "box", "ring", "here", "other", "otherRow"];
    setNativeField(arena, address, type, "across", choiceCode(arena, places, point.across));
    setNativeField(arena, address, type, "down", choiceCode(arena, places, point.down));
    for (const [field, value] of [["share", point.share], ["offset", point.offset], ["scatter", point.scatter],
        ["stray", point.stray]])
        if (value !== undefined)
            writeContinuousPoint(arena, address + arena.api.field(type, field).offset, value);
    writeNumber(arena, address, type, "radius", point.radius);
    writeNumber(arena, address, type, "angle_degrees", point.angleDegrees);
    writeNumber(arena, address, type, "angle_scatter_degrees", point.angleScatterDegrees);
}
function writeTextLeg(arena, address, leg) {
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
function writeTextPath(arena, address, path) {
    const type = "ArgandTextPath";
    if (path.start !== undefined)
        writeTextWaypoint(arena, address + arena.api.field(type, "start").offset, path.start);
    writeRecords(arena, address, type, "legs", "count", "ArgandTextLeg", path.legs, writeTextLeg);
    setNativeField(arena, address, type, "group", choiceCode(arena, ["letter", "word", "row", "column", "all"], path.group));
    setNativeField(arena, address, type, "rings", toU32(path.rings ?? 0));
    setNativeField(arena, address, type, "shown", path.shown ? 1 : 0);
    writeNumber(arena, address, type, "fade", path.fade);
}
function writeTextLight(arena, address, light) {
    const type = "ArgandTextLight";
    setNativeField(arena, address, type, "count", toU32(light.count ?? 0));
    writeNumber(arena, address, type, "radius", light.radius);
    writeNumber(arena, address, type, "soft", light.soft);
    writeNumber(arena, address, type, "rest", light.rest);
    if (light.color !== undefined)
        writeColor(arena, address + arena.api.field(type, "color").offset, light.color);
    setNativeField(arena, address, type, "wander_us", toU64(light.wanderUs ?? 0n));
    setNativeField(arena, address, type, "duration_us", toU64(light.durationUs ?? 0n));
    setNativeField(arena, address, type, "open_us", toU64(light.openUs ?? 0n));
    setNativeField(arena, address, type, "flash_every_us", toU64(light.flashEveryUs ?? 0n));
    setNativeField(arena, address, type, "flash_us", toU64(light.flashUs ?? 0n));
}
function writeTextSparks(arena, address, sparks) {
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
function writeTextExtra(arena, address, extra) {
    const type = "ArgandTextExtra";
    writeRecords(arena, address, type, "glyphs", "glyph_count", "ArgandByteView", extra.glyphs, writeUtf8);
    setNativeField(arena, address, type, "glyph_us", toU64(extra.glyphUs ?? 0n));
    setNativeField(arena, address, type, "count", toU32(extra.count ?? 0));
    setNativeField(arena, address, type, "writes", extra.writes ? 1 : 0);
    if (extra.path !== undefined)
        writeTextPath(arena, address + arena.api.field(type, "path").offset, extra.path);
    setNativeField(arena, address, type, "start_us", toU64(extra.startUs ?? 0n));
    setNativeField(arena, address, type, "step_us", toU64(extra.stepUs ?? 0n));
    setNativeField(arena, address, type, "jitter_us", toU64(extra.jitterUs ?? 0n));
    if (extra.offset !== undefined)
        writeContinuousPoint(arena, address + arena.api.field(type, "offset").offset, extra.offset);
    writeRecords(arena, address, type, "colors", "color_count", "ArgandRgba", extra.colors, writeColor);
    writeNumber(arena, address, type, "dim", extra.dim);
}
/** The index of an optional choice name; omission is the zero constant. */
function choiceCode(arena, names, value) {
    if (value === undefined)
        return 0;
    const index = names.indexOf(value);
    if (index < 0)
        throw arena.error(1);
    return index;
}
function readTextEffectSample(runtime, arena, address) {
    const type = "ArgandTextEffectSample";
    const field = (name, signed = false) => nativeField(arena, address, type, name, signed);
    const wide = (name) => {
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
function textEffectClock(arena, sample) {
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
function readTextPose(arena, address, glyph) {
    const type = "ArgandTextPose";
    return {
        glyph,
        offset: readContinuousPoint(arena, address + arena.api.field(type, "offset").offset),
        opacity: arena.float64(address + arena.api.field(type, "opacity").offset),
        hueDegrees: arena.float64(address + arena.api.field(type, "hue_degrees").offset),
    };
}
function writeTextPose(arena, address, pose) {
    const type = "ArgandTextPose";
    writeContinuousPoint(arena, address + arena.api.field(type, "offset").offset, pose.offset);
    arena.setFloat64(address + arena.api.field(type, "opacity").offset, pose.opacity);
    arena.setFloat64(address + arena.api.field(type, "hue_degrees").offset, pose.hueDegrees);
}
function textMotionSlot(arena, motion) {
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
function transformText(runtime, paintArena, transform, schedule) {
    const handlers = {};
    if (schedule)
        handlers.ArgandTextSchedule = frame => {
            const arena = frame.arena;
            const sample = readTextEffectSample(runtime, arena, arena.pointer(frame.argument(0)));
            const slot = arena.pointer(frame.argument(1)), type = "ArgandTextSlot";
            const current = { startUs: arena.float64(slot + arena.api.field(type, "start_us").offset),
                durationUs: arena.float64(slot + arena.api.field(type, "duration_us").offset) };
            const next = synchronousCompositionValue(schedule(sample, current), "Text schedule hooks must return synchronously");
            if (!next)
                return;
            const out = arena.value(type);
            arena.setFloat64(out + arena.api.field(type, "start_us").offset, next.startUs);
            arena.setFloat64(out + arena.api.field(type, "duration_us").offset, next.durationUs);
            frame.writeOutput(1, out, arena.api.size(type));
        };
    if (transform)
        handlers.ArgandTextTransform = frame => {
            const arena = frame.arena;
            const sample = readTextEffectSample(runtime, arena, arena.pointer(frame.argument(0)));
            const source = arena.pointer(frame.argument(1));
            const type = "ArgandTextPose";
            const glyphField = arena.api.field(type, "glyph");
            const glyph = readByteView(runtime, arena, source + glyphField.offset);
            const initial = readTextPose(arena, source, glyph);
            const pose = synchronousCompositionValue(transform(sample, initial), "Text transform must return synchronously");
            if (pose === undefined)
                return;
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
function drawTextEffect(runtime, arena, name, target, at, layout, options, effect, beforeDraw) {
    const position = cellPointSlot(arena, at);
    const settings = textPaintOptions(runtime, arena, options);
    const native = textEffectAddress(arena, effect);
    const transform = effect.transform, schedule = effect.scheduleHook;
    let callback;
    try {
        if (transform !== undefined || schedule !== undefined) {
            if ((transform !== undefined && typeof transform !== "function") || (schedule !== undefined && typeof schedule !== "function")) {
                throw runtime.failure(1);
            }
            callback = transformText(runtime, arena, transform, schedule);
            if (transform)
                setNativeField(arena, native, "ArgandTextEffect", "transform", callback.function("ArgandTextTransform"));
            if (schedule)
                setNativeField(arena, native, "ArgandTextEffect", "schedule_hook", callback.function("ArgandTextSchedule"));
            setNativeField(arena, native, "ArgandTextEffect", "context", callback.context);
        }
        OwnedTextLayout.use(runtime, layout, handle => {
            beforeDraw?.();
            arena.result(name, target, position, pointerSlot(arena, handle), settings, pointerSlot(arena, native));
        });
    }
    catch (error) {
        const failures = callback?.takeErrors();
        if (failures?.length) {
            throw new CallError(error instanceof NativeError ? error : null, failures.map(cause => ({ phase: "paint", cause })));
        }
        throw error;
    }
    finally {
        callback?.close();
    }
}
function controlStyle(arena, style) {
    if (style === undefined)
        return pointerSlot(arena, 0);
    const type = "ArgandControlStyle";
    const address = arena.value(type);
    for (const name of ["normal", "focused", "engaged"]) {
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
        if (!Object.hasOwn(wrapCode, style.wrap))
            throw arena.error(1);
        setNativeField(arena, address, type, "wrap", wrapCode[style.wrap]);
    }
    return pointerSlot(arena, address);
}
function notificationOptions(runtime, arena, notification) {
    const type = "ArgandNotificationOptions";
    const options = arena.call("argand_notification_options_default");
    const { id, title, message, dismissLabel, actions = [], expiresAt = 0n, columns, messageRows, style, dismissible, dismissOnAction, maxActions } = notification;
    const count = actions.length;
    if (count > (toU32(maxActions ?? 0) || Number(arena.api.constant("ARGAND_NOTIFICATION_MAX_ACTIONS"))))
        throw runtime.failure(2);
    setNativeField(arena, options, type, "max_actions", toU32(maxActions ?? 0));
    setNativeField(arena, options, type, "id", toU64(id));
    setNativeField(arena, options, type, "expires_at", toU64(expiresAt));
    for (const [name, text] of [["title", title], ["message", message], ["dismiss_label", dismissLabel]]) {
        if (text !== undefined) {
            const field = options + arena.api.field(type, name).offset;
            copyNativeValue(arena, "ArgandByteView", field, arena.byteView(text));
        }
    }
    if (columns !== undefined)
        setNativeField(arena, options, type, "columns", toU32(columns));
    if (messageRows !== undefined)
        setNativeField(arena, options, type, "message_rows", toU32(messageRows));
    if (dismissible !== undefined)
        setNativeField(arena, options, type, "dismissible", Number(dismissible));
    if (dismissOnAction !== undefined)
        setNativeField(arena, options, type, "dismiss_on_action", Number(dismissOnAction));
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
function unsignedNativeField(arena, address, type, name) {
    const { offset, size } = arena.api.field(type, name);
    return arena.unsigned(address + offset, size);
}
function choiceIndex(index) {
    if (index === undefined)
        return choiceNone;
    if (index === choiceNone)
        throw new RangeError("The maximum size_t is reserved for no selection");
    return toU32(index);
}
function choiceOptions(arena, choice) {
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
function menuItems(arena, source) {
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
function menuOptions(arena, menu) {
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
function paletteCommandOptions(arena, palette) {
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
function tabsOptions(arena, tabs) {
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
function toastsOptions(arena, toasts) {
    const type = "ArgandToastsOptions";
    const address = arena.value(type);
    setNativeField(arena, address, type, "corner", toU32(toasts.corner ?? 0));
    setNativeField(arena, address, type, "shown", toU32(toasts.shown ?? 0));
    setNativeField(arena, address, type, "gap", toU32(toasts.gap ?? 0));
    setNativeField(arena, address, type, "margin", toU32(toasts.margin ?? 0));
    return pointerSlot(arena, address);
}
function pagesOptions(arena, pages) {
    const type = "ArgandPagesOptions";
    const address = arena.value(type);
    setNativeField(arena, address, type, "count", toU32(pages.count));
    setNativeField(arena, address, type, "current", toU32(pages.current ?? 0));
    setNativeField(arena, address, type, "ascii", pages.ascii ? 1 : 0);
    setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, pages.style)));
    return pointerSlot(arena, address);
}
function breadcrumbOptions(arena, breadcrumb) {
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
function accordionOptions(arena, accordion) {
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
function sliderOptions(arena, slider) {
    const type = "ArgandSliderOptions";
    const address = arena.value(type);
    for (const [name, value] of [["minimum", slider.minimum], ["maximum", slider.maximum], ["step", slider.step],
        ["page", slider.page], ["value", slider.value], ["high", slider.high]])
        arena.setFloat64(address + arena.api.field(type, name).offset, value ?? 0);
    setNativeField(arena, address, type, "range", slider.range ? 1 : 0);
    setNativeField(arena, address, type, "vertical", slider.vertical ? 1 : 0);
    setNativeField(arena, address, type, "show_value", slider.showValue ? 1 : 0);
    setNativeField(arena, address, type, "ascii", slider.ascii ? 1 : 0);
    setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, slider.style)));
    return pointerSlot(arena, address);
}
function tooltipOptions(arena, tooltips) {
    const type = "ArgandTooltipOptions";
    const address = arena.value(type);
    setNativeField(arena, address, type, "delay_us", toU64(tooltips.delayUs ?? 0n));
    setNativeField(arena, address, type, "width", toU32(tooltips.width ?? 0));
    setNativeField(arena, address, type, "below", tooltips.below ? 1 : 0);
    setNativeField(arena, address, type, "style", arena.pointer(controlStyle(arena, tooltips.style)));
    return pointerSlot(arena, address);
}
function splitOptions(arena, split) {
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
function tableState(arena, state) {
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
function labelOptions(arena, value, style, link, letters, keys) {
    const address = arena.value("ArgandLabelOptions");
    writeLabel(arena, address, value, style, link, letters);
    setNativeField(arena, address, "ArgandLabelOptions", "keys", keys ? 1 : 0);
    return pointerSlot(arena, address);
}
function gradientTextOptions(arena, text) {
    return gradientText(arena, text, label => writeLabel(arena, label, text.text, text.style ?? defaultStyle, text.link ?? "", text.letters ?? 0));
}
function writeLabel(arena, address, value, style, link, letters) {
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
function codeLanguages(arena, languages) {
    const type = "ArgandCodeLanguage", size = arena.api.size(type);
    const first = languages.length ? arena.allocate(languages.length * size) : 0;
    languages.forEach((own, index) => {
        const entry = first + index * size;
        for (const [name, list] of [["names", own.names], ["keywords", own.keywords], ["types", own.types], ["constants", own.constants],
            ["comments", own.comments], ["comment_pairs", own.commentPairs], ["strings", own.strings],
            ["long_strings", own.longStrings], ["raw_strings", own.rawStrings], ["characters", own.characters],
            ["marks", own.marks]])
            copyNativeValue(arena, "ArgandByteView", entry + arena.api.field(type, name).offset, arena.byteView(list ?? ""));
        for (const [name, set] of [["nested_comments", own.nestedComments], ["capital_types", own.capitalTypes], ["keys", own.keys],
            ["any_case", own.anyCase]])
            setNativeField(arena, entry, type, name, set ? 1 : 0);
    });
    return first;
}
function widthPolicy(arena, address, type, style) {
    const width = address + arena.api.field(type, "width").offset;
    setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", style.ambiguousWidth ?? 1);
    setNativeField(arena, width, "ArgandWidthPolicy", "emoji", style.emojiWidth ?? 2);
}
function codeStyle(arena, style) {
    const type = "ArgandCodeStyle", address = arena.value(type);
    const first = address + arena.api.field(type, "foreground").offset;
    [style.plain, style.comment, style.keyword, style.type, style.constant, style.string, style.number, style.name, style.function].forEach((color, index) => {
        if (color)
            arena.setUnsigned(first + 4 * index, 4, BigInt(packedColor(color)));
    });
    if (style.background)
        setNativeField(arena, address, type, "background", packedColor(style.background));
    if (style.numbers)
        setNativeField(arena, address, type, "numbers", packedColor(style.numbers));
    widthPolicy(arena, address, type, style);
    return address;
}
function codeOptions(arena, code) {
    const type = "ArgandCodeOptions", address = arena.value(type), languages = code.languages ?? [];
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "text").offset, arena.byteView(code.text));
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "language").offset, arena.byteView(code.language ?? ""));
    setNativeField(arena, address, type, "languages", codeLanguages(arena, languages));
    setNativeField(arena, address, type, "language_count", languages.length);
    if (code.style)
        setNativeField(arena, address, type, "style", codeStyle(arena, code.style));
    setNativeField(arena, address, type, "wrap", code.wrap ? 1 : 0);
    setNativeField(arena, address, type, "numbers", code.numbers ? 1 : 0);
    setNativeField(arena, address, type, "first_number", toU32(code.firstNumber ?? 0));
    setNativeField(arena, address, type, "tab_stop", toU32(code.tabStop ?? 0));
    setNativeField(arena, address, type, "max_bytes", toU32(code.maxBytes ?? 0));
    return pointerSlot(arena, address);
}
function markdownStyle(arena, style) {
    const type = "ArgandMarkdownStyle", address = arena.value(type), headings = style.headings ?? [];
    if (headings.length > 6)
        throw new RangeError("There are six headings");
    for (const [name, color] of [["text", style.text], ["marks", style.marks], ["strong", style.strong], ["emphasis", style.emphasis],
        ["strike", style.strike], ["link", style.link], ["code", style.code], ["code_background", style.codeBackground],
        ["background", style.background]])
        if (color)
            setNativeField(arena, address, type, name, packedColor(color));
    const first = address + arena.api.field(type, "heading").offset;
    headings.forEach((color, index) => arena.setUnsigned(first + 4 * index, 4, BigInt(packedColor(color))));
    if (style.blocks)
        setNativeField(arena, address, type, "blocks", codeStyle(arena, style.blocks));
    widthPolicy(arena, address, type, style);
    return address;
}
function markdownOptions(arena, markdown) {
    const type = "ArgandMarkdownOptions", address = arena.value(type), languages = markdown.languages ?? [];
    copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "text").offset, arena.byteView(markdown.text ?? ""));
    setNativeField(arena, address, type, "open", markdown.open ? 1 : 0);
    if (markdown.style)
        setNativeField(arena, address, type, "style", markdownStyle(arena, markdown.style));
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
function tableOptions(arena, table) {
    const type = "ArgandTableOptions";
    const address = arena.value(type);
    const rows = table.rows ?? [];
    const columns = toU32(table.columns.length);
    const count = toU32(columns * rows.length);
    if (rows.some(row => row.length !== columns))
        throw new RangeError("Every row needs one cell per column");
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
        if (column.ink)
            setNativeField(arena, entry, columnType, "ink", packedColor(column.ink));
        setNativeField(arena, entry, columnType, "least", toU32(column.least ?? 0));
        setNativeField(arena, entry, columnType, "hide", toU32(column.hide ?? 0));
    });
    const links = table.links;
    if (links && (links.length !== rows.length || links.some(row => row.length !== columns)))
        throw new RangeError("links has the shape of rows");
    const views = (values) => {
        const size = arena.api.size("ArgandByteView"), out = count ? arena.allocate(count * size) : 0;
        let offset = out;
        for (const row of values)
            for (const value of row) {
                copyNativeValue(arena, "ArgandByteView", offset, arena.byteView(value));
                offset += size;
            }
        return out;
    };
    setNativeField(arena, address, type, "columns", specs);
    setNativeField(arena, address, type, "column_count", columns);
    setNativeField(arena, address, type, "cells", views(rows));
    if (links)
        setNativeField(arena, address, type, "links", views(links));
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
    if (table.linkForeground)
        setNativeField(arena, address, type, "link_foreground", packedColor(table.linkForeground));
    setNativeField(arena, address, type, "header_letters", toU32(table.headerLetters ?? 0));
    if (table.source)
        setNativeField(arena, address, type, "source", rowSourceHandle(arena, table.source));
    setNativeField(arena, address, type, "follow", table.follow ? 1 : 0);
    const states = table.states ?? [], markType = "ArgandTableStateMark", marks = valueArray(arena, markType, states.length);
    states.forEach((state, index) => {
        const entry = marks + index * arena.api.size(markType);
        setTextField(arena, entry, markType, "name", state.name);
        setTextField(arena, entry, markType, "mark", state.mark ?? "");
        if (state.ink)
            setNativeField(arena, entry, markType, "ink", packedColor(state.ink));
    });
    setNativeField(arena, address, type, "states", marks);
    setNativeField(arena, address, type, "state_count", states.length);
    setNativeField(arena, address, type, "select_cells", table.selectCells ? 1 : 0);
    setNativeField(arena, address, type, "sideways", table.sideways ? 1 : 0);
    setNativeField(arena, address, type, "pinned_columns", toU32(table.pinnedColumns ?? 0));
    setNativeField(arena, address, type, "resizable", table.resizable ? 1 : 0);
    setNativeField(arena, address, type, "bare", table.bare ? 1 : 0);
    if (table.state !== undefined)
        setNativeField(arena, address, type, "state", tableState(arena, table.state));
    if (table.style !== undefined) {
        const styleType = "ArgandTableStyle", style = arena.value(styleType);
        for (const [name, colors] of [["header", table.style.focused], ["normal", table.style.normal],
            ["selected", table.style.engaged]])
            writeCellStyle(arena, style + arena.api.field(styleType, name).offset, colors);
        const width = style + arena.api.field(styleType, "width").offset;
        setNativeField(arena, width, "ArgandWidthPolicy", "ambiguous", table.style.ambiguousWidth ?? 1);
        setNativeField(arena, width, "ArgandWidthPolicy", "emoji", table.style.emojiWidth ?? 2);
        setNativeField(arena, address, type, "style", style);
    }
    return pointerSlot(arena, address);
}
function progressOptions(arena, progress) {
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
function timedIndicator(arena, type, style, phaseUs, flag, value) {
    const address = arena.value(type);
    writeCellStyle(arena, address + arena.api.field(type, "style").offset, style);
    setNativeField(arena, address, type, "phase_us", toU64(phaseUs ?? 0n));
    setNativeField(arena, address, type, flag, value ? 1 : 0);
    return address;
}
function cursorOptions(arena, cursor) {
    const type = "ArgandCursorOptions";
    const address = timedIndicator(arena, type, cursor.style, cursor.phaseUs, "visible", cursor.visible);
    writeGlyph(arena, address + arena.api.field(type, "glyph").offset, cursor.glyph);
    return address;
}
function waitOptions(arena, wait) {
    const type = "ArgandWaitOptions";
    const address = timedIndicator(arena, type, wait.style, wait.phaseUs, "ascii", wait.ascii ?? false);
    writePattern(arena, address + arena.api.field(type, "frames").offset, wait.frames);
    if (wait.sequence !== undefined) {
        copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "sequence").offset, arena.byteView(wait.sequence));
    }
    if (wait.ink !== undefined)
        setNativeField(arena, address, type, "ink", packedColor(wait.ink));
    if (wait.inkAlpha !== undefined)
        arena.setFloat64(address + arena.api.field(type, "ink_alpha").offset, wait.inkAlpha);
    return address;
}
function scrollbarOptions(arena, bar) {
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
    ["focusedThumbGlyph", "focused_thumb_glyph"], ["focusedTrackGlyph", "focused_track_glyph"]];
function writeBoxItem(arena, address, item) {
    const type = "ArgandBoxItem";
    writeExtent(arena, address + arena.api.field(type, "columns").offset, item?.columns);
    writeExtent(arena, address + arena.api.field(type, "rows").offset, item?.rows);
    setNativeField(arena, address, type, "grow_columns", item?.growColumns ? 1 : 0);
    setNativeField(arena, address, type, "grow_rows", item?.growRows ? 1 : 0);
}
function boxLayout(runtime, arena, layout) {
    const type = "ArgandBoxLayout", address = arena.value(type);
    setNativeField(arena, address, type, "kind", enumCode(runtime, boxKind, layout.kind ?? "row"));
    setNativeField(arena, address, type, "gap", toU32(layout.gap ?? 0));
    setNativeField(arena, address, type, "horizontal", enumCode(runtime, textAlignCode, layout.horizontal ?? "start"));
    setNativeField(arena, address, type, "vertical", enumCode(runtime, textAlignCode, layout.vertical ?? "start"));
    const padding = address + arena.api.field(type, "padding").offset;
    for (const side of ["left", "top", "right", "bottom"]) {
        setNativeField(arena, padding, "ArgandBoxInsets", side, toU32(layout.padding?.[side] ?? 0));
    }
    writeBoxItem(arena, address + arena.api.field(type, "fallback").offset, layout.fallback);
    const items = layout.items ?? [];
    const count = toU32(items.length);
    if (count) {
        const itemType = "ArgandBoxItem", size = arena.api.size(itemType);
        const data = valueArray(arena, itemType, count);
        for (let index = 0; index < count; index++)
            writeBoxItem(arena, data + index * size, items[index]);
        setNativeField(arena, address, type, "items", data);
        setNativeField(arena, address, type, "item_count", count);
    }
    if (layout.offset)
        writeCellPoint(arena, address + arena.api.field(type, "offset").offset, layout.offset);
    return address;
}
function ruleOptions(arena, rule) {
    const type = "ArgandRuleOptions", address = arena.value(type);
    setNativeField(arena, address, type, "vertical", rule.vertical ? 1 : 0);
    setNativeField(arena, address, type, "ascii", rule.ascii ? 1 : 0);
    writeCellStyle(arena, address + arena.api.field(type, "color").offset, rule.style ?? defaultStyle);
    writePattern(arena, address + arena.api.field(type, "pattern").offset, rule.pattern);
    return address;
}
function panelOptions(arena, panel) {
    const type = "ArgandPanelOptions";
    const address = arena.value(type);
    if (panel.fill)
        setNativeField(arena, address, type, "fill", packedColor(panel.fill));
    setNativeField(arena, address, type, "framed", Number(Boolean(panel.framed)));
    setNativeField(arena, address, type, "ascii", Number(Boolean(panel.ascii)));
    if (panel.border)
        writeCellStyle(arena, address + arena.api.field(type, "border").offset, panel.border);
    const padding = address + arena.api.field(type, "padding").offset;
    for (const side of ["left", "top", "right", "bottom"]) {
        setNativeField(arena, padding, "ArgandBoxInsets", side, toU32(panel.padding?.[side] ?? 0));
    }
    if (panel.title !== undefined) {
        writePanelTitle(arena, address, panel.title, panel.titleStyle ?? defaultStyle);
    }
    writeBorder(arena, address + arena.api.field(type, "glyphs").offset, panel.glyphs);
    setNativeField(arena, address, type, "title_inset", toU32(panel.titleInset ?? 0));
    return pointerSlot(arena, address);
}
function writePanelTitle(arena, panel, value, palette) {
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
function viewportOptions(arena, viewport) {
    const type = "ArgandViewportOptions";
    const address = arena.value(type);
    setNativeField(arena, address, type, "scroll_columns", Number(Boolean(viewport.scrollColumns)));
    setNativeField(arena, address, type, "scroll_rows", Number(Boolean(viewport.scrollRows)));
    const offset = address + arena.api.field(type, "requested").offset;
    setNativeField(arena, offset, "ArgandCellSize", "columns", toU32(viewport.requested?.columns ?? 0));
    setNativeField(arena, offset, "ArgandCellSize", "rows", toU32(viewport.requested?.rows ?? 0));
    return address;
}
function writeWindowPlacement(arena, address, placement) {
    const type = "ArgandWindowPlacement";
    writeNativeBounds(arena, address + arena.api.field(type, "floating").offset, placement.floating);
    setNativeField(arena, address, type, "mode", toU32(windowModes.indexOf(placement.mode ?? "normal")));
    setNativeField(arena, address, type, "dock", toU32(windowDocks.indexOf(placement.dock ?? "float")));
    setNativeField(arena, address, type, "dock_extent", toU32(placement.dockExtent ?? 0));
}
function writePlotBounds(arena, address, bounds) {
    for (const axis of ["x", "y"]) {
        const target = address + arena.api.field("ArgandPlotBounds", axis).offset;
        arena.setFloat64(target + arena.api.field("ArgandPlotDomain", "min").offset, bounds[axis].min);
        arena.setFloat64(target + arena.api.field("ArgandPlotDomain", "max").offset, bounds[axis].max);
    }
}
function writeContinuousPoint(arena, address, point) {
    arena.setFloat64(address + arena.api.field("ArgandPoint", "x").offset, point.x);
    arena.setFloat64(address + arena.api.field("ArgandPoint", "y").offset, point.y);
}
function readContinuousPoint(arena, address) {
    return { x: arena.float64(address + arena.api.field("ArgandPoint", "x").offset),
        y: arena.float64(address + arena.api.field("ArgandPoint", "y").offset) };
}
function nativePath(arena, path) {
    const points = path.points;
    const count = toU32(points.length);
    const pointSize = arena.api.size("ArgandPoint");
    const array = count ? arena.allocate(count * pointSize) : 0;
    const values = Array.from({ length: count }, (_, index) => points[index]);
    for (const [index, point] of values.entries())
        writeContinuousPoint(arena, array + index * pointSize, point);
    const type = "ArgandPath";
    const native = arena.value(type);
    setNativeField(arena, native, type, "points", array);
    setNativeField(arena, native, type, "count", count);
    setNativeField(arena, native, type, "closed", path.closed ? 1 : 0);
    setNativeField(arena, native, type, "boundary", toU32(path.boundary ?? Repeat.once));
    return native;
}
function writePanelPose(arena, address, pose) {
    const type = "ArgandPanelPose";
    for (const field of ["anchor", "offset", "scale"]) {
        writeContinuousPoint(arena, address + arena.api.field(type, field).offset, pose[field]);
    }
    arena.setFloat64(address + arena.api.field(type, "turns").offset, pose.turns);
    arena.setFloat64(address + arena.api.field(type, "opacity").offset, pose.opacity);
}
function readPanelPose(arena, address) {
    const type = "ArgandPanelPose";
    return {
        anchor: readContinuousPoint(arena, address + arena.api.field(type, "anchor").offset),
        offset: readContinuousPoint(arena, address + arena.api.field(type, "offset").offset),
        scale: readContinuousPoint(arena, address + arena.api.field(type, "scale").offset),
        turns: arena.float64(address + arena.api.field(type, "turns").offset),
        opacity: arena.float64(address + arena.api.field(type, "opacity").offset),
    };
}
function nativeSurfaceMask(arena, mask) {
    const type = "ArgandSurfaceMask";
    const out = arena.value(type);
    const kind = mask.kind;
    const names = { rectangle: "RECTANGLE", ellipse: "ELLIPSE", diamond: "DIAMOND", roundedRectangle: "ROUNDED", alpha: "ALPHA" };
    setNativeField(arena, out, type, "kind", toU32(Number(arena.api.constant(`ARGAND_SHAPE_${names[kind]}`))));
    writeNativeBounds(arena, out + arena.api.field(type, "bounds").offset, mask.bounds);
    if (kind === "roundedRectangle") {
        arena.setFloat64(out + arena.api.field(type, "radius").offset, mask.radius);
    }
    if (kind === "alpha") {
        const bytes = mask.alpha;
        const count = bytes.length;
        const alpha = count ? arena.allocate(count) : 0;
        if (count)
            arena.write(alpha, bytes);
        setNativeField(arena, out, type, "alpha", alpha);
        setNativeField(arena, out, type, "stride", toU32(mask.stride));
        setNativeField(arena, out, type, "count", count);
    }
    return out;
}
function synchronousCompositionValue(value, message) {
    if (typeof value === "object" && value !== null && "then" in value && typeof value.then === "function") {
        void Promise.resolve(value).catch(() => { });
        throw new TypeError(message);
    }
    return value;
}
function panelRemapper(runtime, remap) {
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
    runtime;
    arena;
    destination;
    #sources = new Map();
    #releases = [];
    #callbacks = [];
    constructor(runtime, arena, destination) {
        this.runtime = runtime;
        this.arena = arena;
        this.destination = destination;
    }
    alreadyBorrowed(owner, frame) {
        this.#sources.set(owner, { publication: owner, frame });
    }
    frame(value) {
        const source = frameSources.get(value);
        if (!source || source.runtime !== this.runtime)
            throw this.runtime.failure(1);
        let held = this.#sources.get(source.owner);
        if (!held) {
            const lease = source.claim(this.destination);
            if (lease.release)
                this.#releases.push(lease.release);
            const frame = lease.published
                ? this.arena.pointer(this.arena.call("argand_tree_frame", pointerSlot(this.arena, lease.handle)))
                : lease.handle;
            if (!frame)
                throw this.runtime.failure(5);
            held = { publication: source.publication, frame };
            this.#sources.set(source.owner, held);
        }
        if (held.publication !== source.publication)
            throw this.runtime.failure(5);
        return held.frame;
    }
    callback(handler) {
        this.#callbacks.push(handler);
        return handler;
    }
    run(name, destination, type, layers, write) {
        const arena = this.arena;
        const count = toU32(layers.length);
        const size = arena.api.size(type);
        const array = count ? arena.allocate(count * size) : 0;
        const values = Array.from({ length: count }, (_, index) => layers[index]);
        for (const [index, layer] of values.entries())
            write(array + index * size, layer);
        const result = arena.call(name, pointerSlot(arena, destination), pointerSlot(arena, array), sizeSlot(arena, count));
        const status = Number(arena.unsigned(result, arena.api.size("ArgandResult"))) | 0;
        const failures = this.#callbacks.flatMap(callback => callback.takeErrors().map(cause => ({ phase: "paint", cause })));
        if (failures.length)
            throw new CallError(status ? this.runtime.failure(status) : null, failures);
        this.runtime.check(status);
    }
    close() {
        for (const callback of this.#callbacks)
            callback.close();
        for (const release of this.#releases)
            release();
    }
}
function writePanelLayer(batch, out, layer) {
    const { arena, runtime } = batch;
    const type = "ArgandPanelLayer";
    setNativeField(arena, out, type, "source", batch.frame(layer.source));
    writeNativeBounds(arena, out + arena.api.field(type, "region").offset, layer.region);
    writeNativeBounds(arena, out + arena.api.field(type, "viewport").offset, layer.viewport);
    writePanelPose(arena, out + arena.api.field(type, "pose").offset, layer.pose);
    setNativeField(arena, out, type, "elapsed_us", toU64(layer.elapsedUs ?? 0n));
    const mask = layer.mask;
    if (mask)
        setNativeField(arena, out, type, "mask", nativeSurfaceMask(arena, mask));
    const remap = layer.remap;
    if (remap) {
        const handler = batch.callback(panelRemapper(runtime, remap));
        setNativeField(arena, out, type, "remap", handler.function("ArgandPanelRemap"));
        setNativeField(arena, out, type, "remap_context", handler.context);
    }
}
function writeSurfaceOwners(batch, out, type, owners = "clear") {
    const { arena, runtime } = batch;
    const policy = typeof owners === "object" && owners !== null ? 2
        : owners === "shared" ? 1 : owners === "clear" ? 0 : -1;
    if (policy < 0)
        throw runtime.failure(1);
    setNativeField(arena, out, type, "owners", policy);
    if (typeof owners !== "object" || owners === null)
        return;
    const map = owners.map;
    if (typeof map !== "function")
        throw runtime.failure(1);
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
function projectPanelLayers(runtime, destination, paint, layers) {
    runtime.raw.withArena(arena => {
        const batch = new FrameArguments(runtime, arena, destination);
        try {
            batch.run("argand_paint_project_panels", paint, "ArgandPanelLayer", layers, (out, layer) => writePanelLayer(batch, out, layer));
        }
        finally {
            batch.close();
        }
    });
}
function statusAreaOptions(arena, area) {
    const type = "ArgandStatusAreaOptions", out = arena.value(type);
    const at = (name) => out + arena.api.field(type, name).offset;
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
function statusMessage(arena, message) {
    const type = "ArgandStatusMessage", out = arena.value(type);
    const at = (name) => out + arena.api.field(type, name).offset;
    const time = (name, value) => setNativeField(arena, out, type, name, toU64(value ?? 0n));
    time("id", message.id);
    copyNativeValue(arena, "ArgandByteView", at("text"), arena.byteView(message.text));
    if (message.key !== undefined)
        copyNativeValue(arena, "ArgandByteView", at("key"), arena.byteView(message.key));
    setNativeField(arena, out, type, "mode", choiceCode(arena, ["static", "horizontal", "vertical", "fade", "pop", "horizontalFade", "verticalFade"], message.mode));
    setNativeField(arena, out, type, "priority", toU32(message.priority ?? 0));
    time("ready_us", message.readyUs);
    time("duration_us", message.durationUs);
    time("dwell_per_cluster_us", message.dwellPerClusterUs);
    time("min_duration_us", message.minDurationUs);
    time("max_duration_us", message.maxDurationUs);
    if (message.position)
        writeCellPoint(arena, at("position"), message.position);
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
function mixScopeOf(callbacks) {
    return callbacks && { raw: callbacks.runtime.raw, keep: made => callbacks.keep(new Registration(made)),
        fail: cause => callbacks.host.fail("mixRule", cause) };
}
function writePlotReveal(arena, reveal, value) {
    setNativeField(arena, reveal, "ArgandPlotReveal", "start_us", toU64(value.startUs ?? 0n));
    setNativeField(arena, reveal, "ArgandPlotReveal", "duration_us", toU64(value.durationUs));
    setNativeField(arena, reveal, "ArgandPlotReveal", "easing", toU32(value.easing ?? Easing.linear));
    const style = value.style === undefined ? 0 : ["wipe", "grow"].indexOf(value.style);
    if (style < 0)
        throw arena.error(1);
    setNativeField(arena, reveal, "ArgandPlotReveal", "style", style);
}
function writeSamplePaint(arena, address, sample, callbacks) {
    if (!sample)
        return;
    if (!callbacks)
        throw arena.error(7);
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
    }
    catch (cause) {
        lasting.close();
        throw cause;
    }
    callbacks.keep(new Registration(undefined, undefined, [], lasting));
}
function plotOptions(arena, plot, callbacks) {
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
        if (datum.color)
            setNativeField(arena, entry, "ArgandPlotDatum", "color", packedColor(datum.color));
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
    if (plot.preferred)
        writeNativeSize(arena, options + arena.api.field(type, "preferred").offset, plot.preferred);
    if (plot.reveal)
        writePlotReveal(arena, options + arena.api.field(type, "reveal").offset, plot.reveal);
    const real = (name, value) => arena.setFloat64(options + arena.api.field(type, name).offset, value ?? 0);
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
    if (marker < 0)
        throw arena.error(1);
    setNativeField(arena, options, type, "marker", marker);
    setNativeField(arena, options, type, "average", averageCode(arena, plot.average));
    setNativeField(arena, options, type, "line_rule", lineRuleCode(arena, plot.lineRule));
    writeGround(arena, options + arena.api.field(type, "ground").offset, plot.ground, mixScopeOf(callbacks));
    setNativeField(arena, options, type, "cell_rule", cellRuleCode(arena, plot.cellRule));
    if (plot.ink || plot.turn) {
        if (!callbacks)
            throw arena.error(7);
        if (plot.ink)
            callbacks.keep(plotInkRecord(callbacks.host, arena, options + arena.api.field(type, "ink").offset, plot.ink));
        if (plot.turn)
            callbacks.keep(plotTurnRecord(callbacks.host, arena, options, plot.turn));
    }
    writeSamplePaint(arena, options + arena.api.field(type, "sample_paint").offset, plot.samplePaint, callbacks);
    return pointerSlot(arena, options);
}
function digitsOptions(arena, digits, callbacks) {
    const type = "ArgandDigitsOptions";
    const address = arena.value(type);
    const fractionalDigits = toU32(digits.fractionalDigits ?? 0);
    if (fractionalDigits > 255)
        throw new RangeError("Expected an unsigned 8-bit integer");
    setNativeField(arena, address, type, "value", toI64(digits.value));
    setNativeField(arena, address, type, "fractional_digits", fractionalDigits);
    setNativeField(arena, address, type, "ascii", digits.ascii ? 1 : 0);
    setNativeField(arena, address, type, "foreground", packedColor(digits.foreground ?? defaultStyle.foreground));
    setNativeField(arena, address, type, "background", packedColor(digits.background ?? defaultStyle.background));
    const face = digits.face === undefined ? 0 : ["strokes", "segments", "blocks", "cells"].indexOf(digits.face);
    if (face < 0)
        throw arena.error(1);
    setNativeField(arena, address, type, "face", face);
    const minimum = toU32(digits.minimumDigits ?? 0);
    if (minimum > 255)
        throw new RangeError("Expected an unsigned 8-bit integer");
    setNativeField(arena, address, type, "minimum_digits", minimum);
    const glyphAt = (name) => address + arena.api.field(type, name).offset;
    writeGlyph(arena, glyphAt("glyph"), digits.glyph);
    writeGlyph(arena, glyphAt("low_glyph"), digits.lowGlyph);
    writeGlyph(arena, glyphAt("high_glyph"), digits.highGlyph);
    setNativeField(arena, address, type, "stroke", toU32(digits.stroke ?? 0));
    setNativeField(arena, address, type, "sampling", toU32(glyphStyles.indexOf(digits.sampling ?? "cell")));
    setNativeField(arena, address, type, "average", averageCode(arena, digits.average));
    setNativeField(arena, address, type, "scale", toU32(digits.scale ?? 0));
    if (digits.text !== undefined)
        copyNativeValue(arena, "ArgandByteView", glyphAt("text"), arena.byteView(digits.text));
    if (digits.reveal)
        writePlotReveal(arena, glyphAt("reveal"), digits.reveal);
    writeGround(arena, glyphAt("ground"), digits.ground, mixScopeOf(callbacks));
    setNativeField(arena, address, type, "cell_rule", cellRuleCode(arena, digits.cellRule));
    if (digits.ink || digits.cells) {
        if (!callbacks)
            throw arena.error(7);
        if (digits.ink)
            callbacks.keep(digitsInkRecord(callbacks.host, arena, glyphAt("ink"), digits.ink));
        if (digits.cells)
            callbacks.keep(digitsCellFaceRecord(callbacks.host, arena, glyphAt("cells"), digits.cells));
    }
    writeSamplePaint(arena, glyphAt("sample_paint"), digits.samplePaint, callbacks);
    const choice = (name, words, word) => {
        const index = word === undefined ? 0 : words.indexOf(word);
        if (index < 0)
            throw arena.error(1);
        setNativeField(arena, address, type, name, index);
    };
    choice("fit", ["keep", "grow", "fill"], digits.fit);
    choice("across", ["auto", "start", "middle", "end"], digits.across);
    choice("down", ["auto", "start", "middle", "end"], digits.down);
    return pointerSlot(arena, address);
}
function particleEffectRecipePointer(arena, recipe) {
    const options = arena.value("ArgandParticleEffectOptions");
    const slot = pointerSlot(arena, options);
    arena.result("argand_particle_effect_recipe", enumSlot(arena, "ArgandParticleRecipe", particleRecipes.indexOf(recipe)), slot);
    return slot;
}
function particleEffectOptions(arena, effect) {
    if ("view" in effect)
        return authoredParticleEffectPointer(arena, effect, true);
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
    if (effect.preferred)
        writeNativeSize(arena, view + arena.api.field(viewType, "preferred").offset, effect.preferred);
    return slot;
}
function writeParticleRange(arena, address, range) {
    writeContinuousPoint(arena, address + arena.api.field("ArgandParticleRange", "min").offset, range.min);
    writeContinuousPoint(arena, address + arena.api.field("ArgandParticleRange", "max").offset, range.max);
}
function particleEmitterOptions(arena, options) {
    const address = arena.call("argand_particle_emitter_options_default");
    const type = "ArgandParticleEmitterOptions";
    const times = [["seed", options.seed], ["stream", options.stream], ["start_us", options.startUs],
        ["period_us", options.periodUs], ["emission_limit", options.emissionLimit],
        ["lifetime_min_us", options.lifetimeMinUs], ["lifetime_max_us", options.lifetimeMaxUs]];
    for (const [name, value] of times) {
        if (value !== undefined)
            setNativeField(arena, address, type, name, toU64(value));
    }
    for (const [name, value] of [["births_per_tick", options.birthsPerTick], ["capacity", options.capacity],
        ["color_easing", options.colorEasing], ["max_births_per_tick", options.maxBirthsPerTick],
        ["max_capacity", options.maxCapacity]]) {
        if (value !== undefined)
            setNativeField(arena, address, type, name, toU32(value));
    }
    for (const [name, range] of [["origin", options.origin], ["velocity", options.velocity]]) {
        if (range === undefined)
            continue;
        writeParticleRange(arena, address + arena.api.field(type, name).offset, range);
    }
    const acceleration = options.acceleration;
    if (acceleration !== undefined) {
        writeContinuousPoint(arena, address + arena.api.field(type, "acceleration").offset, acceleration);
    }
    for (const [name, color] of [["birth_color", options.birthColor], ["end_color", options.endColor]]) {
        if (color !== undefined) {
            const { offset, size } = arena.api.field(type, name);
            arena.setUnsigned(address + offset, size, BigInt(packedColor(color)));
        }
    }
    return pointerSlot(arena, address);
}
function readParticleEmitterOptions(arena, address) {
    const type = "ArgandParticleEmitterOptions";
    const field = (name) => address + arena.api.field(type, name).offset;
    const time = (name) => unsignedNativeField(arena, address, type, name);
    const number = (name) => nativeField(arena, address, type, name);
    const range = (name) => {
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
        colorEasing: number("color_easing"),
        maxBirthsPerTick: number("max_births_per_tick"), maxCapacity: number("max_capacity"),
    };
}
function readParticle(arena, address) {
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
function writeParticleTrail(arena, address, options) {
    const type = "ArgandParticleTrailOptions";
    setNativeField(arena, address, type, "spacing_us", toU64(options.spacingUs));
    setNativeField(arena, address, type, "samples", toU32(options.samples));
    setNativeField(arena, address, type, "max_samples", toU32(options.maxSamples ?? 0));
}
function particlePaint(arena, options) {
    const type = "ArgandParticlePaintOptions", address = arena.call("argand_particle_paint_options_default");
    const { glyph, width, trail, trailOpacity, maxGlyphBytes } = options;
    if (maxGlyphBytes !== undefined)
        setNativeField(arena, address, type, "max_glyph_bytes", toU32(maxGlyphBytes));
    if (glyph !== undefined) {
        copyNativeValue(arena, "ArgandByteView", address + arena.api.field(type, "glyph").offset, arena.byteView(glyph));
    }
    if (width !== undefined)
        writeWidthPolicy(arena, address + arena.api.field(type, "width").offset, width);
    if (trail !== undefined)
        writeParticleTrail(arena, address + arena.api.field(type, "trail").offset, trail);
    if (trailOpacity !== undefined)
        arena.setFloat64(address + arena.api.field(type, "trail_opacity").offset, trailOpacity);
    return address;
}
function particleViewPointer(arena, options) {
    const type = "ArgandParticleViewOptions", address = arena.call("argand_particle_view_options_default");
    const { emitter, paint, preferred, frameIntervalUs } = options;
    if (emitter !== undefined) {
        copyNativeValue(arena, "ArgandParticleEmitterOptions", address + arena.api.field(type, "emitter").offset, arena.pointer(particleEmitterOptions(arena, emitter)));
    }
    if (paint !== undefined) {
        copyNativeValue(arena, "ArgandParticlePaintOptions", address + arena.api.field(type, "paint").offset, particlePaint(arena, paint));
    }
    if (preferred !== undefined)
        writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, preferred);
    if (frameIntervalUs !== undefined)
        setNativeField(arena, address, type, "frame_interval_us", toU64(frameIntervalUs));
    return pointerSlot(arena, address);
}
function readParticlePaint(runtime, arena, address) {
    const field = (name) => address + arena.api.field("ArgandParticlePaintOptions", name).offset;
    const width = field("width"), trail = field("trail");
    return {
        glyph: readByteView(runtime, arena, field("glyph")),
        width: {
            ambiguous: nativeField(arena, width, "ArgandWidthPolicy", "ambiguous"),
            emoji: nativeField(arena, width, "ArgandWidthPolicy", "emoji"),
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
function readParticleEffect(runtime, arena, address) {
    const type = "ArgandParticleEffectOptions";
    const view = address + arena.api.field(type, "view").offset;
    const viewType = "ArgandParticleViewOptions";
    const motion = address + arena.api.field(type, "motion").offset;
    const motionType = "ArgandParticleEffectMotion";
    const motionField = (name) => motion + arena.api.field(motionType, name).offset;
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
function authoredParticleEffectPointer(arena, effect, mounted) {
    const type = "ArgandParticleEffectOptions", address = arena.value(type);
    const viewType = "ArgandParticleViewOptions", view = address + arena.api.field(type, "view").offset;
    if (mounted) {
        copyNativeValue(arena, viewType, view, arena.pointer(particleViewPointer(arena, effect.view)));
    }
    else {
        copyNativeValue(arena, "ArgandParticleEmitterOptions", view + arena.api.field(viewType, "emitter").offset, arena.pointer(particleEmitterOptions(arena, effect.view.emitter ?? {})));
    }
    const motionType = "ArgandParticleEffectMotion", motion = address + arena.api.field(type, "motion").offset;
    const options = effect.motion;
    setNativeField(arena, motion, motionType, "radial", options.radial ? 1 : 0);
    for (const [name, value] of [["direction_turns", options.directionTurns], ["sweep_turns", options.sweepTurns],
        ["speed_min", options.speedMin], ["speed_max", options.speedMax]]) {
        arena.setFloat64(motion + arena.api.field(motionType, name).offset, value);
    }
    writeContinuousPoint(arena, motion + arena.api.field(motionType, "sway_amplitude").offset, options.swayAmplitude);
    setNativeField(arena, motion, motionType, "sway_period_us", toU64(options.swayPeriodUs));
    setNativeField(arena, motion, motionType, "glitter_period_us", toU64(options.glitterPeriodUs));
    const minAlpha = toU32(options.glitterMinAlpha);
    if (minAlpha > 255)
        throw new RangeError("Expected an unsigned 8-bit integer");
    setNativeField(arena, motion, motionType, "glitter_min_alpha", minAlpha);
    return pointerSlot(arena, address);
}
function visualBranchOptions(arena, options) {
    const type = "ArgandVisualBranchOptions", address = arena.call("argand_visual_branch_options_default");
    for (const [name, value] of [["seed", options.seed], ["stream", options.stream], ["start_us", options.startUs],
        ["lifetime_us", options.lifetimeUs], ["reveal_us", options.revealUs], ["flicker_us", options.flickerUs]]) {
        if (value !== undefined)
            setNativeField(arena, address, type, name, toU64(value));
    }
    for (const [name, value] of [["trunk_segments", options.trunkSegments], ["branch_count", options.branchCount],
        ["branch_segments", options.branchSegments], ["jitter_cells", options.jitterCells],
        ["branch_reach_cells", options.branchReachCells], ["max_segments", options.maxSegments]]) {
        if (value !== undefined)
            setNativeField(arena, address, type, name, toU32(value));
    }
    for (const [name, point] of [["start", options.start], ["end", options.end]]) {
        if (point !== undefined)
            writeCellPoint(arena, address + arena.api.field(type, name).offset, point);
    }
    const color = options.color;
    if (color !== undefined) {
        copyNativeValue(arena, "ArgandRgba", address + arena.api.field(type, "color").offset, rgbaSlot(arena, color));
    }
    const alpha = options.flickerMinAlpha;
    if (alpha !== undefined) {
        if (toU32(alpha) > 255)
            throw new RangeError("Flicker minimum alpha must be an unsigned byte");
        setNativeField(arena, address, type, "flicker_min_alpha", alpha);
    }
    return pointerSlot(arena, address);
}
const particleEmitterSources = new WeakMap();
function ownedNativeSource(runtime, handle, destroy) {
    let busy = false;
    function use(call) {
        if (!handle)
            throw runtime.failure(5);
        if (busy)
            throw runtime.failure(6);
        busy = true;
        try {
            return runtime.raw.withArena(arena => call(arena, pointerSlot(arena, handle)));
        }
        finally {
            busy = false;
        }
    }
    function close() {
        if (!handle)
            return;
        use((arena, native) => { arena.call(destroy, native); });
        handle = 0;
    }
    return { runtime, use, close };
}
function readDecoderResult(runtime, arena, address) {
    const type = "ArgandInputRead";
    const status = nativeField(arena, address, type, "status");
    const consumed = nativeField(arena, address, type, "consumed");
    if (status !== 1)
        return { status: status === 2 ? "discarded" : "pending", consumed };
    const event = address + arena.api.field(type, "event").offset;
    // Decoder output contains host events only. Focus-out is a host cancellation.
    let input = readObservedInput(runtime, arena, event);
    if (input.kind === EventKind.key) {
        const text = readByteView(runtime, arena, address + arena.api.field(type, "key_text").offset);
        if (text.length)
            input = { ...input, text };
    }
    return { status: "ready", consumed, at: unsignedNativeField(arena, event, "ArgandEvent", "at"), input };
}
function ownedInputDecoder(runtime, handle) {
    const { use, close } = ownedNativeSource(runtime, handle, "argand_input_destroy");
    return Object.freeze({
        read: (bytes, now) => use((arena, decoder) => {
            if (typedArrayTag.call(bytes) !== "Uint8Array")
                throw runtime.failure(1);
            const length = typedArrayLength.call(bytes);
            const input = length === 0 ? new Uint8Array() : new Uint8Array(typedArrayBuffer.call(bytes), typedArrayOffset.call(bytes), length);
            const out = arena.value("ArgandInputRead");
            try {
                arena.result("argand_input_read", decoder, arena.byteView(input), timeSlot(arena, now), pointerSlot(arena, out));
            }
            catch (error) {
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
        askPictures: (now, write) => use((arena, decoder) => withAnsiWriter(runtime, write, (writer, context) => arena.result("argand_pictures_ask_terminal", decoder, timeSlot(arena, now), pointerSlot(arena, writer), pointerSlot(arena, context)))),
        picturesAnswered: (now, write, pictures = {}) => use((arena, decoder) => withAnsiWriter(runtime, write, (writer, context) => {
            const type = "ArgandTerminalPictures", out = arena.value(type), answer = arena.value("ArgandTerminalAnswer");
            writeTerminalPictures(runtime, arena, out, pictures);
            arena.result("argand_pictures_answered", decoder, timeSlot(arena, now), pointerSlot(arena, writer), pointerSlot(arena, context), pointerSlot(arena, answer), pointerSlot(arena, out));
            const small = (name) => nativeField(arena, out, type, name), size = (name) => nativeSize(arena, out + arena.api.field(type, name).offset);
            return { answer: ["unasked", "waiting", "answered", "silent"][Number(arena.unsigned(answer, arena.api.size("ArgandTerminalAnswer")))],
                pictures: { way: pictureWays[small("way")], cell: size("cell"), stepPixels: small("step_pixels"), mostPixels: small("most_pixels"),
                    terminalBytes: small("terminal_bytes"), firstId: small("first_id"), tmux: small("tmux") !== 0, colors: small("colors"),
                    imagePixels: size("image_pixels") } };
        })),
        cancel: (now, reason) => use((arena, decoder) => {
            const out = arena.value("ArgandEvent");
            arena.result("argand_input_cancel", decoder, timeSlot(arena, now), enumSlot(arena, "ArgandCancelReason", reason), pointerSlot(arena, out));
            return readObservedInput(runtime, arena, out);
        }),
        close,
    });
}
function particleDeadline(arena, runtime, native, operation, now, motion, frameIntervalUs) {
    const type = "ArgandDeadline", out = arena.value(type);
    arena.result(operation, native, timeSlot(arena, now), enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), timeSlot(arena, frameIntervalUs), pointerSlot(arena, out));
    return nativeField(arena, out, type, "scheduled") ? unsignedNativeField(arena, out, type, "at") : undefined;
}
function ownedParticleEmitter(runtime, handle) {
    const source = ownedNativeSource(runtime, handle, "argand_particle_emitter_destroy");
    const { use, close } = source;
    const emitter = Object.freeze({
        sample: now => use((arena, native) => readNativeRows(arena, "argand_particle_emitter_sample", "ArgandParticleSample", [native, timeSlot(arena, now)], address => readParticle(arena, address))),
        particle: (id, now) => use((arena, native) => {
            const live = arena.value("_Bool"), out = arena.value("ArgandParticleSample");
            arena.result("argand_particle_emitter_particle", native, timeSlot(arena, id), timeSlot(arena, now), pointerSlot(arena, live), pointerSlot(arena, out));
            return arena.unsigned(live, arena.api.size("_Bool")) === 0n ? undefined : readParticle(arena, out);
        }),
        trail: (id, now, options) => use((arena, native) => {
            const type = "ArgandParticleTrailOptions", trail = arena.value(type);
            writeParticleTrail(arena, trail, options);
            return readNativeRows(arena, "argand_particle_emitter_trail", "ArgandParticleSample", [native, timeSlot(arena, id), timeSlot(arena, now), trail], address => readParticle(arena, address));
        }),
        deadline: (now, motion = "full", frameIntervalUs = 0n) => use((arena, native) => particleDeadline(arena, runtime, native, "argand_particle_emitter_deadline", now, motion, frameIntervalUs)),
        close,
    });
    particleEmitterSources.set(emitter, source);
    return emitter;
}
/* sizeof(WasmInput) of native/bridge.c. */
const inputBytes = 96;
function storeInput(runtime, address, now, input) {
    new Uint8Array(runtime.native.memory.buffer, address, inputBytes).fill(0);
    const word = (offset, value) => runtime.view().setUint32(address + offset, toU32(value), true);
    const coordinate = (offset, value) => runtime.view().setInt32(address + offset, toI32(value), true);
    const identity = (offset, value) => runtime.view().setBigUint64(address + offset, toU64(value), true);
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
const frameSources = new WeakMap();
function createOffscreen(runtime, size) {
    return runtime.raw.withArena(arena => {
        const nativeSize = arena.value("ArgandCellSize");
        writeNativeSize(arena, nativeSize, size);
        const out = arena.value("pointer");
        arena.result("argand_frame_create", pointerSlot(arena, 0), nativeSize, pointerSlot(arena, out));
        return new OwnedOffscreenFrame(runtime, arena.pointer(out));
    });
}
function writeTerminalPictures(runtime, arena, address, pictures) {
    const type = "ArgandTerminalPictures", way = pictureWays.indexOf(pictures.way ?? "characters");
    if (way < 0)
        throw runtime.failure(1);
    setNativeField(arena, address, type, "way", way);
    for (const [field, value] of [["step_pixels", pictures.stepPixels], ["most_pixels", pictures.mostPixels], ["terminal_bytes", pictures.terminalBytes],
        ["first_id", pictures.firstId], ["colors", pictures.colors]])
        setNativeField(arena, address, type, field, toU32(value ?? 0));
    setNativeField(arena, address, type, "tmux", pictures.tmux ? 1 : 0);
    if (pictures.cell)
        writeNativeSize(arena, address + arena.api.field(type, "cell").offset, pictures.cell);
    if (pictures.imagePixels)
        writeNativeSize(arena, address + arena.api.field(type, "image_pixels").offset, pictures.imagePixels);
}
function ansiOptions(runtime, arena, options) {
    const type = "ArgandAnsiPresenter", address = arena.value(type);
    const capsType = "ArgandTerminalCapabilities", caps = address + arena.api.field(type, "capabilities").offset;
    const settings = options.capabilities;
    setNativeField(arena, caps, capsType, "color", enumCode(runtime, terminalColors, settings.color ?? "mono"));
    for (const [field, value] of [["interactive", settings.interactive], ["utf8", settings.utf8], ["pointer", settings.pointer],
        ["bracketed_paste", settings.bracketedPaste], ["links", settings.links]]) {
        setNativeField(arena, caps, capsType, field, value ? 1 : 0);
    }
    setNativeField(arena, caps, capsType, "link_bytes", toU32(settings.linkBytes ?? 0));
    setNativeField(arena, caps, capsType, "letters", toU32(settings.letters ?? 0));
    if (settings.pictures)
        writeTerminalPictures(runtime, arena, caps + arena.api.field(capsType, "pictures").offset, settings.pictures);
    const glyphBit = (name) => Number(arena.api.constant(name));
    setNativeField(arena, caps, capsType, "glyphs", (settings.halfBlocks ? glyphBit("ARGAND_GLYPH_SET_HALF_BLOCKS") : 0) |
        (settings.braille ? glyphBit("ARGAND_GLYPH_SET_BRAILLE") : 0));
    writeWidthPolicy(arena, caps + arena.api.field(capsType, "width").offset, settings.width);
    if (options.matte)
        setNativeField(arena, address, type, "matte", packedColor(options.matte));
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
function withAnsiWriter(runtime, write, call) {
    if (typeof write !== "function")
        throw runtime.failure(1);
    const handler = runtime.raw.callbacks({
        ArgandOutputWrite(callback) {
            const bytes = readByteViewBytes(callback.arena, callback.argument(0));
            synchronousCompositionValue(write(bytes), "ANSI writer must complete synchronously");
        },
    });
    try {
        return call(handler.function("ArgandOutputWrite"), handler.context);
    }
    catch (error) {
        const failures = handler.takeErrors();
        if (failures.length)
            throw failures[0];
        throw error;
    }
    finally {
        handler.close();
    }
}
/** An ArgandAnsiPresenter for one call. */
function withAnsiPresenter(runtime, arena, options, write, call) {
    return withAnsiWriter(runtime, write, (writer, context) => {
        const presenter = ansiOptions(runtime, arena, options);
        setNativeField(arena, presenter, "ArgandAnsiPresenter", "write", writer);
        setNativeField(arena, presenter, "ArgandAnsiPresenter", "write_context", context);
        return call(pointerSlot(arena, presenter));
    });
}
function withFrame(runtime, arena, frame, call) {
    const args = new FrameArguments(runtime, arena);
    try {
        return call(pointerSlot(arena, args.frame(frame)));
    }
    finally {
        args.close();
    }
}
function writeAnsi(runtime, frame, now, options, write) {
    runtime.raw.withArena(arena => withFrame(runtime, arena, frame, native => withAnsiPresenter(runtime, arena, options, write, presenter => arena.result("argand_ansi_present", presenter, native, pointerSlot(arena, 0), timeSlot(arena, now)))));
}
function ownedAnsiDiff(runtime) {
    const { use, close } = ownedNativeSource(runtime, runtime.raw.withArena(arena => {
        const out = arena.value("pointer");
        arena.result("argand_ansi_diff_create", pointerSlot(arena, 0), pointerSlot(arena, out));
        return arena.pointer(out);
    }), "argand_ansi_diff_destroy");
    return Object.freeze({
        present: (frame, options, write, synchronized = true) => use((arena, diff) => withFrame(runtime, arena, frame, native => withAnsiPresenter(runtime, arena, options, write, presenter => arena.result("argand_ansi_diff_present", diff, presenter, native, pointerSlot(arena, 0), boolSlot(arena, synchronized))))),
        get pending() {
            return use((arena, diff) => readTruth(arena, arena.call("argand_ansi_diff_pending", diff)));
        },
        get stats() {
            return use((arena, diff) => {
                const type = "ArgandAnsiDiffStats", out = arena.call("argand_ansi_diff_stats", diff);
                const big = (name) => unsignedNativeField(arena, out, type, name), small = (name) => nativeField(arena, out, type, name);
                return { frames: big("frames"), bytes: big("bytes"), cellsChanged: big("cells_changed"), lastBytes: small("last_bytes"),
                    lastCellsChanged: small("last_cells_changed"), pictures: big("pictures"), pictureBytes: big("picture_bytes"),
                    pictureWay: pictureWays[small("picture_way")] };
            });
        },
        invalidate: () => use((arena, diff) => { arena.call("argand_ansi_diff_invalidate", diff); }),
        setTolerance: levels => use((arena, diff) => {
            const near = arena.value("uint8_t");
            if (toU32(levels) > 255)
                throw runtime.failure(1);
            arena.setUnsigned(near, 1, BigInt(levels));
            arena.result("argand_ansi_diff_set_tolerance", diff, near);
        }),
        dropPictures: (options, write) => use((arena, diff) => withAnsiPresenter(runtime, arena, options, write, presenter => arena.result("argand_ansi_diff_drop_pictures", diff, presenter))),
        close,
    });
}
function boundsSlot(arena, bounds) {
    const out = arena.value("ArgandCellRect");
    writeNativeBounds(arena, out, bounds);
    return out;
}
function ownerSlot(arena, owner) {
    const out = arena.value("ArgandOwnerToken");
    arena.setUnsigned(out, arena.api.size("ArgandOwnerToken"), toU64(owner));
    return out;
}
function u32Slot(arena, value) {
    const out = arena.value("uint32_t");
    arena.setUnsigned(out, 4, BigInt(toU32(value)));
    return out;
}
function glyphColumns(runtime, arena, columns) {
    if (columns !== 1 && columns !== 2)
        throw runtime.failure(1);
    const out = arena.value("uint8_t");
    arena.setUnsigned(out, 1, BigInt(columns));
    return out;
}
function requireGraph(runtime) {
    if (!runtime.raw.signature("argand_graph_layout_create"))
        throw runtime.failure(7);
}
function requireSpatial(runtime) {
    if (!runtime.raw.signature("argand_model_view_mount"))
        throw runtime.failure(7);
}
function graphInput(runtime, arena, graph) {
    const { nodes, edges, layout, forceIterations, maxNodes, maxEdges, maxIterations } = graph;
    const nodeCount = toU32(nodes.length), edgeCount = toU32(edges.length);
    if (nodeCount > (toU32(maxNodes ?? 0) || 512) || edgeCount > (toU32(maxEdges ?? 0) || 4096))
        throw runtime.failure(2);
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
        writeContinuousPoint(arena, address + arena.api.field(nodeType, "position").offset, { x: position?.x ?? 0, y: position?.y ?? 0 });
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
function graphViewOptions(runtime, arena, graph) {
    const [data, layout] = graphInput(runtime, arena, graph);
    const type = "ArgandGraphViewOptions", address = arena.call("argand_graph_view_options_default");
    copyNativeValue(arena, "ArgandGraphData", address + arena.api.field(type, "data").offset, data);
    copyNativeValue(arena, "ArgandGraphLayoutOptions", address + arena.api.field(type, "layout").offset, layout);
    const { preferred, width, colors, labels, maxNodes, maxLabelBytes, maxLabelColumns } = graph;
    setNativeField(arena, address, type, "max_label_bytes", toU32(maxLabelBytes ?? 0));
    setNativeField(arena, address, type, "max_label_columns", toU32(maxLabelColumns ?? 0));
    if (preferred) {
        const size = { columns: toU32(preferred.columns ?? 0), rows: toU32(preferred.rows ?? 0) };
        if (size.columns || size.rows)
            writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, size);
    }
    if (width)
        writeWidthPolicy(arena, address + arena.api.field(type, "width").offset, width);
    if (colors) {
        for (const key of ["node", "pinned", "edge", "selected", "background"]) {
            const value = colors[key];
            if (value !== undefined)
                setNativeField(arena, address, type, key, packedColor(value));
        }
    }
    if (labels) {
        const count = toU32(labels.length), labelType = "ArgandGraphLabel";
        if (count > (toU32(maxNodes ?? 0) || 512))
            throw runtime.failure(2);
        const start = valueArray(arena, labelType, count), size = arena.api.size(labelType);
        for (let index = 0; index < count; index++) {
            const { node, text } = labels[index], label = start + size * index;
            if (text.length > (toU32(maxLabelBytes ?? 0) || 256))
                throw runtime.failure(2);
            setNativeField(arena, label, labelType, "node", toU64(node));
            copyNativeValue(arena, "ArgandByteView", label + arena.api.field(labelType, "text").offset, arena.byteView(text));
        }
        setNativeField(arena, address, type, "labels", start);
        setNativeField(arena, address, type, "label_count", count);
    }
    if (graph.edgeLooks) {
        const count = toU32(graph.edgeLooks.length), lookType = "ArgandGraphEdgeLook";
        if (count > graph.edges.length)
            throw runtime.failure(1);
        const start = valueArray(arena, lookType, count), size = arena.api.size(lookType);
        for (let index = 0; index < count; index++) {
            const { edge, color, weight, label, pulseUs, pulsePhase, pulseColor } = graph.edgeLooks[index], look = start + size * index;
            setNativeField(arena, look, lookType, "edge", toU64(edge));
            if (color !== undefined)
                setNativeField(arena, look, lookType, "color", packedColor(color));
            arena.setFloat64(look + arena.api.field(lookType, "weight").offset, weight ?? 0);
            if (label !== undefined)
                copyNativeValue(arena, "ArgandByteView", look + arena.api.field(lookType, "label").offset, arena.byteView(label));
            setNativeField(arena, look, lookType, "pulse_us", toU64(pulseUs ?? 0n));
            arena.setFloat64(look + arena.api.field(lookType, "pulse_phase").offset, pulsePhase ?? 0);
            if (pulseColor !== undefined)
                setNativeField(arena, look, lookType, "pulse_color", packedColor(pulseColor));
        }
        setNativeField(arena, address, type, "edge_looks", start);
        setNativeField(arena, address, type, "edge_look_count", count);
    }
    return pointerSlot(arena, address);
}
function copyGraphRows(arena, layout, operation, type, read) {
    const count = arena.value("size_t");
    const start = arena.pointer(arena.call(operation, layout, pointerSlot(arena, count)));
    const length = Number(arena.unsigned(count, arena.api.size("size_t"))), stride = arena.api.size(type);
    return Array.from({ length }, (_, index) => read(start + index * stride, type));
}
function graphSnapshot(runtime, graph) {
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
        }
        finally {
            arena.call("argand_graph_layout_destroy", out);
        }
    });
}
function graphHit(arena, address) {
    return { kind: graphHitKinds[nativeField(arena, address, "ArgandGraphHit", "kind")],
        id: unsignedNativeField(arena, address, "ArgandGraphHit", "id") };
}
function glyphStyleSlot(runtime, arena, mode) {
    const native = glyphStyles.indexOf(mode);
    if (native < 0)
        throw runtime.failure(1);
    return enumSlot(arena, "ArgandGlyphStyle", native);
}
function canvasInk(arena, ink) {
    const type = "ArgandCanvasInk", address = arena.value(type);
    setNativeField(arena, address, type, "color", packedColor(ink.color));
    setNativeField(arena, address, type, "owner", toU64(ink.owner ?? 0n));
    setNativeField(arena, address, type, "composite", arena.pointer(compositePointer(arena, ink.composite)));
    return address;
}
function canvasPixel(arena, address) {
    const type = "ArgandCanvasPixel";
    return { color: readRGBA(arena, address + arena.api.field(type, "color").offset),
        owner: unsignedNativeField(arena, address, type, "owner"),
        covered: nativeField(arena, address, type, "covered") !== 0,
        stamp: unsignedNativeField(arena, address, type, "stamp") };
}
function writeSampleOptions(runtime, arena, address, options) {
    const value = typeof options === "string" ? { mode: options } : options;
    const mode = glyphStyles.indexOf(value.mode);
    if (mode < 0)
        throw runtime.failure(1);
    setNativeField(arena, address, "ArgandSampleOptions", "mode", mode);
    setNativeField(arena, address, "ArgandSampleOptions", "average", averageCode(arena, value.average));
}
function canvasRender(runtime, arena, options) {
    const type = "ArgandCanvasRender", address = arena.value(type);
    writeSampleOptions(runtime, arena, address + arena.api.field(type, "sample").offset, options.sample);
    const coverage = options.coverage === undefined ? 0 : ["geometric", "contrast"].indexOf(options.coverage);
    if (coverage < 0)
        throw runtime.failure(1);
    setNativeField(arena, address, type, "coverage", coverage);
    return address;
}
function sampledCell(runtime, arena, output) {
    const outputType = "ArgandSampledCell";
    return { glyph: runtime.decode(output + arena.api.field(outputType, "glyph").offset, nativeField(arena, output, outputType, "glyph_size")),
        style: readCellStyle(arena, output + arena.api.field(outputType, "style").offset),
        owner: unsignedNativeField(arena, output, outputType, "owner") };
}
const depthCompares = ["less", "lessEqual", "greater", "greaterEqual", "always"];
function reduceCellSamples(runtime, pixels, background, mode, cellRule) {
    if (pixels.length !== 8 || background.length !== 8)
        throw runtime.failure(1);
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
        }
        else {
            const options = arena.value("ArgandSampleOptions");
            writeSampleOptions(runtime, arena, options, mode);
            if (cellRule === undefined) {
                arena.result("argand_cell_sample_with", pointerSlot(arena, input), options, pointerSlot(arena, output));
            }
            else {
                arena.result("argand_cell_sample_rule", pointerSlot(arena, input), options, enumSlot(arena, "ArgandCellRule", cellRuleCode(arena, cellRule)), pointerSlot(arena, output));
            }
        }
        return sampledCell(runtime, arena, output);
    });
}
function ownedCanvas(runtime, handle) {
    const { use, close } = ownedNativeSource(runtime, handle, "argand_canvas_destroy");
    function drawPoints(operation, points, ink) {
        use((arena, canvas) => {
            arena.result(operation, canvas, ...points.map(point => cellPointSlot(arena, point)), canvasInk(arena, ink));
        });
    }
    function drawRect(operation, bounds, ink) {
        use((arena, canvas) => {
            const rect = arena.value("ArgandCellRect");
            writeNativeBounds(arena, rect, bounds);
            arena.result(operation, canvas, rect, canvasInk(arena, ink));
        });
    }
    return Object.freeze({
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
                arena.result("argand_canvas_render", canvas, glyphStyleSlot(runtime, arena, mode), pointerSlot(arena, 0), pointerSlot(arena, output));
            }
            else {
                arena.result("argand_canvas_render_with", canvas, canvasRender(runtime, arena, mode), pointerSlot(arena, 0), pointerSlot(arena, output));
            }
            return new OwnedOffscreenFrame(runtime, arena.pointer(output));
        }),
        lineWith: (from, to, ink, rule) => use((arena, canvas) => {
            arena.result("argand_canvas_line_with", canvas, cellPointSlot(arena, from), cellPointSlot(arena, to), canvasInk(arena, ink), enumSlot(arena, "ArgandLineRule", lineRuleCode(arena, rule)));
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
            if (compare < 0 || mix < 0)
                throw runtime.failure(1);
            setNativeField(arena, native, ruleType, "compare", compare);
            setNativeField(arena, native, ruleType, "mix", mix);
            setNativeField(arena, native, ruleType, "opacity_scale", toU32(rule.opacityScale ?? 0));
            setNativeField(arena, native, ruleType, "write_threshold", toU32(rule.writeThreshold ?? 0));
            const causes = [];
            const host = { raw: runtime.raw, fail: (phase, cause) => causes.push({ phase, cause }),
                paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) };
            const blend = rule.blend;
            const callbacks = blend ? runtime.raw.callbacks({
                "ArgandDepthRule.blend": frame => guarded(host, "fragmentBlend", frame, () => {
                    const local = frame.arena, at = local.pointer(frame.argument(0)), blendType = "ArgandFragmentBlend";
                    const real = (name) => local.float64(at + local.api.field(blendType, name).offset);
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
            }
            catch (cause) {
                if (causes.length)
                    throw new CallError(cause instanceof NativeError ? cause : null, causes);
                throw cause;
            }
            finally {
                callbacks?.close();
            }
            return arena.unsigned(drawn, arena.api.size("_Bool")) !== 0n;
        }),
        cell: (at, options) => use((arena, canvas) => {
            const output = arena.value("ArgandSampledCell");
            arena.result("argand_canvas_cell", canvas, cellPointSlot(arena, at), canvasRender(runtime, arena, options), pointerSlot(arena, output));
            return sampledCell(runtime, arena, output);
        }),
        close,
    });
}
class OwnedOffscreenFrame {
    #runtime;
    #handle;
    #busy = false;
    constructor(runtime, handle) {
        this.#runtime = runtime;
        this.#handle = handle;
        frameSources.set(this, {
            owner: this, runtime, publication: this,
            claim: () => ({ handle: this.#acquire(), release: () => { this.#busy = false; } }),
        });
    }
    #acquire() {
        if (!this.#handle)
            throw this.#runtime.failure(5);
        if (this.#busy)
            throw this.#runtime.failure(6);
        this.#busy = true;
        return this.#handle;
    }
    #use(call) {
        const frame = this.#acquire();
        try {
            return call(frame);
        }
        finally {
            this.#busy = false;
        }
    }
    #call(call) {
        return this.#use(frame => this.#runtime.raw.withArena(arena => call(arena, pointerSlot(arena, frame))));
    }
    get size() {
        return this.#call((arena, frame) => nativeSize(arena, arena.call("argand_frame_size", frame)));
    }
    mapColors(map) {
        const causes = [];
        try {
            this.#use(frame => this.#runtime.raw.withArena(arena => mapFrameColors(this.#runtime.raw, arena, frame, map, cause => causes.push({ phase: "frameColorMap", cause }))));
        }
        catch (cause) {
            if (causes.length)
                throw new CallError(cause instanceof NativeError ? cause : null, causes);
            throw cause;
        }
    }
    cell(at) {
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
    links() {
        return this.#call(readLinks);
    }
    picture(at) {
        return this.#call((arena, frame) => readPicture(this.#runtime.raw, arena, frame, at, code => this.#runtime.failure(code)));
    }
    copy() {
        return this.#call((arena, frame) => copyFrame(arena, frame, handle => new OwnedOffscreenFrame(this.#runtime, handle)));
    }
    link(address) {
        this.#call((arena, frame) => arena.result("argand_frame_link", frame, arena.byteView(address)));
    }
    letters(letters) {
        this.#call((arena, frame) => arena.result("argand_frame_letters", frame, u32Slot(arena, letters)));
    }
    background(at) {
        return this.#call((arena, frame) => {
            const type = "ArgandCellBackground";
            const out = arena.value(type);
            arena.result("argand_frame_background", frame, cellPointSlot(arena, at), pointerSlot(arena, out));
            const owner = arena.api.field(type, "owner");
            return { owner: arena.unsigned(out + owner.offset, owner.size),
                color: colorAt(this.#runtime.view(), out + arena.api.field(type, "color").offset) };
        });
    }
    resize(size) {
        this.#call((arena, frame) => {
            const bounds = arena.value("ArgandCellSize");
            writeNativeSize(arena, bounds, size);
            arena.result("argand_frame_resize", frame, bounds);
        });
    }
    setGlyph(at, glyph, columns, style, owner = 0n) {
        this.#call((arena, frame) => {
            const value = arena.value("ArgandCellStyle");
            writeCellStyle(arena, value, style);
            arena.result("argand_frame_set_glyph", frame, cellPointSlot(arena, at), arena.byteView(glyph), glyphColumns(this.#runtime, arena, columns), value, ownerSlot(arena, owner));
        });
    }
    clearGlyph(at) {
        this.#call((arena, frame) => arena.result("argand_frame_clear_glyph", frame, cellPointSlot(arena, at)));
    }
    surface() {
        return this.#call((arena, frame) => {
            const out = arena.value("ArgandSurfaceView");
            arena.result("argand_surface_root", frame, pointerSlot(arena, out));
            return new OwnedSurface(this.#runtime, this, call => this.#use(call), surfaceSnapshot(arena, out));
        });
    }
    close() {
        if (!this.#handle)
            return;
        this.#call((arena, frame) => {
            arena.call("argand_frame_destroy", frame);
            this.#handle = 0;
        });
    }
}
const surfaceType = "ArgandSurfaceView";
function surfaceMaskAddress(arena, view) {
    return view + arena.api.field(surfaceType, "mask").offset;
}
function surfaceSnapshot(arena, view) {
    setNativeField(arena, view, surfaceType, "frame", 0);
    setNativeField(arena, view, surfaceType, "parent", 0);
    setNativeField(arena, surfaceMaskAddress(arena, view), "ArgandSurfaceMask", "alpha", 0);
    return arena.read(view, arena.api.size(surfaceType));
}
class OwnedSurface {
    #runtime;
    #owner;
    #useFrame;
    #view;
    #alpha;
    #parent;
    taps;
    constructor(runtime, owner, useFrame, view, alpha, parent, tap) {
        this.#runtime = runtime;
        this.#owner = owner;
        this.#useFrame = useFrame;
        this.#view = view;
        this.#alpha = alpha;
        this.#parent = parent;
        this.taps = [...(parent?.taps ?? []), ...(tap ? [tap] : [])];
    }
    #call(call) {
        if (this.taps.some(tap => !tap.live))
            throw this.#runtime.failure(5);
        try {
            return this.#callView(call);
        }
        catch (cause) {
            const causes = this.taps.flatMap(tap => tap.causes.splice(0));
            if (causes.length)
                throw new CallError(cause instanceof NativeError ? cause : null, causes);
            throw cause;
        }
    }
    shade(bounds, shade, now = 0n, motion = "full", owner = 0n) {
        const runtime = this.#runtime;
        const causes = [];
        const made = cellShade({ raw: runtime.raw, fail: (phase, cause) => causes.push({ phase, cause }),
            paint: () => { throw runtime.failure(7); }, isolate: call => runtime.withoutComponentContext(call) }, shade);
        try {
            this.#call((arena, view) => {
                const rect = arena.value("ArgandCellRect");
                writeNativeBounds(arena, rect, bounds);
                arena.result("argand_surface_shade", view, rect, timeSlot(arena, now), enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), pointerSlot(arena, made.function), pointerSlot(arena, made.context), ownerSlot(arena, owner));
            });
        }
        catch (cause) {
            if (causes.length)
                throw new CallError(cause instanceof NativeError ? cause : null, causes);
            throw cause;
        }
        finally {
            made.registration.close();
        }
    }
    withTap(tap) {
        if (this.taps.some(state => !state.live))
            throw this.#runtime.failure(5);
        const runtime = this.#runtime;
        const keep = runtime.raw.openArena();
        const state = { live: true, causes: [] };
        try {
            const record = keep.value("ArgandSurfaceTap");
            const host = { raw: runtime.raw, fail: (phase, cause) => state.causes.push({ phase, cause }),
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
                    if (!state.live)
                        return;
                    state.live = false;
                    registration.close();
                    keep.close();
                } });
        }
        catch (cause) {
            keep.close();
            throw cause;
        }
    }
    #callView(call) {
        return this.#useFrame(frame => this.#runtime.raw.withArena(arena => {
            const ancestry = [];
            for (let view = this; view; view = view.#parent)
                ancestry.push(view);
            const size = arena.api.size(surfaceType);
            const native = arena.allocate(size * ancestry.length);
            for (const [index, view] of ancestry.entries()) {
                const at = native + size * index;
                arena.write(at, view.#view);
                setNativeField(arena, at, surfaceType, "frame", frame);
                if (index + 1 < ancestry.length)
                    setNativeField(arena, at, surfaceType, "parent", at + size);
                if (view.#alpha?.length) {
                    const bytes = arena.allocate(view.#alpha.length);
                    arena.write(bytes, view.#alpha);
                    setNativeField(arena, surfaceMaskAddress(arena, at), "ArgandSurfaceMask", "alpha", bytes);
                }
            }
            return call(arena, pointerSlot(arena, native), frame);
        }));
    }
    child(placement, mask) {
        return this.#call((arena, parent) => {
            const bounds = arena.value("ArgandCellRect");
            writeNativeBounds(arena, bounds, placement);
            const nativeMask = mask ? nativeSurfaceMask(arena, mask) : 0;
            const out = arena.value(surfaceType);
            arena.result("argand_surface_child", parent, bounds, pointerSlot(arena, nativeMask), pointerSlot(arena, out));
            let alpha;
            if (nativeMask) {
                const type = "ArgandSurfaceMask";
                const count = nativeField(arena, nativeMask, type, "count");
                if (count)
                    alpha = arena.read(arena.pointer(nativeMask + arena.api.field(type, "alpha").offset), count);
            }
            return new OwnedSurface(this.#runtime, this.#owner, this.#useFrame, surfaceSnapshot(arena, out), alpha, this);
        });
    }
    get clip() {
        return this.#call((arena, view) => {
            const out = arena.value("ArgandCellRect");
            arena.result("argand_surface_clip", view, pointerSlot(arena, out));
            return nativeBounds(arena, out);
        });
    }
    coverage(at) {
        return this.#call((arena, view) => {
            const out = arena.value("double");
            arena.result("argand_surface_coverage", view, cellPointSlot(arena, at), pointerSlot(arena, out));
            return arena.float64(out);
        });
    }
    fill(bounds, color, owner = 0n) {
        this.#call((arena, view) => {
            const rect = arena.value("ArgandCellRect");
            writeNativeBounds(arena, rect, bounds);
            const rgba = arena.value("ArgandRgba");
            arena.setUnsigned(rgba, arena.api.size("ArgandRgba"), BigInt(packedColor(color)));
            arena.result("argand_surface_fill", view, rect, rgba, ownerSlot(arena, owner));
        });
    }
    glyph(at, glyph, columns, style, owner = 0n) {
        this.#call((arena, view) => {
            const value = arena.value("ArgandCellStyle");
            writeCellStyle(arena, value, style);
            arena.result("argand_surface_glyph", view, cellPointSlot(arena, at), arena.byteView(glyph), glyphColumns(this.#runtime, arena, columns), value, ownerSlot(arena, owner));
        });
    }
    link(address) {
        this.#call((arena, view) => arena.result("argand_surface_link", view, arena.byteView(address)));
    }
    letters(letters) {
        this.#call((arena, view) => arena.result("argand_surface_letters", view, u32Slot(arena, letters)));
    }
    picture(bounds, picture, paint = {}, owner = 0n) {
        const failure = (code) => this.#runtime.failure(code);
        this.#call((arena, view) => arena.result("argand_surface_picture", view, boundsSlot(arena, bounds), pointerSlot(arena, pictureHandle(this.#runtime.raw, picture, failure)), picturePaint(arena, paint, failure), ownerSlot(arena, owner)));
    }
    fillGradient(bounds, fill) {
        this.#call((arena, view) => arena.result("argand_surface_fill_gradient", view, boundsSlot(arena, bounds), gradientFill(arena, fill)));
    }
    glass(bounds, glass, owner = 0n) {
        this.#call((arena, view) => arena.result("argand_surface_glass", view, boundsSlot(arena, bounds), glassPointer(arena, glass), ownerSlot(arena, owner)));
    }
    blendFill(bounds, color, composite, owner = 0n) {
        this.#call((arena, view) => arena.result("argand_surface_blend_fill", view, boundsSlot(arena, bounds), rgbaSlot(arena, color), compositePointer(arena, composite), ownerSlot(arena, owner)));
    }
    blendCells(bounds, cells, composite, owner = 0n) {
        if (cells.length !== bounds.size.columns * bounds.size.rows) {
            throw new RangeError(`${bounds.size.columns} by ${bounds.size.rows} cells are not ${cells.length}`);
        }
        this.#call((arena, view) => arena.result("argand_surface_blend_cells", view, boundsSlot(arena, bounds), blendedCells(arena, cells), compositePointer(arena, composite), ownerSlot(arena, owner)));
    }
    eraseGlyph(at) {
        this.#call((arena, view) => arena.result("argand_surface_erase_glyph", view, cellPointSlot(arena, at)));
    }
    paintText(at, layout, options) {
        this.#call((arena, view) => {
            const position = cellPointSlot(arena, at);
            const settings = textPaintOptions(this.#runtime, arena, options);
            OwnedTextLayout.use(this.#runtime, layout, handle => arena.result("argand_text_paint", view, position, pointerSlot(arena, handle), settings));
        });
    }
    paintStyledText(at, layout, options, styles) {
        this.#call((arena, view) => drawStyledText(this.#runtime, arena, "argand_style_text_paint", view, at, layout, options, styles));
    }
    paintTextEffect(at, layout, options, effect) {
        this.#call((arena, view) => drawTextEffect(this.#runtime, arena, "argand_text_effect_paint", view, at, layout, options, effect));
    }
    #layers(call) {
        this.#call((arena, view, frame) => {
            const batch = new FrameArguments(this.#runtime, arena);
            try {
                batch.alreadyBorrowed(this.#owner, frame);
                call(batch, arena.pointer(view));
            }
            finally {
                batch.close();
            }
        });
    }
    compose(layers) {
        this.#layers((batch, view) => {
            const arena = batch.arena;
            const type = "ArgandSurfaceLayer";
            batch.run("argand_surface_compose", view, type, layers, (out, layer) => {
                setNativeField(arena, out, type, "source", batch.frame(layer.source));
                writeNativeBounds(arena, out + arena.api.field(type, "region").offset, layer.region);
                writeCellPoint(arena, out + arena.api.field(type, "position").offset, layer.position);
                arena.setFloat64(out + arena.api.field(type, "opacity").offset, layer.opacity ?? 1);
                const mask = layer.mask;
                if (mask)
                    setNativeField(arena, out, type, "mask", nativeSurfaceMask(arena, mask));
                if (layer.composite)
                    setNativeField(arena, out, type, "composite", arena.pointer(compositePointer(arena, layer.composite)));
                writeSurfaceOwners(batch, out, type, layer.owners);
            });
        });
    }
    projectPanels(layers) {
        this.#layers((batch, view) => {
            batch.run("argand_surface_project_panels", view, "ArgandPanelLayer", layers, (out, layer) => {
                writePanelLayer(batch, out, layer);
                writeSurfaceOwners(batch, out, "ArgandPanelLayer", layer.owners);
            });
        });
    }
}
class PublishedFrame {
    runtime;
    useTree;
    constructor(runtime, useTree) {
        this.runtime = runtime;
        this.useTree = useTree;
    }
    get size() {
        return this.useTree(tree => this.runtime.withBuffer(8, out => {
            this.runtime.native.argand_wasm_tree_frame_size(tree, out);
            const data = this.runtime.view();
            return { columns: data.getUint32(out, true), rows: data.getUint32(out + 4, true) };
        }));
    }
    cell(at) {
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
    links() {
        return this.useTree(tree => this.runtime.raw.withArena(arena => readLinks(arena, arena.call("argand_tree_frame", pointerSlot(arena, tree)))));
    }
    picture(at) {
        return this.useTree(tree => this.runtime.raw.withArena(arena => readPicture(this.runtime.raw, arena, arena.call("argand_tree_frame", pointerSlot(arena, tree)), at, code => this.runtime.failure(code))));
    }
    copy() {
        return this.useTree(tree => this.runtime.raw.withArena(arena => copyFrame(arena, arena.call("argand_tree_frame", pointerSlot(arena, tree)), handle => new OwnedOffscreenFrame(this.runtime, handle))));
    }
}
class OwnedTree {
    runtime;
    #handle;
    #busy = false;
    #publication = {};
    #nodes = new WeakSet();
    #editorViews = new Map();
    #editorResources = new Map();
    #receivers = new Map();
    /** Host callbacks a node's native records borrow, by node and by the option that holds them. */
    #nodeCallbacks = new Map();
    #failures = [];
    constructor(runtime, handle) {
        this.runtime = runtime;
        this.#handle = handle;
    }
    #acquireTree() {
        if (this.#busy)
            throw this.runtime.failure(6);
        if (this.#handle === 0)
            throw this.runtime.failure(5);
        this.#busy = true;
        try {
            for (const resource of this.#editorResources.keys())
                resource.borrow(this);
            return this.#handle;
        }
        catch (cause) {
            this.#releaseTree();
            throw cause;
        }
    }
    #releaseTree() {
        for (const resource of this.#editorResources.keys())
            resource.release(this);
        this.#busy = false;
    }
    #withTree(call, reconcileViews = false) {
        const tree = this.#acquireTree();
        try {
            return call(tree);
        }
        finally {
            try {
                if (reconcileViews)
                    this.#pruneNodeResources(tree);
            }
            finally {
                this.#releaseTree();
            }
        }
    }
    #claimFrame(publication, destination) {
        const sameTree = destination === this;
        const tree = sameTree ? this.#handle : this.#acquireTree();
        if (this.#publication !== publication) {
            if (!sameTree)
                this.#releaseTree();
            throw this.runtime.failure(5);
        }
        return sameTree ? { handle: tree, published: true } :
            { handle: tree, published: true, release: () => this.#releaseTree() };
    }
    #validated(node) {
        if (!this.#nodes.has(node))
            throw this.runtime.failure(1);
        return node;
    }
    sameNode(left, right) {
        return left !== undefined && right !== undefined &&
            this.#nodes.has(left) && this.#nodes.has(right) &&
            left.slot === right.slot && left.generation === right.generation;
    }
    #node(data, address) {
        const generation = data.getUint32(address + 4, true);
        if (generation === 0)
            return undefined;
        const node = Object.freeze({ slot: data.getUint32(address, true), generation });
        this.#nodes.add(node);
        return node;
    }
    #nodeFromNative(arena, address) {
        const node = Object.freeze({ slot: nativeField(arena, address, "ArgandNodeId", "slot"),
            generation: nativeField(arena, address, "ArgandNodeId", "generation") });
        this.#nodes.add(node);
        return node;
    }
    #writeNativeNode(arena, address, tree, node) {
        const treeField = arena.api.field("ArgandNodeId", "tree");
        arena.setPointer(address + treeField.offset, tree);
        setNativeField(arena, address, "ArgandNodeId", "slot", node.slot);
        setNativeField(arena, address, "ArgandNodeId", "generation", node.generation);
    }
    #retainEditorResource(resource) {
        const handle = resource.retainView(this);
        this.#editorResources.set(resource, (this.#editorResources.get(resource) ?? 0) + 1);
        return handle;
    }
    #dropEditorResource(resource) {
        const count = (this.#editorResources.get(resource) ?? 0) - 1;
        if (count === 0) {
            this.#editorResources.delete(resource);
            resource.release(this);
        }
        else {
            this.#editorResources.set(resource, count);
        }
        resource.dropView();
    }
    #dropEditorView(node, resources) {
        this.#editorViews.delete(node);
        for (const resource of resources)
            this.#dropEditorResource(resource);
    }
    #dropReceiver(id) {
        const receiver = this.#receivers.get(id);
        if (receiver) {
            receiver.handler.close();
            this.#receivers.delete(id);
        }
    }
    #pruneNodeResources(tree) {
        if (this.#editorViews.size === 0 && this.#receivers.size === 0 && this.#nodeCallbacks.size === 0)
            return;
        this.runtime.raw.withArena(arena => {
            const handle = pointerSlot(arena, tree);
            const id = arena.value("ArgandNodeId");
            const out = pointerSlot(arena, arena.value("ArgandNodeGeometry"));
            const resultSize = arena.api.size("ArgandResult");
            const stale = (node) => {
                this.#writeNativeNode(arena, id, tree, node);
                const result = arena.call("argand_tree_geometry", handle, id, out);
                return arena.unsigned(result, resultSize) === 5n;
            };
            for (const [node, resources] of this.#editorViews) {
                if (stale(node))
                    this.#dropEditorView(node, resources);
            }
            for (const [registration, receiver] of this.#receivers) {
                if (stale(receiver.owner))
                    this.#dropReceiver(registration);
            }
            for (const [key, entry] of this.#nodeCallbacks) {
                if (!stale(entry.node))
                    continue;
                this.#nodeCallbacks.delete(key);
                for (const registration of entry.slots.values())
                    registration.close();
            }
        });
    }
    /** @internal Callbacks for native records that run during this tree's calls. */
    get hookHost() {
        return { raw: this.runtime.raw, fail: (phase, cause) => this.callbackFailure(phase, cause),
            paint: (context, borrow) => paintView(this.runtime, this, context, borrow),
            isolate: call => this.runtime.withoutComponentContext(call) };
    }
    /** Keep a node's registration after its native call succeeded, closing the one it replaces. */
    #retainCallbacks(node, slot, registration) {
        const key = `${node.slot}:${node.generation}`;
        let entry = this.#nodeCallbacks.get(key);
        entry?.slots.get(slot)?.close();
        entry?.slots.delete(slot);
        if (!registration)
            return;
        if (!entry)
            this.#nodeCallbacks.set(key, entry = { node, slots: new Map() });
        entry.slots.set(slot, registration);
    }
    /** Build callback-bearing records, run the native call, and keep or release the callbacks. */
    #withCallbacks(slot, build, call) {
        return this.withNative(scope => {
            const made = [];
            try {
                const value = build(scope.arena, registration => made.push(registration));
                const node = call(scope, value);
                this.#retainCallbacks(node, slot, made.length ? new Registration(undefined, undefined, made) : undefined);
                return node;
            }
            catch (cause) {
                for (const registration of made)
                    registration.close();
                throw cause;
            }
        });
    }
    #postProcess;
    setPostProcess(process) {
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
            }
            catch (cause) {
                callbacks?.close();
                throw cause;
            }
            this.#postProcess?.close();
            this.#postProcess = callbacks;
        });
    }
    setPaintHook(node, hook) {
        this.#withCallbacks("paintHook", (arena, keep) => {
            if (!hook)
                return 0;
            const record = arena.value("ArgandPaintHook");
            keep(paintHookRecord(this.hookHost, arena, record, hook));
            return record;
        }, (scope, record) => {
            scope.arena.result("argand_tree_set_paint_hook", scope.handle(), scope.node(node), pointerSlot(scope.arena, record));
            return node;
        });
    }
    setMaterial(node, material) {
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
                const at = (name) => record + lasting.api.field(type, name).offset;
                if (material.ink)
                    setNativeField(lasting, record, type, "ink", paintSourceAddress(runtime, lasting, material.ink));
                if (material.fill)
                    setNativeField(lasting, record, type, "fill", paintSourceAddress(runtime, lasting, material.fill));
                if (material.origin)
                    writeCellPoint(lasting, at("origin"), material.origin);
                setNativeField(lasting, record, type, "centers", material.centers ? 1 : 0);
                for (const [key, name] of [["index", "index"], ["inkOpacity", "ink_opacity"], ["fillOpacity", "fill_opacity"],
                    ["indexStep", "index_step"], ["fillIndexStep", "fill_index_step"]]) {
                    lasting.setFloat64(at(name), material[key] ?? 0);
                }
                setNativeField(lasting, record, type, "repaint_us", toU64(material.repaintUs ?? 0n));
                if (material.inkComposite)
                    setNativeField(lasting, record, type, "ink_composite", lasting.pointer(compositePointer(lasting, material.inkComposite)));
                if (material.fillComposite)
                    setNativeField(lasting, record, type, "fill_composite", lasting.pointer(compositePointer(lasting, material.fillComposite)));
                setNativeField(lasting, record, type, "ink_effects", effectsArray(lasting, material.inkEffects));
                setNativeField(lasting, record, type, "ink_effect_count", material.inkEffects?.length ?? 0);
                setNativeField(lasting, record, type, "fill_effects", effectsArray(lasting, material.fillEffects));
                setNativeField(lasting, record, type, "fill_effect_count", material.fillEffects?.length ?? 0);
                const hook = arena.value("ArgandPaintHook");
                copyNativeValue(arena, "ArgandPaintHook", hook, arena.call("argand_material_hook", pointerSlot(arena, record)));
                keep(new Registration(undefined, undefined, [], lasting));
                return hook;
            }
            catch (cause) {
                lasting.close();
                throw cause;
            }
        }, (scope, hook) => {
            scope.arena.result("argand_tree_set_paint_hook", scope.handle(), scope.node(node), pointerSlot(scope.arena, hook));
            return node;
        });
    }
    #backdropRecord(backdrop, keep) {
        requireSpatial(this.runtime);
        const runtime = this.runtime, lasting = runtime.raw.openArena();
        try {
            // The node borrows the layers, their arrays and the flight plan until it is removed or set again.
            const record = writeBackdropOptions(lasting, backdrop, code => runtime.failure(code));
            keep(new Registration(undefined, undefined, [], lasting));
            return record;
        }
        catch (cause) {
            lasting.close();
            throw cause;
        }
    }
    mountBackdrop(backdrop, options = {}) {
        return this.#mountWithCallbacks("argand_backdrop_mount", "options", options, (arena, keep) => [pointerSlot(arena, this.#backdropRecord(backdrop, keep))]);
    }
    setBackdrop(node, backdrop) {
        this.#setWithCallbacks("argand_backdrop_set", "options", node, (arena, keep) => [pointerSlot(arena, this.#backdropRecord(backdrop, keep))]);
    }
    eventNode(arena, node) {
        const out = arena.value("ArgandNodeId");
        this.#writeNativeNode(arena, out, this.#handle, this.#validated(node));
        return out;
    }
    callbackFailure(phase, cause) {
        this.#failures.push({ phase, cause });
    }
    #finish(status) {
        const failures = this.#failures;
        this.#failures = [];
        if (failures.length)
            throw new CallError(status ? this.runtime.failure(status) : null, failures);
        this.runtime.check(status);
    }
    #mount(options, call) {
        return this.#withTree(tree => this.runtime.withBuffer(8, out => {
            const parent = options.parent;
            const id = parent ? this.#validated(parent) : { slot: 0, generation: 0 };
            this.#finish(call(tree, id.slot, id.generation, out));
            const node = this.#node(this.runtime.view(), out);
            if (!node)
                throw this.runtime.failure(5);
            return node;
        }));
    }
    mountBox(kind, options = {}, gap = 0) {
        return this.#mount(options, (tree, slot, generation, out) => this.runtime.native.argand_wasm_tree_mount_box(tree, slot, generation, mountFlags(options), toU32(boxKind[kind]), toU32(gap), out));
    }
    mountBoxLayout(layout, options = {}) {
        return this.#mountStock("argand_box_layout_mount", options, arena => [pointerSlot(arena, boxLayout(this.runtime, arena, layout))]);
    }
    setBoxLayout(node, layout) {
        this.withNative(scope => {
            const arena = scope.arena;
            arena.result("argand_box_layout_set", scope.handle(), scope.node(node), pointerSlot(arena, boxLayout(this.runtime, arena, layout)));
        });
    }
    mountRule(rule, options = {}) {
        return this.#mountStock("argand_rule_mount", options, arena => [ruleOptions(arena, rule)]);
    }
    setRule(node, rule) {
        this.withNative(scope => {
            const arena = scope.arena;
            arena.result("argand_rule_set", scope.handle(), scope.node(node), ruleOptions(arena, rule));
        });
    }
    mountLabel(value, options = {}, style = defaultStyle, link = "", letters = 0, keys = false) {
        if (link.length || letters || keys) {
            return this.#mountStock("argand_label_mount", options, arena => [labelOptions(arena, value, style, link, letters, keys)]);
        }
        return this.#mount(options, (tree, slot, generation, out) => this.runtime.withBytes(value, (address, count) => this.runtime.native.argand_wasm_tree_mount_label(tree, slot, generation, mountFlags(options), address, count, packedColor(style.foreground), packedColor(style.background), out)));
    }
    #mountStockResult(scope, name, options, values) {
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
    #mountStock(name, options, values) {
        return this.withNative(scope => scope.adopt(this.#mountStockResult(scope, name, options, values)));
    }
    mountButton(label, options = {}, style) {
        return this.#mountStock("argand_button_mount", options, arena => [arena.byteView(label), controlStyle(arena, style)]);
    }
    configureButton(node, label, style) {
        this.#configureControl("argand_button_configure", node, label, style);
    }
    configureItem(node, label, style) {
        this.#configureControl("argand_item_configure", node, label, style);
    }
    configureCheckbox(node, label, style) {
        this.#configureControl("argand_checkbox_configure", node, label, style);
    }
    #configureControl(name, node, label, style) {
        this.withNative(scope => scope.arena.result(name, scope.handle(), scope.node(node), scope.arena.byteView(label), controlStyle(scope.arena, style)));
    }
    buttonPressed(node) {
        return this.#controlFlag("argand_button_pressed", node);
    }
    mountItem(label, selected, options = {}, style) {
        return this.#mountStock("argand_item_mount", options, arena => [arena.byteView(label), controlStyle(arena, style), boolSlot(arena, selected)]);
    }
    item(node) {
        return this.#controlFlag("argand_item_get", node);
    }
    setItem(node, selected) {
        this.#setControlFlag("argand_item_set", node, selected);
    }
    mountCheckbox(label, checked, options = {}, style) {
        return this.#mountStock("argand_checkbox_mount", options, arena => [arena.byteView(label), controlStyle(arena, style), boolSlot(arena, checked)]);
    }
    checkbox(node) {
        return this.#controlFlag("argand_checkbox_get", node);
    }
    setCheckbox(node, checked) {
        this.#setControlFlag("argand_checkbox_set", node, checked);
    }
    #controlFlag(getter, node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("_Bool");
            arena.result(getter, scope.handle(), scope.node(node), pointerSlot(arena, out));
            return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
        });
    }
    #setControlFlag(setter, node, value) {
        this.withNative(scope => scope.arena.result(setter, scope.handle(), scope.node(node), boolSlot(scope.arena, value)));
    }
    mountMenu(menu, options = {}) {
        return this.#mountStock("argand_menu_mount", options, arena => [menuOptions(arena, menu)]);
    }
    configureMenu(node, menu) {
        this.withNative(scope => scope.arena.result("argand_menu_configure", scope.handle(), scope.node(node), menuOptions(scope.arena, menu)));
    }
    openMenuAt(node, x, y) {
        this.withNative(scope => {
            const point = scope.arena.value("ArgandCellPoint");
            setNativeField(scope.arena, point, "ArgandCellPoint", "x", x | 0);
            setNativeField(scope.arena, point, "ArgandCellPoint", "y", y | 0);
            scope.arena.result("argand_menu_open_at", scope.handle(), scope.node(node), point);
        });
    }
    closeMenu(node) {
        this.withNative(scope => scope.arena.result("argand_menu_close", scope.handle(), scope.node(node)));
    }
    menu(node) {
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
    mountPaletteCommand(palette, options = {}) {
        return this.#mountStock("argand_palette_command_mount", options, arena => [paletteCommandOptions(arena, palette)]);
    }
    configurePaletteCommand(node, palette) {
        this.withNative(scope => scope.arena.result("argand_palette_command_configure", scope.handle(), scope.node(node), paletteCommandOptions(scope.arena, palette)));
    }
    setPaletteQuery(node, query) {
        this.withNative(scope => scope.arena.result("argand_palette_command_set_query", scope.handle(), scope.node(node), scope.arena.byteView(query)));
    }
    paletteQuery(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("ArgandByteView");
            arena.result("argand_palette_command_query", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return readByteView(this.runtime, arena, out);
        });
    }
    paletteCommand(node) {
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
    paletteMatches(node) {
        const matches = this.paletteCommand(node).matches;
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("size_t"), at = arena.value("size_t");
            const found = [];
            for (let rank = 0; rank < matches; rank++) {
                arena.setUnsigned(at, arena.api.size("size_t"), BigInt(rank));
                arena.result("argand_palette_command_match", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
                found.push(Number(arena.unsigned(out, arena.api.size("size_t"))));
            }
            return found;
        });
    }
    mountTabs(tabs, options = {}) {
        return this.#mountStock("argand_tabs_mount", options, arena => [tabsOptions(arena, tabs)]);
    }
    configureTabs(node, tabs) {
        this.withNative(scope => scope.arena.result("argand_tabs_configure", scope.handle(), scope.node(node), tabsOptions(scope.arena, tabs)));
    }
    selectTab(node, index) {
        this.withNative(scope => {
            const arena = scope.arena;
            const at = arena.value("size_t");
            arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
            arena.result("argand_tabs_select", scope.handle(), scope.node(node), at);
        });
    }
    tabs(node) {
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
    mountToasts(toasts = {}, options = {}) {
        return this.#mountStock("argand_toasts_mount", options, arena => [toastsOptions(arena, toasts)]);
    }
    configureToasts(node, toasts = {}) {
        this.withNative(scope => scope.arena.result("argand_toasts_configure", scope.handle(), scope.node(node), toastsOptions(scope.arena, toasts)));
    }
    postToast(node, card, lasts = 0n) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const time = arena.value("ArgandTimeUs");
            arena.setUnsigned(time, 8, toU64(lasts));
            const out = arena.value("ArgandNodeId");
            arena.result("argand_toasts_post", scope.handle(), scope.node(node), notificationOptions(this.runtime, arena, card), time, pointerSlot(arena, out));
            return scope.adopt(out);
        });
    }
    toasts(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandToastsState";
            const out = arena.value(type);
            arena.result("argand_toasts_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return { shown: nativeField(arena, out, type, "shown"), waiting: nativeField(arena, out, type, "waiting") };
        });
    }
    mountPages(pages, options = {}) {
        return this.#mountStock("argand_pages_mount", options, arena => [pagesOptions(arena, pages)]);
    }
    configurePages(node, pages) {
        this.withNative(scope => scope.arena.result("argand_pages_configure", scope.handle(), scope.node(node), pagesOptions(scope.arena, pages)));
    }
    setPage(node, page) {
        this.withNative(scope => {
            const arena = scope.arena;
            const at = arena.value("size_t");
            arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(page)));
            arena.result("argand_pages_set", scope.handle(), scope.node(node), at);
        });
    }
    pages(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandPagesState";
            const out = arena.value(type);
            arena.result("argand_pages_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return { current: nativeField(arena, out, type, "current"), count: nativeField(arena, out, type, "count") };
        });
    }
    mountBreadcrumb(breadcrumb, options = {}) {
        return this.#mountStock("argand_breadcrumb_mount", options, arena => [breadcrumbOptions(arena, breadcrumb)]);
    }
    configureBreadcrumb(node, breadcrumb) {
        this.withNative(scope => scope.arena.result("argand_breadcrumb_configure", scope.handle(), scope.node(node), breadcrumbOptions(scope.arena, breadcrumb)));
    }
    breadcrumb(node) {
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
    mountAccordion(accordion, options = {}) {
        return this.#mountStock("argand_accordion_mount", options, arena => [accordionOptions(arena, accordion)]);
    }
    configureAccordion(node, accordion) {
        this.withNative(scope => scope.arena.result("argand_accordion_configure", scope.handle(), scope.node(node), accordionOptions(scope.arena, accordion)));
    }
    setSection(node, index, open) {
        this.withNative(scope => {
            const arena = scope.arena;
            const at = arena.value("size_t");
            arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
            arena.result("argand_accordion_set", scope.handle(), scope.node(node), at, boolSlot(arena, open));
        });
    }
    sectionOpen(node, index) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const at = arena.value("size_t"), out = arena.value("_Bool");
            arena.setUnsigned(at, arena.api.size("size_t"), BigInt(toU32(index)));
            arena.result("argand_accordion_is_open", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
            return arena.unsigned(out, arena.api.size("_Bool")) !== 0n;
        });
    }
    accordion(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandAccordionState";
            const out = arena.value(type);
            arena.result("argand_accordion_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return { current: nativeField(arena, out, type, "current"), opened: nativeField(arena, out, type, "opened") };
        });
    }
    mountSlider(slider, options = {}) {
        return this.#mountStock("argand_slider_mount", options, arena => [sliderOptions(arena, slider)]);
    }
    configureSlider(node, slider) {
        this.withNative(scope => scope.arena.result("argand_slider_configure", scope.handle(), scope.node(node), sliderOptions(scope.arena, slider)));
    }
    setSlider(node, value, high = value) {
        this.withNative(scope => {
            const arena = scope.arena;
            const low = arena.value("double"), top = arena.value("double");
            arena.setFloat64(low, value);
            arena.setFloat64(top, high);
            arena.result("argand_slider_set", scope.handle(), scope.node(node), low, top);
        });
    }
    slider(node) {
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
    mountSplit(split, options = {}) {
        return this.#mountStock("argand_split_mount", options, arena => [splitOptions(arena, split)]);
    }
    configureSplit(node, split) {
        this.withNative(scope => scope.arena.result("argand_split_configure", scope.handle(), scope.node(node), splitOptions(scope.arena, split)));
    }
    setSplit(node, shares) {
        this.withNative(scope => {
            const arena = scope.arena;
            const list = shares.length ? arena.allocate(shares.length * 8) : 0;
            shares.forEach((share, index) => arena.setFloat64(list + index * 8, share));
            arena.result("argand_split_set", scope.handle(), scope.node(node), pointerSlot(arena, list), sizeSlot(arena, shares.length));
        });
    }
    split(node) {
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
    mountTooltips(tooltips = {}, options = {}) {
        return this.#mountStock("argand_tooltips_mount", { hitTestable: true, ...options, focusable: false }, arena => [tooltipOptions(arena, tooltips)]);
    }
    configureTooltips(node, tooltips) {
        this.withNative(scope => scope.arena.result("argand_tooltips_configure", scope.handle(), scope.node(node), tooltipOptions(scope.arena, tooltips)));
    }
    setTooltip(host, node, text) {
        this.withNative(scope => scope.arena.result("argand_tooltip_set", scope.handle(), scope.node(host), scope.node(node), scope.arena.byteView(text)));
    }
    tooltips(node) {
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
    splitSizes(node) {
        return this.withNative(scope => {
            const arena = scope.arena, sizeT = arena.api.size("size_t");
            const count = arena.value("size_t");
            arena.result("argand_split_sizes", scope.handle(), scope.node(node), pointerSlot(arena, 0), sizeSlot(arena, 0), pointerSlot(arena, count));
            const parts = Number(arena.unsigned(count, sizeT));
            if (parts === 0)
                return [];
            const list = arena.allocate(parts * 4);
            arena.result("argand_split_sizes", scope.handle(), scope.node(node), pointerSlot(arena, list), sizeSlot(arena, parts), pointerSlot(arena, count));
            return Array.from({ length: parts }, (_, index) => Number(arena.unsigned(list + index * 4, 4)));
        });
    }
    mountChoice(choice, options = {}) {
        return this.#mountStock("argand_choice_mount", options, arena => [choiceOptions(arena, choice)]);
    }
    configureChoice(node, choice) {
        this.withNative(scope => scope.arena.result("argand_choice_configure", scope.handle(), scope.node(node), choiceOptions(scope.arena, choice)));
    }
    choice(node) {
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
    setChoice(node, selected) {
        this.withNative(scope => {
            const arena = scope.arena;
            const index = arena.value("size_t");
            arena.setUnsigned(index, arena.api.size("size_t"), BigInt(choiceIndex(selected)));
            arena.result("argand_choice_set", scope.handle(), scope.node(node), index);
        });
    }
    mountTable(table, options = {}) {
        return this.#mountStock("argand_table_mount", options, arena => [tableOptions(arena, table)]);
    }
    configureTable(node, table) {
        this.withNative(scope => scope.arena.result("argand_table_configure", scope.handle(), scope.node(node), tableOptions(scope.arena, table)));
    }
    setTable(node, state) {
        this.withNative(scope => scope.arena.result("argand_table_set", scope.handle(), scope.node(node), tableState(scope.arena, state)));
    }
    table(node) {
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
    tableRow(node, index) {
        return this.withNative(scope => {
            const arena = scope.arena, at = arena.value("uint32_t"), out = arena.value("uint32_t");
            arena.setUnsigned(at, 4, BigInt(toU32(index)));
            arena.result("argand_table_row", scope.handle(), scope.node(node), at, pointerSlot(arena, out));
            return Number(arena.unsigned(out, 4));
        });
    }
    resizeTableColumn(node, column, width) {
        this.withNative(scope => scope.arena.result("argand_table_resize", scope.handle(), scope.node(node), enumSlot(scope.arena, "uint32_t", column), enumSlot(scope.arena, "uint32_t", width)));
    }
    tableWidths(node, count) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.allocate(4 * Math.max(toU32(count), 1));
            arena.result("argand_table_widths", scope.handle(), scope.node(node), pointerSlot(arena, out), enumSlot(arena, "uint32_t", count));
            return Array.from({ length: count }, (_, index) => Number(arena.unsigned(out + 4 * index, 4)));
        });
    }
    mountLanes(lanes, options = {}) {
        return this.#mountStock("argand_lanes_mount", options, arena => [lanesOptions(arena, lanes)]);
    }
    configureLanes(node, lanes) {
        this.withNative(scope => scope.arena.result("argand_lanes_configure", scope.handle(), scope.node(node), lanesOptions(scope.arena, lanes)));
    }
    setLanes(node, state) {
        this.withNative(scope => scope.arena.result("argand_lanes_set", scope.handle(), scope.node(node), lanesState(scope.arena, state)));
    }
    lanes(node) {
        return this.withNative(scope => lanesView(scope.arena, scope.handle(), scope.node(node)));
    }
    laneMarkPlace(node, mark) {
        return this.withNative(scope => laneMarkPlace(scope.arena, scope.handle(), scope.node(node), mark));
    }
    mountDiff(diff, options = {}) {
        return this.#mountStock("argand_diff_view_mount", options, arena => [diffViewOptions(arena, diff)]);
    }
    configureDiff(node, diff) {
        this.withNative(scope => scope.arena.result("argand_diff_view_configure", scope.handle(), scope.node(node), diffViewOptions(scope.arena, diff)));
    }
    setDiff(node, state) {
        this.withNative(scope => scope.arena.result("argand_diff_view_set", scope.handle(), scope.node(node), diffState(scope.arena, state)));
    }
    foldDiff(node, section, folded = true) {
        this.withNative(scope => scope.arena.result("argand_diff_view_fold", scope.handle(), scope.node(node), enumSlot(scope.arena, "uint32_t", section ?? choiceNone), boolSlot(scope.arena, folded)));
    }
    diffFolded(node, section) {
        return this.withNative(scope => {
            const arena = scope.arena, out = boolSlot(arena, false);
            arena.result("argand_diff_view_folded", scope.handle(), scope.node(node), enumSlot(arena, "uint32_t", section), pointerSlot(arena, out));
            return arena.unsigned(out, 1) !== 0n;
        });
    }
    diff(node) {
        return this.withNative(scope => readDiffShown(scope.arena, scope.handle(), scope.node(node)));
    }
    /** The difference of a view, borrowed for the call. */
    #shownDiff(node, read) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("pointer");
            arena.result("argand_diff_view_diff", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return read(arena, arena.pointer(out));
        });
    }
    diffLines(node, first, count) {
        return this.#shownDiff(node, (arena, diff) => readDiffLines(arena, diff, first, count));
    }
    diffSections(node) {
        return this.#shownDiff(node, readDiffSections);
    }
    mountTerminal(terminal, options = {}) {
        return this.#mountStock("argand_terminal_view_mount", options, arena => [terminalViewOptions(arena, terminal)]);
    }
    configureTerminal(node, terminal) {
        this.withNative(scope => scope.arena.result("argand_terminal_view_configure", scope.handle(), scope.node(node), terminalViewOptions(scope.arena, terminal)));
    }
    terminalShown(node) {
        return this.withNative(scope => readTerminalShown(scope.arena, scope.handle(), scope.node(node)));
    }
    scrollTerminal(node, line) {
        this.withNative(scope => scope.arena.result("argand_terminal_view_scroll", scope.handle(), scope.node(node), terminalLineSlot(scope.arena, line)));
    }
    selectTerminal(node, range) {
        this.withNative(scope => scope.arena.result("argand_terminal_view_select", scope.handle(), scope.node(node), range ? terminalRange(scope.arena, range) : pointerSlot(scope.arena, 0)));
    }
    mountCode(code, options = {}) {
        return this.#mountStock("argand_code_mount", options, arena => [codeOptions(arena, code)]);
    }
    configureCode(node, code) {
        this.withNative(scope => scope.arena.result("argand_code_configure", scope.handle(), scope.node(node), codeOptions(scope.arena, code)));
    }
    mountMarkdown(markdown, options = {}) {
        return this.#mountStock("argand_markdown_mount", options, arena => [markdownOptions(arena, markdown)]);
    }
    configureMarkdown(node, markdown) {
        this.withNative(scope => scope.arena.result("argand_markdown_configure", scope.handle(), scope.node(node), markdownOptions(scope.arena, markdown)));
    }
    setMarkdown(node, text, open = false) {
        this.withNative(scope => scope.arena.result("argand_markdown_set", scope.handle(), scope.node(node), scope.arena.byteView(text), boolSlot(scope.arena, open)));
    }
    appendMarkdown(node, more, open = false) {
        this.withNative(scope => scope.arena.result("argand_markdown_append", scope.handle(), scope.node(node), scope.arena.byteView(more), boolSlot(scope.arena, open)));
    }
    markdown(node) {
        return this.withNative(scope => {
            const arena = scope.arena, type = "ArgandMarkdownView", out = arena.value(type);
            arena.result("argand_markdown_view", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return { bytes: nativeField(arena, out, type, "bytes"), blocks: nativeField(arena, out, type, "blocks"), open: Boolean(nativeField(arena, out, type, "open")) };
        });
    }
    mountProgress(progress, options = {}) {
        return this.#mountStock("argand_progress_mount", options, arena => [progressOptions(arena, progress)]);
    }
    setProgress(node, progress) {
        this.withNative(scope => scope.arena.result("argand_progress_set", scope.handle(), scope.node(node), progressOptions(scope.arena, progress)));
    }
    progress(node) {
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
    mountCursor(cursor, options = {}) {
        return this.#mountStock("argand_cursor_mount", options, arena => [cursorOptions(arena, cursor)]);
    }
    setCursor(node, cursor) {
        this.withNative(scope => scope.arena.result("argand_cursor_set", scope.handle(), scope.node(node), cursorOptions(scope.arena, cursor)));
    }
    mountWait(wait, options = {}) {
        return this.#mountStock("argand_wait_mount", options, arena => [waitOptions(arena, wait)]);
    }
    setWait(node, wait) {
        this.withNative(scope => scope.arena.result("argand_wait_set", scope.handle(), scope.node(node), waitOptions(scope.arena, wait)));
    }
    mountScrollbar(bar, options = {}) {
        return this.#mountStock("argand_scrollbar_mount", options, arena => [scrollbarOptions(arena, bar)]);
    }
    setScrollbar(node, bar) {
        this.withNative(scope => scope.arena.result("argand_scrollbar_set", scope.handle(), scope.node(node), scrollbarOptions(scope.arena, bar)));
    }
    scrollbar(node) {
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
                ...Object.fromEntries(scrollbarGlyphFields.map(([key, field]) => [key, readGlyph(arena, out + arena.api.field(type, field).offset)]).filter(([, value]) => value !== "")) };
        });
    }
    mountEditorView(view, options = {}) {
        return this.withNative(scope => {
            const editor = sameRuntimeResource(this.runtime, editorResources.get(view.editor));
            const keys = view.keys;
            const bank = keys?.registers;
            const registers = bank === undefined ? undefined : sameRuntimeResource(this.runtime, registerResources.get(bank));
            const resources = [];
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
            }
            finally {
                if (!mounted)
                    for (const resource of resources)
                        this.#dropEditorResource(resource);
            }
        });
    }
    scrollEditorView(node, requested) {
        this.withNative(scope => {
            const arena = scope.arena;
            const offset = arena.value("ArgandCellSize");
            writeNativeSize(arena, offset, requested);
            arena.result("argand_editor_view_scroll", scope.handle(), scope.node(node), offset);
        });
    }
    editorViewOffset(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("ArgandCellSize");
            arena.result("argand_editor_view_offset", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return nativeSize(arena, out);
        });
    }
    mountPanel(panel, options = {}) {
        return this.#mountWithCallbacks("argand_panel_mount", "options", options, (arena, keep) => [this.#panelRecord(arena, panel, keep)]);
    }
    setPanel(node, panel) {
        this.#setWithCallbacks("argand_panel_set", "options", node, (arena, keep) => [this.#panelRecord(arena, panel, keep)]);
    }
    mountGlassPanel(panel, glass, options = {}) {
        return this.#mountWithCallbacks("argand_glass_panel_mount", "options", options, (arena, keep) => [glassPanelPointer(arena, this.#panelRecord(arena, panel, keep), glass)]);
    }
    setGlassPanel(node, panel, glass) {
        this.#setWithCallbacks("argand_glass_panel_set", "options", node, (arena, keep) => [glassPanelPointer(arena, this.#panelRecord(arena, panel, keep), glass)]);
    }
    #panelRecord(arena, panel, keep) {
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
    #mountWithCallbacks(name, slot, options, values) {
        return this.#withCallbacks(slot, (arena, keep) => values(arena, keep), (scope, args) => scope.adopt(this.#mountStockResult(scope, name, options, () => args)));
    }
    #setWithCallbacks(name, slot, node, values) {
        this.#withCallbacks(slot, (arena, keep) => values(arena, keep), (scope, args) => {
            scope.arena.result(name, scope.handle(), scope.node(node), ...args);
            return node;
        });
    }
    mountViewport(viewport, options = {}) {
        return this.#mountStock("argand_viewport_mount", options, arena => [viewportOptions(arena, viewport)]);
    }
    setViewport(node, viewport) {
        this.withNative(scope => scope.arena.result("argand_viewport_set", scope.handle(), scope.node(node), viewportOptions(scope.arena, viewport)));
    }
    viewport(node) {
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
    mountWindowWorkspace(preferred, options = {}) {
        return this.#mountStock("argand_window_workspace_mount", options, arena => {
            const size = arena.value("ArgandCellSize");
            writeNativeSize(arena, size, preferred);
            return [size];
        });
    }
    /** The most windows a workspace holds; zero restores the stock limit of 64. Fewer than it holds is out of range. */
    setWindowWorkspaceMaxWindows(workspace, most) {
        this.withNative(scope => scope.arena.result("argand_window_workspace_set_max_windows", scope.handle(), scope.node(workspace), enumSlot(scope.arena, "uint32_t", most)));
    }
    mountWindow(window, options) {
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
    setWindowPlacement(node, placement) {
        this.withNative(scope => {
            const value = scope.arena.value("ArgandWindowPlacement");
            writeWindowPlacement(scope.arena, value, placement);
            scope.arena.result("argand_window_set", scope.handle(), scope.node(node), value);
        });
    }
    setWindowPanel(node, panel) {
        this.withNative(scope => scope.arena.result("argand_window_set_panel", scope.handle(), scope.node(node), panelOptions(scope.arena, panel)));
    }
    focusWindow(node, target) {
        this.withNative(scope => scope.arena.result("argand_window_focus", scope.handle(), scope.node(node), scope.node(target)));
    }
    animateWindow(node, animation) {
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
    window(node) {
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
    mountNotification(notification, options = {}) {
        return this.#mountStock("argand_notification_mount", options, arena => [notificationOptions(this.runtime, arena, notification)]);
    }
    setNotification(node, notification) {
        this.withNative(scope => {
            const value = notificationOptions(this.runtime, scope.arena, notification);
            scope.arena.result("argand_notification_set", scope.handle(), scope.node(node), value);
        });
    }
    notification(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandNotificationState";
            const out = arena.value(type);
            arena.result("argand_notification_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return { id: unsignedNativeField(arena, out, type, "id"),
                selectedAction: unsignedNativeField(arena, out, type, "selected_action"),
                expiresAt: unsignedNativeField(arena, out, type, "expires_at"),
                status: nativeField(arena, out, type, "status") };
        });
    }
    dismissNotification(node) {
        this.withNative(scope => scope.arena.result("argand_notification_dismiss", scope.handle(), scope.node(node)));
    }
    mountStatusArea(area, options = {}) {
        return this.#mountWithCallbacks("argand_status_area_mount", "options", options, (arena, keep) => [this.#statusAreaRecord(arena, area, keep)]);
    }
    setStatusArea(node, area) {
        this.#setWithCallbacks("argand_status_area_set", "options", node, (arena, keep) => [this.#statusAreaRecord(arena, area, keep)]);
    }
    #statusAreaRecord(arena, area, keep) {
        const slot = statusAreaOptions(arena, area), ink = area.ink;
        if (!ink)
            return slot;
        const host = this.hookHost;
        const callbacks = this.runtime.raw.callbacks({
            ArgandStatusInk: frame => guarded(host, "statusInk", frame, () => {
                const local = frame.arena, tint = local.pointer(frame.argument(4));
                const current = { color: readRGBA(local, tint), alpha: local.float64(tint + local.api.field("ArgandTint", "alpha").offset) };
                const next = ink.call(area, local.unsigned(frame.argument(0), 8), Number(local.unsigned(frame.argument(1), local.api.size("size_t"))), nativeCellPoint(local, frame.argument(2)), local.unsigned(frame.argument(3), 8), current);
                if (!next)
                    return;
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
    postStatus(node, message) {
        return this.withNative(scope => {
            const arena = scope.arena, id = arena.value("uint64_t");
            arena.result("argand_status_post", scope.handle(), scope.node(node), statusMessage(arena, message), pointerSlot(arena, id));
            return arena.unsigned(id, 8);
        });
    }
    statusRecord(node, id) {
        return this.withNative(scope => {
            const arena = scope.arena, type = "ArgandStatusRecord", out = arena.value(type);
            arena.result("argand_status_record", scope.handle(), scope.node(node), timeSlot(arena, id), pointerSlot(arena, out));
            return { id: unsignedNativeField(arena, out, type, "id"),
                state: ["queued", "shown", "expired", "dismissed"][nativeField(arena, out, type, "state")],
                shownAt: unsignedNativeField(arena, out, type, "shown_at"), durationUs: unsignedNativeField(arena, out, type, "duration_us"),
                occurrences: nativeField(arena, out, type, "occurrences"), replacements: nativeField(arena, out, type, "replacements"),
                important: nativeField(arena, out, type, "important") !== 0, acknowledged: nativeField(arena, out, type, "acknowledged") !== 0 };
        });
    }
    acknowledgeStatus(node, id) {
        this.withNative(scope => scope.arena.result("argand_status_acknowledge", scope.handle(), scope.node(node), timeSlot(scope.arena, id)));
    }
    dismissStatus(node, id) {
        this.withNative(scope => scope.arena.result("argand_status_dismiss", scope.handle(), scope.node(node), timeSlot(scope.arena, id)));
    }
    mountCellArt(art, draw = {}, options = {}) {
        return this.#mountStock("argand_cell_art_mount", options, arena => [cellArtOptions(arena, art, draw, code => this.runtime.failure(code))]);
    }
    mountColorPicker(color, picker = {}, options = {}) {
        return this.#mountStock("argand_color_picker_view_mount", options, arena => [colorPickerOptions(arena, picker), paintColorSlot(arena, color)]);
    }
    configureColorPicker(node, picker) {
        this.withNative(scope => scope.arena.result("argand_color_picker_view_configure", scope.handle(), scope.node(node), colorPickerOptions(scope.arena, picker)));
    }
    pickedColor(node) {
        return this.withNative(scope => {
            const out = scope.arena.value("ArgandColor");
            scope.arena.result("argand_color_picker_view_get", scope.handle(), scope.node(node), pointerSlot(scope.arena, out));
            return readPaintColor(scope.arena, out);
        });
    }
    setPickedColor(node, color) {
        this.withNative(scope => scope.arena.result("argand_color_picker_view_set", scope.handle(), scope.node(node), paintColorSlot(scope.arena, color)));
    }
    mountGradientFill(fill, options = {}) {
        return this.#mountStock("argand_gradient_fill_mount", options, arena => [gradientFill(arena, fill)]);
    }
    configureGradientFill(node, fill) {
        this.withNative(scope => scope.arena.result("argand_gradient_fill_set", scope.handle(), scope.node(node), gradientFill(scope.arena, fill)));
    }
    mountGradientText(text, options = {}) {
        return this.#mountStock("argand_gradient_text_mount", options, arena => [gradientTextOptions(arena, text)]);
    }
    configureGradientText(node, text) {
        this.withNative(scope => scope.arena.result("argand_gradient_text_set", scope.handle(), scope.node(node), gradientTextOptions(scope.arena, text)));
    }
    get terminalColors() {
        return this.withNative(scope => treeTerminalColors(scope.arena, scope.handle()));
    }
    set terminalColors(colors) {
        this.withNative(scope => setTreeTerminalColors(scope.arena, scope.handle(), colors));
    }
    mountPicture(view, options = {}) {
        return this.#mountStock("argand_picture_view_mount", options, arena => [pictureView(this.runtime.raw, arena, view, code => this.runtime.failure(code))]);
    }
    configurePicture(node, view) {
        this.withNative(scope => scope.arena.result("argand_picture_view_set", scope.handle(), scope.node(node), pictureView(this.runtime.raw, scope.arena, view, code => this.runtime.failure(code))));
    }
    get cellPixels() {
        return this.withNative(scope => treeCellPixels(scope.arena, scope.handle()));
    }
    set cellPixels(cell) {
        this.withNative(scope => setTreeCellPixels(scope.arena, scope.handle(), cell));
    }
    get glyphStyle() {
        return this.withNative(scope => glyphStyles[Number(scope.arena.unsigned(scope.arena.call("argand_tree_glyph_style", scope.handle()), scope.arena.api.size("ArgandGlyphStyle")))]);
    }
    set glyphStyle(style) {
        const value = glyphStyles.indexOf(style);
        if (value < 0)
            throw this.runtime.failure(1);
        this.withNative(scope => scope.arena.result("argand_tree_set_glyph_style", scope.handle(), enumSlot(scope.arena, "ArgandGlyphStyle", value)));
    }
    #colorMap;
    setColorMap(map) {
        this.withNative(scope => {
            const lent = map && colorMapHandle(map, code => this.runtime.failure(code));
            scope.arena.result("argand_tree_set_color_map", scope.handle(), pointerSlot(scope.arena, lent?.address ?? 0));
            const release = lent?.hold();
            this.#colorMap?.();
            this.#colorMap = release;
        });
    }
    setOwnColors(node, own) {
        this.withNative(scope => scope.arena.result("argand_tree_set_own_colors", scope.handle(), scope.node(node), boolSlot(scope.arena, own)));
    }
    updateCellArt(node, art, draw = {}) {
        this.withNative(scope => scope.arena.result("argand_cell_art_update", scope.handle(), scope.node(node), cellArtOptions(scope.arena, art, draw, code => this.runtime.failure(code))));
    }
    #simulationRecord(arena, view) {
        if (!this.runtime.raw.signature("argand_simulation_view_mount"))
            throw this.runtime.failure(7);
        const type = "ArgandSimulationViewOptions", record = arena.value(type);
        writeRecord(arena, "ArgandSimulationOptions", record + arena.api.field(type, "simulation").offset, view.simulation);
        if (view.preferred)
            writeNativeSize(arena, record + arena.api.field(type, "preferred").offset, view.preferred);
        return pointerSlot(arena, record);
    }
    mountSimulationView(view, options = {}) {
        return this.#mountStock("argand_simulation_view_mount", options, arena => [this.#simulationRecord(arena, view)]);
    }
    setSimulationView(node, view, atUs) {
        this.withNative(scope => {
            const record = this.#simulationRecord(scope.arena, view);
            if (atUs === undefined)
                scope.arena.result("argand_simulation_view_set", scope.handle(), scope.node(node), record);
            else
                scope.arena.result("argand_simulation_view_set_at", scope.handle(), scope.node(node), record, timeSlot(scope.arena, atUs));
        });
    }
    #simulation(node, call) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("pointer");
            arena.result("argand_simulation_view_get", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return call(arena, pointerSlot(arena, arena.pointer(out)));
        });
    }
    simulationClock(node) {
        return this.#simulation(node, (arena, simulation) => {
            const step = arena.value("uint64_t"), at = arena.value("ArgandTimeUs");
            arena.result("argand_simulation_clock", simulation, pointerSlot(arena, step), pointerSlot(arena, at));
            return { step: arena.unsigned(step, 8), atUs: arena.unsigned(at, 8) };
        });
    }
    simulationParticleCount(node) {
        return this.#simulation(node, (arena, simulation) => {
            const count = arena.value("size_t");
            arena.result("argand_simulation_particles", simulation, pointerSlot(arena, 0), sizeSlot(arena, 0), pointerSlot(arena, count));
            return Number(arena.unsigned(count, arena.api.size("size_t")));
        });
    }
    #promptResources(prompt) {
        const resources = [sameRuntimeResource(this.runtime, editorResources.get(prompt.editor))];
        if (prompt.modal)
            resources.push(sameRuntimeResource(this.runtime, modalResources.get(prompt.modal)));
        const keys = prompt.keys;
        if (keys && keys !== "stock" && keys.registers) {
            resources.push(sameRuntimeResource(this.runtime, registerResources.get(keys.registers)));
        }
        return resources;
    }
    #promptRecord(arena, prompt, handles, keep) {
        const type = "ArgandPromptOptions", options = arena.call("argand_prompt_options_default");
        setNativeField(arena, options, type, "editor", handles[0]);
        if (prompt.modal)
            setNativeField(arena, options, type, "modal", handles[1]);
        const keys = prompt.keys;
        if (keys === "stock")
            setNativeField(arena, options, type, "keys", arena.pointer(arena.call("argand_editor_stock_keys")));
        else if (keys)
            setNativeField(arena, options, type, "keys", arena.pointer(editorKeyMap(arena, keys, keys.registers ? handles[handles.length - 1] : 0)));
        writePromptLook(this.hookHost, arena, options, prompt, keep);
        if (prompt.fillPaint || prompt.selectionPaint || prompt.inkPaint || prompt.stars) {
            // The prompt borrows its paints and stars until it is removed or set again.
            const runtime = this.runtime, lasting = runtime.raw.openArena();
            try {
                for (const [key, name] of [["fillPaint", "fill_paint"], ["selectionPaint", "selection_paint"],
                    ["inkPaint", "ink_paint"]]) {
                    const paint = prompt[key];
                    if (paint)
                        setNativeField(arena, options, type, name, paintSourceAddress(runtime, lasting, paint));
                }
                if (prompt.stars) {
                    const stars = lasting.value("ArgandCellStars");
                    writeCellStars(lasting, stars, prompt.stars, code => runtime.failure(code));
                    setNativeField(arena, options, type, "stars", stars);
                }
                keep(new Registration(undefined, undefined, [], lasting));
            }
            catch (cause) {
                lasting.close();
                throw cause;
            }
        }
        return pointerSlot(arena, options);
    }
    /** Mount or set a prompt, retaining its editor resources and callbacks for the node. */
    #withPrompt(prompt, call) {
        return this.withNative(scope => {
            const resources = this.#promptResources(prompt);
            const retained = [], made = [];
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
                    if (key.slot === node.slot && key.generation === node.generation)
                        this.#dropEditorView(key, views);
                }
                this.#editorViews.set(node, retained);
                this.#retainCallbacks(node, "options", made.length ? new Registration(undefined, undefined, made) : undefined);
                done = true;
                return node;
            }
            finally {
                if (!done) {
                    for (const resource of retained)
                        this.#dropEditorResource(resource);
                    for (const registration of made)
                        registration.close();
                }
            }
        });
    }
    mountPrompt(prompt, options = {}) {
        return this.#withPrompt(prompt, (scope, record) => this.#nodeFromNative(scope.arena, this.#mountStockResult(scope, "argand_prompt_mount", options, () => [record])));
    }
    setPrompt(node, prompt) {
        this.#withPrompt(prompt, (scope, record) => {
            scope.arena.result("argand_prompt_set", scope.handle(), scope.node(node), record);
            return node;
        });
    }
    draftPrompt(node, text, caret) {
        this.withNative(scope => scope.arena.result("argand_prompt_draft", scope.handle(), scope.node(node), scope.arena.byteView(text), sizeSlot(scope.arena, caret)));
    }
    promptEffects(node) {
        return this.withNative(scope => {
            const arena = scope.arena, count = arena.value("size_t"), type = "ArgandInputEffect";
            arena.result("argand_prompt_input_effects", scope.handle(), scope.node(node), pointerSlot(arena, 0), sizeSlot(arena, 0), pointerSlot(arena, count));
            const needed = Number(arena.unsigned(count, arena.api.size("size_t")));
            if (!needed)
                return [];
            const size = arena.api.size(type), base = arena.allocate(size * needed);
            arena.result("argand_prompt_input_effects", scope.handle(), scope.node(node), pointerSlot(arena, base), sizeSlot(arena, needed), pointerSlot(arena, count));
            return Array.from({ length: Number(arena.unsigned(count, arena.api.size("size_t"))) }, (_, index) => readInputEffect(arena, base + index * size));
        });
    }
    mountModalStack(options = {}) {
        return this.#mountStock("argand_modal_stack_mount", options, () => []);
    }
    #modalLayer(arena, layer, keep) {
        const type = "ArgandModalLayerOptions", record = arena.value(type);
        if (layer.bounds)
            writeNativeBounds(arena, record + arena.api.field(type, "bounds").offset, layer.bounds);
        setNativeField(arena, record, type, "dismissible", layer.dismissible ? 1 : 0);
        if (layer.backdrop) {
            const shade = cellShade(this.hookHost, layer.backdrop);
            keep(shade.registration);
            setNativeField(arena, record, type, "backdrop", shade.function);
            setNativeField(arena, record, type, "backdrop_context", shade.context);
        }
        return pointerSlot(arena, record);
    }
    pushModal(stack, layer = {}) {
        return this.#withCallbacks("options", (arena, keep) => this.#modalLayer(arena, layer, keep), (scope, record) => {
            const out = scope.arena.value("ArgandNodeId");
            scope.arena.result("argand_modal_push", scope.handle(), scope.node(stack), record, pointerSlot(scope.arena, out));
            return scope.adopt(out);
        });
    }
    setModalLayer(layer, options) {
        this.#setWithCallbacks("argand_modal_layer_set", "options", layer, (arena, keep) => [this.#modalLayer(arena, options, keep)]);
    }
    dismissModal(stack, force = false) {
        return this.withNative(scope => {
            const arena = scope.arena, removed = arena.value("_Bool");
            arena.result("argand_modal_dismiss", scope.handle(), scope.node(stack), boolSlot(arena, force), pointerSlot(arena, removed));
            return arena.unsigned(removed, arena.api.size("_Bool")) !== 0n;
        });
    }
    clearModal(stack) {
        this.withNative(scope => scope.arena.result("argand_modal_clear", scope.handle(), scope.node(stack)));
    }
    setModalMaxLayers(stack, most) {
        this.withNative(scope => scope.arena.result("argand_modal_stack_set_max_layers", scope.handle(), scope.node(stack), enumSlot(scope.arena, "uint32_t", most)));
    }
    modalDepth(stack) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("size_t");
            arena.result("argand_modal_depth", scope.handle(), scope.node(stack), pointerSlot(arena, out));
            return Number(arena.unsigned(out, arena.api.size("size_t")));
        });
    }
    #popover(scope, popover) {
        const arena = scope.arena, type = "ArgandPopoverOptions", record = arena.value(type);
        if (popover.anchor)
            copyNativeValue(arena, "ArgandNodeId", record + arena.api.field(type, "anchor").offset, scope.node(popover.anchor));
        if (popover.at)
            writeNativeBounds(arena, record + arena.api.field(type, "at").offset, popover.at);
        const size = record + arena.api.field(type, "size").offset;
        setNativeField(arena, size, "ArgandCellSize", "columns", toU32(popover.size?.columns ?? 0));
        setNativeField(arena, size, "ArgandCellSize", "rows", toU32(popover.size?.rows ?? 0));
        const side = placeSides.indexOf(popover.side ?? "below"), align = placeAligns.indexOf(popover.align ?? "start");
        setNativeField(arena, record, type, "side", side < 0 ? 0xffffffff : side);
        setNativeField(arena, record, type, "align", align < 0 ? 0xffffffff : align);
        setNativeField(arena, record, type, "stay", popover.stay ? 1 : 0);
        return pointerSlot(arena, record);
    }
    pushPopover(stack, popover = {}) {
        return this.withNative(scope => {
            const out = scope.arena.value("ArgandNodeId");
            scope.arena.result("argand_popover_push", scope.handle(), scope.node(stack), this.#popover(scope, popover), pointerSlot(scope.arena, out));
            return scope.adopt(out);
        });
    }
    setPopover(popover, options) {
        this.withNative(scope => scope.arena.result("argand_popover_set", scope.handle(), scope.node(popover), this.#popover(scope, options)));
    }
    popoverPlaced(popover) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("ArgandPlaced");
            const status = arena.call("argand_popover_placed", scope.handle(), scope.node(popover), pointerSlot(arena, out));
            const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
            if (code === 2)
                return undefined; /* out of range: placed nowhere */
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
    modalTop(stack) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("ArgandNodeId");
            arena.result("argand_modal_top", scope.handle(), scope.node(stack), pointerSlot(arena, out));
            return nativeNode(scope, out);
        });
    }
    mountModelView(view, options = {}) {
        return this.#mountWithCallbacks("argand_model_view_mount", "options", options, (arena, keep) => [this.#modelViewRecord(arena, view, keep)]);
    }
    setModelView(node, view) {
        this.#setWithCallbacks("argand_model_view_set", "options", node, (arena, keep) => [this.#modelViewRecord(arena, view, keep)]);
    }
    mountPins(pins = {}, options = {}) {
        requireSpatial(this.runtime);
        return this.#mountStock("argand_pins_mount", options, arena => [this.#pinsRecord(arena, pins)]);
    }
    setPins(node, pins) {
        requireSpatial(this.runtime);
        this.withNative(scope => scope.arena.result("argand_pins_set", scope.handle(), scope.node(node), this.#pinsRecord(scope.arena, pins)));
    }
    mountPin(pins, pin, options = {}) {
        requireSpatial(this.runtime);
        return this.#mountStock("argand_pin_mount", { ...options, parent: pins }, arena => [this.#pinRecord(arena, pin)]);
    }
    setPin(node, pin) {
        requireSpatial(this.runtime);
        this.withNative(scope => scope.arena.result("argand_pin_set", scope.handle(), scope.node(node), this.#pinRecord(scope.arena, pin)));
    }
    pinReport(node) {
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
    #pinsRecord(arena, pins) {
        const type = "ArgandPinsOptions", record = arena.value(type);
        setNativeField(arena, record, type, "gap", toU32(pins.gap ?? 0));
        setNativeField(arena, record, type, "crowd", pins.crowd ? 1 : 0);
        return pointerSlot(arena, record);
    }
    #pinRecord(arena, pin) {
        const type = "ArgandPin", record = arena.value(type);
        const point = record + arena.api.field(type, "point").offset;
        for (const axis of ["x", "y", "z"])
            arena.setFloat64(point + arena.api.field("ArgandVec3", axis).offset, pin.point?.[axis] ?? 0);
        arena.setUnsigned(record + arena.api.field(type, "node").offset, 8, toU64(pin.node ?? 0n));
        setNativeField(arena, record, type, "rank", toI32(pin.rank ?? 0));
        for (const flag of ["world", "through", "over"])
            setNativeField(arena, record, type, flag, pin[flag] ? 1 : 0);
        const side = placeSides.indexOf(pin.side ?? "below"), align = placeAligns.indexOf(pin.align ?? "start");
        setNativeField(arena, record, type, "side", side < 0 ? 0xffffffff : side);
        setNativeField(arena, record, type, "align", align < 0 ? 0xffffffff : align);
        return pointerSlot(arena, record);
    }
    modelViewHit(node, cell) {
        return this.withNative(scope => {
            requireSpatial(this.runtime);
            const arena = scope.arena, type = "ArgandSpatialCellHit", out = arena.value(type), found = arena.value("_Bool");
            arena.result("argand_model_view_hit", scope.handle(), scope.node(node), cellPointSlot(arena, cell), pointerSlot(arena, found), pointerSlot(arena, out));
            if (arena.unsigned(found, arena.api.size("_Bool")) === 0n)
                return undefined;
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
    #modelViewRecord(arena, view, keep) {
        requireSpatial(this.runtime);
        const runtime = this.runtime, fail = (code) => runtime.failure(code);
        const type = "ArgandModelViewOptions";
        // The node borrows the mesh and every extra array until it is removed or set again.
        const lasting = runtime.raw.openArena();
        let held;
        try {
            held = runtime.spatialMeshes.retainMesh(view.mesh);
            const options = lasting.call("argand_model_view_options", pointerSlot(lasting, held.address));
            const field = (name) => options + arena.api.field(type, name).offset;
            const real = (name, value) => { if (value !== undefined)
                lasting.setFloat64(field(name), value); };
            if (view.preferred)
                writeNativeSize(lasting, field("preferred"), view.preferred);
            if (view.transform)
                copyNativeValue(lasting, "ArgandSpatialTransform", field("transform"), lasting.pointer(transformPointer(lasting, view.transform, fail)));
            for (const [key, name] of [["tint", "tint"], ["background", "background"], ["wire", "wire"]]) {
                const color = view[key];
                if (color)
                    setNativeField(lasting, options, type, name, packedColor(color));
            }
            if (view.draw !== undefined) {
                const draw = ["faces", "wire", "facesAndWire", "points"].indexOf(view.draw);
                if (draw < 0)
                    throw fail(1);
                setNativeField(lasting, options, type, "draw", draw);
            }
            if (view.camera) {
                setNativeField(lasting, options, type, "custom_camera", 1);
                copyNativeValue(lasting, "ArgandSpatialCamera", field("camera"), lasting.pointer(cameraPointer(lasting, view.camera.pose)));
                writeProjection(lasting, field("projection"), view.camera.projection, fail);
            }
            if (view.orthographic !== undefined)
                setNativeField(lasting, options, type, "orthographic", view.orthographic ? 1 : 0);
            real("azimuth", view.azimuth);
            real("elevation", view.elevation);
            real("distance", view.distance);
            real("field_of_view", view.fieldOfView);
            real("turn_per_second", view.turnPerSecond);
            real("point_radius", view.pointRadius);
            if (view.frameUs !== undefined)
                setNativeField(lasting, options, type, "frame_us", toU64(view.frameUs));
            if (view.light)
                writeLight(lasting, field("light"), view.light);
            if (view.sample !== undefined)
                writeSpatialSampleOptions(lasting, field("sample"), view.sample, fail);
            for (const [kind, items] of [["lines", view.lines], ["points", view.points]]) {
                if (!items?.length)
                    continue;
                setNativeField(lasting, options, type, kind, geometryArray(lasting, kind, items, fail));
                setNativeField(lasting, options, type, kind === "lines" ? "line_count" : "point_count", items.length);
            }
            if (view.layers !== undefined)
                setNativeField(lasting, options, type, "layers", toU32(view.layers));
            if (view.mirror) {
                const mirror = field("mirror"), kind = "ArgandModelMirror";
                setRealField(lasting, mirror, kind, "strength", view.mirror.strength);
                if (view.mirror.backdrop)
                    this.#writeNativeNode(lasting, mirror + lasting.api.field(kind, "backdrop").offset, this.#handle, this.#validated(view.mirror.backdrop));
            }
            if (view.composite)
                setNativeField(lasting, options, type, "composite", lasting.pointer(compositePointer(lasting, view.composite)));
            let shade;
            if (view.shade) {
                shade = spatialShade(runtime.raw, view.shade, failure => this.callbackFailure(failure.phase, failure.cause), "ArgandModelViewOptions.shade");
                setNativeField(lasting, options, type, "shade", shade.function("ArgandModelViewOptions.shade"));
                setNativeField(lasting, options, type, "shade_user", shade.context);
            }
            keep(new Registration(shade, undefined, [], lasting, held.release));
            const record = arena.value(type);
            copyNativeValue(arena, type, record, options);
            return pointerSlot(arena, record);
        }
        catch (cause) {
            held?.release();
            lasting.close();
            throw cause;
        }
    }
    #optionCallbacks(keep) {
        return { runtime: this.runtime, host: this.hookHost, keep };
    }
    mountPlot(plot, options = {}) {
        return this.#mountWithCallbacks("argand_plot_mount", "options", options, (arena, keep) => [plotOptions(arena, plot, this.#optionCallbacks(keep))]);
    }
    setPlot(node, plot) {
        this.#setWithCallbacks("argand_plot_set", "options", node, (arena, keep) => [plotOptions(arena, plot, this.#optionCallbacks(keep))]);
    }
    mountDigits(digits, options = {}) {
        return this.#mountWithCallbacks("argand_digits_mount", "options", options, (arena, keep) => [digitsOptions(arena, digits, this.#optionCallbacks(keep))]);
    }
    setDigits(node, digits) {
        this.#setWithCallbacks("argand_digits_set", "options", node, (arena, keep) => [digitsOptions(arena, digits, this.#optionCallbacks(keep))]);
    }
    mountParticleEffect(effect, options = {}) {
        return this.#mountStock("argand_particle_effect_mount", options, arena => [particleEffectOptions(arena, effect)]);
    }
    setParticleEffect(node, effect) {
        this.withNative(scope => scope.arena.result("argand_particle_effect_set", scope.handle(), scope.node(node), particleEffectOptions(scope.arena, effect)));
    }
    mountParticleView(view = {}, options = {}) {
        return this.#mountStock("argand_particle_view_mount", options, arena => [particleViewPointer(arena, view)]);
    }
    setParticleView(node, view) {
        this.withNative(scope => {
            const value = particleViewPointer(scope.arena, view);
            scope.arena.result("argand_particle_view_set", scope.handle(), scope.node(node), value);
        });
    }
    mountGraph(graph, options = {}) {
        return this.#mountStock("argand_graph_view_mount", options, arena => {
            requireGraph(this.runtime);
            return [graphViewOptions(this.runtime, arena, graph)];
        });
    }
    #withHostedComponent(component, mount) {
        const id = this.runtime.retain(component, this, failure => this.#failures.push(failure));
        let committed = false;
        try {
            const status = mount(id);
            committed = status === 0;
            return status;
        }
        finally {
            if (!committed)
                this.runtime.release(id);
        }
    }
    mountComponent(component, options = {}) {
        return this.#mount(options, (tree, slot, generation, out) => {
            const flags = mountFlags(options);
            return this.#withHostedComponent(component, id => this.runtime.native.argand_wasm_tree_mount_component(tree, slot, generation, flags, id, out));
        });
    }
    mountPanelContent(provider, options = {}) {
        return this.#mount(options, (tree, slot, generation, out) => {
            const mount = this.runtime.native.argand_wasm_tree_mount_panel_content;
            if (!mount)
                throw this.runtime.failure(7);
            const { preferred, paint, update, event, dispose } = provider;
            if (typeof paint !== "function" || [update, event, dispose].some(callback => callback !== undefined && typeof callback !== "function"))
                throw this.runtime.failure(1);
            const columns = toU32(preferred.columns), rows = toU32(preferred.rows), flags = mountFlags(options);
            const callbacks = { paint: paint.bind(provider), update: update?.bind(provider),
                event: event?.bind(provider), dispose: dispose?.bind(provider) };
            return this.#withHostedComponent(callbacks, id => mount(tree, slot, generation, flags, id, columns, rows, update ? 1 : 0, event ? 1 : 0, out));
        });
    }
    setLabel(node, value, style = defaultStyle, link = "", letters = 0, keys = false) {
        if (link.length || letters || keys) {
            this.withNative(scope => scope.arena.result("argand_label_set", scope.handle(), scope.node(node), labelOptions(scope.arena, value, style, link, letters, keys)));
            return;
        }
        this.#withTree(tree => this.runtime.withBytes(value, (address, count) => {
            const id = this.#validated(node);
            this.runtime.check(this.runtime.native.argand_wasm_tree_set_label(tree, id.slot, id.generation, address, count, packedColor(style.foreground), packedColor(style.background)));
        }));
    }
    setGraph(node, graph) {
        this.withNative(scope => {
            requireGraph(this.runtime);
            const id = scope.node(node);
            const options = graphViewOptions(this.runtime, scope.arena, graph);
            scope.arena.result("argand_graph_view_set", scope.handle(), id, options);
        });
    }
    graphHitAt(node, at) {
        return this.withNative(scope => {
            requireGraph(this.runtime);
            const arena = scope.arena, out = arena.value("ArgandGraphHit");
            arena.result("argand_graph_view_hit", scope.handle(), scope.node(node), cellPointSlot(arena, at), pointerSlot(arena, out));
            return graphHit(arena, out);
        });
    }
    graphSelection(node) {
        return this.withNative(scope => {
            requireGraph(this.runtime);
            const arena = scope.arena, out = arena.value("ArgandGraphHit");
            arena.result("argand_graph_view_selection", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return graphHit(arena, out);
        });
    }
    selectGraph(node, selection) {
        this.withNative(scope => {
            requireGraph(this.runtime);
            const arena = scope.arena, type = "ArgandGraphHit", value = arena.value(type);
            const kind = graphHitKinds.indexOf(selection.kind);
            if (kind < 0)
                throw this.runtime.failure(1);
            setNativeField(arena, value, type, "kind", kind);
            setNativeField(arena, value, type, "id", toU64(selection.id));
            arena.result("argand_graph_view_select", scope.handle(), scope.node(node), value);
        });
    }
    withNative(call) {
        return this.#withNative(call, true);
    }
    #withNative(call, reconcile = false) {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => {
            const api = arena.api;
            const treeField = api.field("ArgandNodeId", "tree");
            const handle = () => {
                const address = arena.value("pointer");
                arena.setPointer(address, tree);
                return address;
            };
            const node = (value) => {
                const address = arena.value("ArgandNodeId");
                if (value !== undefined)
                    this.#writeNativeNode(arena, address, tree, this.#validated(value));
                return address;
            };
            const adopt = (address) => {
                if (!arena.owns(address, api.size("ArgandNodeId")))
                    throw this.runtime.failure(2);
                if (arena.pointer(address + treeField.offset) !== tree)
                    throw this.runtime.failure(1);
                const geometry = arena.value("ArgandNodeGeometry");
                const out = arena.value("pointer");
                arena.setPointer(out, geometry);
                arena.result("argand_tree_geometry", handle(), address, out);
                return this.#nodeFromNative(arena, address);
            };
            let value;
            try {
                value = call({ arena, handle, node, adopt });
            }
            catch (cause) {
                const failures = this.#failures;
                this.#failures = [];
                if (failures.length) {
                    if (cause instanceof NativeError)
                        throw new CallError(cause, failures);
                    throw new AggregateError([cause, new CallError(null, failures)]);
                }
                throw cause;
            }
            this.#finish(0);
            return value;
        }), reconcile);
    }
    remove(node) {
        this.#withTree(tree => {
            const id = this.#validated(node);
            this.#finish(this.runtime.native.argand_wasm_tree_remove(tree, id.slot, id.generation));
        }, true);
    }
    move(node, newParent) {
        this.withNative(scope => scope.arena.result("argand_tree_move", scope.handle(), scope.node(node), scope.node(newParent)));
    }
    invalidate(node, reason) {
        this.withNative(scope => {
            const type = "ArgandInvalidation";
            const value = scope.arena.value(type);
            scope.arena.setUnsigned(value, scope.arena.api.size(type), BigInt(toU32(invalidationCode[reason])));
            scope.arena.result("argand_tree_invalidate", scope.handle(), scope.node(node), value);
        });
    }
    damage() {
        return this.withNative(scope => {
            const arena = scope.arena, type = "ArgandDamageView", out = arena.value(type);
            arena.result("argand_tree_damage", scope.handle(), pointerSlot(arena, out));
            const generation = arena.unsigned(out + arena.api.field(type, "generation").offset, 8);
            const reason = damageReasons[nativeField(arena, out, type, "reason")];
            const count = nativeField(arena, out, type, "count");
            const first = arena.pointer(out + arena.api.field(type, "rects").offset), step = arena.api.size("ArgandCellRect");
            const rects = [];
            for (let i = 0; first && i < count; ++i)
                rects.push(nativeBounds(arena, first + i * step));
            if (reason === undefined)
                throw this.runtime.failure(1);
            return { generation, reason, rects };
        });
    }
    geometry(node) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandNodeGeometry";
            const out = arena.value(type);
            arena.result("argand_tree_geometry", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return nativeGeometry(scope, out);
        });
    }
    hit(point) {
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
    property(node, id) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("ArgandValue");
            arena.result("argand_tree_property_get", scope.handle(), propertyReference(scope, node, id), pointerSlot(arena, out));
            return propertyOutput(this.runtime, arena, out);
        });
    }
    setProperty(node, id, value) {
        this.withNative(scope => scope.arena.result("argand_tree_property_set", scope.handle(), propertyReference(scope, node, id), propertyInput(scope.arena, value)));
    }
    defineProperties(node, descriptors) {
        this.#withNative(scope => {
            const arena = scope.arena;
            const entries = Array.from(descriptors);
            const type = "ArgandPropertyInfo";
            const size = arena.api.size(type);
            const declarations = valueArray(arena, type, entries.length);
            const callbacks = new Map();
            for (const [i, entry] of entries.entries()) {
                const address = declarations + i * size;
                const id = toU32(entry.id);
                const { kind, read, prepare, finish } = entry;
                if (typeof read !== "function" || (prepare !== undefined && typeof prepare !== "function") ||
                    (finish !== undefined && typeof finish !== "function") || (prepare && !finish))
                    throw this.runtime.failure(1);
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
            }
            catch (cause) {
                handler.close();
                throw cause;
            }
        });
    }
    properties(node) {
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
                    kind: propertyKindNames.get(nativeField(arena, out, type, "kind")),
                    writable: nativeField(arena, out, type, "writable") !== 0,
                    invalidation: propertyInvalidations.get(nativeField(arena, out, type, "invalidation")),
                };
            });
        });
    }
    applyProperties(assignments) {
        this.withNative(scope => {
            const arena = scope.arena;
            const entries = Array.from(assignments);
            arena.result("argand_tree_properties_apply", scope.handle(), pointerSlot(arena, assignmentArray(scope, entries)), sizeSlot(arena, entries.length));
        });
    }
    captureState(properties) {
        let snapshot;
        try {
            return this.#withNative(scope => {
                const arena = scope.arena;
                const entries = Array.from(properties);
                const refs = propertyRefArray(scope, entries);
                const out = arena.value("pointer");
                arena.result("argand_tree_state_capture", scope.handle(), pointerSlot(arena, refs), sizeSlot(arena, entries.length), pointerSlot(arena, 0), pointerSlot(arena, out));
                return snapshot = new OwnedStateSnapshot(this.runtime, arena.pointer(out));
            });
        }
        catch (cause) {
            snapshot?.close();
            throw cause;
        }
    }
    restoreState(properties, snapshot) {
        this.#withNative(scope => {
            const arena = scope.arena;
            const entries = Array.from(properties);
            const refs = propertyRefArray(scope, entries);
            OwnedStateSnapshot.use(this.runtime, snapshot, handle => arena.result("argand_tree_state_restore", scope.handle(), pointerSlot(arena, refs), sizeSlot(arena, entries.length), pointerSlot(arena, handle)));
        });
    }
    applyStyles(sheets, mounts, targets) {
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
            withStyleSheets(this.runtime, arena, nativeSheets, sheets, () => arena.result("argand_tree_apply_styles", scope.handle(), nativeSheets, pointerSlot(arena, nativeMounts), sizeSlot(arena, annotations.length), pointerSlot(arena, nativeTargets), sizeSlot(arena, properties.length)));
        });
    }
    createBindingGraph(values, targets) {
        const callbacks = [];
        let application;
        let handle;
        try {
            handle = this.withNative(scope => {
                const arena = scope.arena;
                const sources = Array.from(values);
                const destinations = Array.from(targets);
                const nativeValues = bindingValueArray(scope, sources, compute => {
                    const handler = bindingEvaluator(this.runtime, compute, () => {
                        if (!application)
                            throw this.runtime.failure(6);
                        return application;
                    });
                    callbacks.push(handler);
                    return handler;
                });
                const out = arena.value("pointer");
                arena.result("argand_binding_graph_create", scope.handle(), pointerSlot(arena, nativeValues), sizeSlot(arena, sources.length), pointerSlot(arena, bindingTargetArray(scope, destinations)), sizeSlot(arena, destinations.length), pointerSlot(arena, out));
                return arena.pointer(out);
            });
        }
        catch (cause) {
            for (const handler of callbacks)
                handler.close();
            throw cause;
        }
        return {
            apply: inputs => this.withNative(scope => {
                if (!handle)
                    throw this.runtime.failure(5);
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
                    arena.result("argand_binding_graph_apply", pointerSlot(arena, handle), pointerSlot(arena, data), sizeSlot(arena, provided.length));
                }
                finally {
                    application = undefined;
                    for (const handler of callbacks) {
                        for (const cause of handler.takeErrors())
                            this.#failures.push({ phase: "bindingCompute", cause });
                    }
                }
            }),
            close: () => {
                if (this.#busy)
                    throw this.runtime.failure(6);
                if (!handle)
                    return;
                this.runtime.raw.withArena(arena => {
                    arena.result("argand_binding_graph_destroy", pointerSlot(arena, handle));
                    handle = 0;
                    for (const handler of callbacks)
                        handler.close();
                    callbacks.length = 0;
                });
            },
        };
    }
    configureSchedule(limits) {
        this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandScheduleLimits";
            const native = arena.value(type);
            setNativeField(arena, native, type, "batches", toU32(limits.batches));
            setNativeField(arena, native, type, "subscriptions", toU32(limits.subscriptions));
            arena.result("argand_tree_schedule_configure", scope.handle(), native);
        });
    }
    scheduleBatch(owner, deadline, assignments) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const out = arena.value("ArgandScheduleId");
            const entries = Array.from(assignments);
            arena.result("argand_tree_schedule_batch", scope.handle(), scope.node(owner), timeSlot(arena, deadline), pointerSlot(arena, assignmentArray(scope, entries)), sizeSlot(arena, entries.length), pointerSlot(arena, out));
            return arena.unsigned(out, arena.api.size("ArgandScheduleId"));
        });
    }
    cancelSchedule(id) {
        this.#withTree(tree => this.runtime.raw.withArena(arena => {
            const status = arena.call("argand_tree_schedule_cancel", pointerSlot(arena, tree), timeSlot(arena, id));
            const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
            if (code === 0 || code === 5)
                this.#dropReceiver(id);
            this.runtime.check(code);
        }));
    }
    get nextScheduled() {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandDeadline";
            const out = arena.call("argand_tree_schedule_next", scope.handle());
            const { offset, size } = arena.api.field(type, "at");
            return nativeField(arena, out, type, "scheduled") ? arena.unsigned(out + offset, size) : undefined;
        });
    }
    runSchedule(now, budget) {
        return this.withNative(scope => {
            const arena = scope.arena;
            const type = "ArgandScheduleRun";
            const out = arena.value(type);
            const status = arena.call("argand_tree_schedule_run", scope.handle(), timeSlot(arena, now), sizeSlot(arena, budget), pointerSlot(arena, out));
            const { offset, size } = arena.api.field(type, "failed");
            const report = { attempted: nativeField(arena, out, type, "attempted"), failed: arena.unsigned(out + offset, size) };
            const code = Number(arena.unsigned(status, arena.api.size("ArgandResult"))) | 0;
            if (code && report.failed)
                throw new ScheduleError(this.runtime.failure(code), report);
            this.runtime.check(code);
            return report;
        });
    }
    #intentSource(arena, address) {
        return nativeField(arena, address, "ArgandNodeId", "tree") ? this.#nodeFromNative(arena, address) : undefined;
    }
    subscribeIntent(owner, kind, receive) {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => {
            if (typeof receive !== "function")
                throw this.runtime.failure(1);
            const node = this.eventNode(arena, owner);
            const nativeKind = enumSlot(arena, "uint32_t", kind);
            const out = arena.value("ArgandScheduleId");
            const handler = this.runtime.raw.callbacks({
                ArgandIntentReceiver: frame => {
                    try {
                        const callbackArena = frame.arena;
                        const callbackOwner = this.#nodeFromNative(callbackArena, frame.argument(0));
                        const intent = readEventIntent(this.runtime, callbackArena, callbackArena.pointer(frame.argument(1)), address => this.#intentSource(callbackArena, address));
                        this.runtime.withoutComponentContext(() => synchronousCompositionValue(receive(callbackOwner, intent), "Intent receiver must return synchronously"));
                    }
                    catch (cause) {
                        this.callbackFailure("intentReceive", cause);
                    }
                    return undefined;
                },
            });
            try {
                arena.result("argand_tree_schedule_subscribe", pointerSlot(arena, tree), node, nativeKind, pointerSlot(arena, handler.function("ArgandIntentReceiver")), pointerSlot(arena, handler.context), pointerSlot(arena, out));
                const id = arena.unsigned(out, arena.api.size("ArgandScheduleId"));
                this.#receivers.set(id, { owner, handler });
                return id;
            }
            catch (cause) {
                handler.close();
                throw cause;
            }
        }));
    }
    deliverIntents(budget) {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => {
            const out = sizeSlot(arena, 0);
            arena.result("argand_tree_schedule_deliver", pointerSlot(arena, tree), sizeSlot(arena, budget), pointerSlot(arena, out));
            const delivered = Number(arena.unsigned(out, arena.api.size("size_t")));
            const failures = this.#failures;
            this.#failures = [];
            if (failures.length)
                throw new IntentDeliveryError(delivered, failures);
            return delivered;
        }));
    }
    focusAdvance(reverse = false) {
        this.withNative(scope => {
            const arena = scope.arena;
            const value = arena.value("_Bool");
            arena.setUnsigned(value, 1, reverse ? 1n : 0n);
            arena.result("argand_tree_focus_advance", scope.handle(), value);
        });
    }
    tick(now, motion = "full") {
        this.#withTree(tree => this.#finish(this.runtime.native.argand_wasm_tree_tick(tree, toU64(now), toU32(motionCode[motion]))));
    }
    get time() {
        return this.#withTree(tree => BigInt.asUintN(64, this.runtime.native.argand_wasm_tree_time(tree)));
    }
    get nextUpdate() {
        return this.#withTree(tree => this.runtime.withBuffer(4, out => {
            const next = this.runtime.native.argand_wasm_tree_next_update(tree, out);
            return this.runtime.view().getUint32(out, true) ? BigInt.asUintN(64, next) : undefined;
        }));
    }
    setFocus(node) {
        this.#withTree(tree => {
            const id = node ? this.#validated(node) : { slot: 0, generation: 0 };
            this.#finish(this.runtime.native.argand_wasm_tree_set_focus(tree, id.slot, id.generation));
        });
    }
    get focus() {
        return this.#withTree(tree => this.runtime.withBuffer(8, out => {
            this.runtime.native.argand_wasm_tree_focus(tree, out);
            return this.#node(this.runtime.view(), out);
        }));
    }
    read(options = {}) {
        return this.withNative(scope => readTree(scope.arena, scope.handle(), options, address => this.#nodeFromNative(scope.arena, address)));
    }
    setName(node, name) {
        this.withNative(scope => scope.arena.result("argand_tree_set_name", scope.handle(), scope.node(node), scope.arena.byteView(name)));
    }
    name(node) {
        return this.withNative(scope => {
            const arena = scope.arena, out = arena.value("ArgandByteView");
            arena.result("argand_tree_name", scope.handle(), scope.node(node), pointerSlot(arena, out));
            return readText(arena, out);
        });
    }
    get keysDown() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readKeysDown(arena, arena.call("argand_tree_keys_down", pointerSlot(arena, tree)))));
    }
    get keyReleases() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readTruth(arena, arena.call("argand_tree_key_releases", pointerSlot(arena, tree)))));
    }
    set keyReleases(come) {
        this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena => {
            return Number(arena.unsigned(arena.call("argand_tree_set_key_releases", pointerSlot(arena, tree), boolSlot(arena, come)), 4));
        })));
    }
    get keyHold() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readKeyHold(arena, arena.call("argand_tree_key_hold", pointerSlot(arena, tree)))));
    }
    set keyHold(hold) {
        this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena => Number(arena.unsigned(arena.call("argand_tree_set_key_hold", pointerSlot(arena, tree), keyHoldValue(arena, hold)), 4)))));
    }
    get fingerWheel() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readFingerWheel(arena, arena.call("argand_tree_finger_wheel", pointerSlot(arena, tree)))));
    }
    set fingerWheel(wheel) {
        this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena => Number(arena.unsigned(arena.call("argand_tree_set_finger_wheel", pointerSlot(arena, tree), fingerWheelValue(arena, wheel)), 4)))));
    }
    letGoKeys(now) {
        this.#withTree(tree => this.#finish(this.runtime.raw.withArena(arena => Number(arena.unsigned(arena.call("argand_tree_let_go_keys", pointerSlot(arena, tree), timeSlot(arena, now)), 4)))));
    }
    get copied() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readText(arena, arena.call("argand_tree_copied", pointerSlot(arena, tree)))));
    }
    copy(value) {
        this.#withTree(tree => this.runtime.raw.withArena(arena => arena.result("argand_tree_copy", pointerSlot(arena, tree), arena.byteView(value))));
    }
    takesText() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => readTruth(arena, arena.call("argand_tree_takes_text", pointerSlot(arena, tree)))));
    }
    setTab(node, use) {
        this.withNative(({ arena, handle, node: slot }) => arena.result("argand_tree_set_tab", handle(), slot(node), tabSlot(arena, use)));
    }
    tab(node) {
        return this.withNative(({ arena, handle, node: slot }) => {
            const use = arena.call("argand_tree_tab", handle(), slot(node));
            return Number(arena.unsigned(use, arena.api.size("ArgandTabUse")));
        });
    }
    setFocusReveal(node, reveal) {
        this.#withCallbacks("focusReveal", (arena, keep) => {
            const fn = arena.value("pointer"), user = arena.value("pointer");
            if (reveal) {
                const made = focusRevealer(this.hookHost, reveal), callbacks = made.callbacks;
                keep(made);
                arena.setPointer(fn, callbacks.function("ArgandFocusRevealer"));
                arena.setPointer(user, callbacks.context);
            }
            return [fn, user];
        }, (scope, [fn, user]) => {
            scope.arena.result("argand_tree_set_focus_reveal", scope.handle(), scope.node(node), fn, user);
            return node;
        });
    }
    setFocusOptions(options) {
        this.withNative(scope => setFocusOptions(scope, options));
    }
    focusOptions() {
        return this.withNative(focusOptions);
    }
    focusStop() {
        return this.withNative(focusedStop);
    }
    stopAt(at) {
        return this.withNative(scope => stopAt(scope, at));
    }
    takePressedKey() {
        return this.withNative(({ arena, handle }) => takePressedKey(arena, handle()));
    }
    setFingerSize(cells) {
        this.withNative(({ arena, handle }) => setFingerSize(arena, handle(), cells));
    }
    fingerSize() {
        return this.withNative(({ arena, handle }) => nativeSize(arena, arena.call("argand_tree_finger_size", handle())));
    }
    focusByKey() {
        return this.withNative(({ arena, handle }) => readTruth(arena, arena.call("argand_tree_focus_by_key", handle())));
    }
    tabLeaves(reverse = false) {
        return this.withNative(({ arena, handle }) => readTruth(arena, arena.call("argand_tree_tab_leaves", handle(), boolSlot(arena, reverse))));
    }
    focusOutside() {
        this.withNative(({ arena, handle }) => arena.result("argand_tree_focus_outside", handle()));
    }
    capture(pointer) {
        return this.#withTree(tree => this.runtime.withBuffer(8, out => {
            this.runtime.native.argand_wasm_tree_capture(tree, toU64(pointer), out);
            return this.#node(this.runtime.view(), out);
        }));
    }
    dispatch(now, input, policy = {}) {
        return this.#withTree(tree => this.runtime.withBuffer(inputBytes, value => {
            const text = storeInput(this.runtime, value, now, input);
            const chords = (policy.reserved ?? []).map(chord => [toU32(chord.code), toU32(chord.modifiers ?? 0)]);
            return this.runtime.withBytes(text, (bytes, count) => this.runtime.withBuffer(8 * chords.length, reserved => {
                const entries = this.runtime.view();
                chords.forEach(([key, modifiers], index) => {
                    entries.setUint32(reserved + index * 8, key, true);
                    entries.setUint32(reserved + index * 8 + 4, modifiers, true);
                });
                return this.runtime.withBuffer(28, out => {
                    const status = this.runtime.native.argand_wasm_tree_dispatch(tree, value, bytes, count, reserved, chords.length, Number(Boolean(policy.traverseFocus)), Number(Boolean(policy.clipboard)), out);
                    const data = this.runtime.view();
                    const delivery = {
                        admitted: data.getUint32(out, true) !== 0,
                        target: this.#node(data, out + 4),
                        reserved: data.getUint32(out + 12, true) !== 0,
                        consumed: data.getUint32(out + 16, true) !== 0,
                        textDelivered: data.getUint32(out + 20, true) !== 0,
                        copied: data.getUint32(out + 24, true) !== 0,
                    };
                    try {
                        this.#finish(status);
                    }
                    catch (cause) {
                        throw new DispatchError(cause, delivery);
                    }
                    return delivery;
                });
            }));
        }));
    }
    peekIntent() {
        return this.#withTree(tree => this.runtime.withBuffer(20, out => {
            if (!this.runtime.native.argand_wasm_tree_intent(tree, out))
                return undefined;
            const data = this.runtime.view();
            const source = this.#node(data, out);
            const kind = data.getUint32(out + 8, true);
            const bytes = new Uint8Array(data.buffer, data.getUint32(out + 12, true), data.getUint32(out + 16, true));
            return { source, kind, payload: bytes.slice() };
        }));
    }
    peekEventIntent() {
        return this.#withTree(tree => this.runtime.raw.withArena(arena => {
            const out = arena.value("ArgandEventIntentView");
            const present = arena.call("argand_tree_peek_event_intent", pointerSlot(arena, tree), pointerSlot(arena, out));
            if (!arena.unsigned(present, arena.api.size("_Bool")))
                return undefined;
            return readEventIntent(this.runtime, arena, out, address => this.#intentSource(arena, address));
        }));
    }
    popIntent() {
        this.#withTree(tree => this.runtime.native.argand_wasm_tree_pop_intent(tree));
    }
    publish(size) {
        this.#withTree(tree => {
            const status = this.runtime.native.argand_wasm_tree_publish(tree, toU32(size.columns), toU32(size.rows));
            if (status === 0)
                this.#publication = {};
            this.#finish(status);
        });
    }
    get frame() {
        return this.#withTree(tree => {
            if (this.runtime.native.argand_wasm_tree_has_frame(tree) === 0)
                return undefined;
            const publication = this.#publication;
            const frame = new PublishedFrame(this.runtime, call => this.#withTree(tree => {
                if (this.#publication !== publication)
                    throw this.runtime.failure(5);
                return call(tree);
            }));
            frameSources.set(frame, { owner: this, runtime: this.runtime, publication,
                claim: destination => this.#claimFrame(publication, destination) });
            return frame;
        });
    }
    close() {
        if (this.#handle !== 0) {
            this.#withTree(tree => {
                this.runtime.native.argand_wasm_tree_destroy(tree);
                this.#handle = 0;
                for (const [node, resources] of this.#editorViews)
                    this.#dropEditorView(node, resources);
                for (const id of this.#receivers.keys())
                    this.#dropReceiver(id);
                for (const entry of this.#nodeCallbacks.values()) {
                    for (const registration of entry.slots.values())
                        registration.close();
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
export function writeTerminalRows(frame, write) {
    const size = frame.size;
    for (let y = 0; y < size.rows; y++) {
        const row = [];
        for (let x = 0; x < size.columns;) {
            const cell = frame.cell({ x, y });
            row.push(cell.columns ? cell.glyph : " ");
            x += Math.max(1, cell.columns);
        }
        write(row.join(""), y);
    }
}
function hostCallbacks(getRuntime) {
    return {
        measure(id, context, minColumns, maxColumns, columnsBounded, minRows, maxRows, rowsBounded, out) {
            const runtime = getRuntime();
            return runtime.invoke(id, "measure", (component, borrow) => {
                const measure = {
                    get childCount() {
                        borrow();
                        return runtime.native.argand_wasm_measure_count(context) >>> 0;
                    },
                    child(index, limits) {
                        borrow();
                        return runtime.sizeCall(result => runtime.native.argand_wasm_measure_child(context, toU32(index), toU32(limits.columns.min), toU32(limits.columns.max ?? 0), Number(limits.columns.max !== undefined), toU32(limits.rows.min), toU32(limits.rows.max ?? 0), Number(limits.rows.max !== undefined), result));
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
        layout(id, context, columns, rows) {
            const runtime = getRuntime();
            return runtime.invoke(id, "layout", (component, borrow) => {
                const layout = {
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
                        runtime.check(runtime.native.argand_wasm_layout_place(context, toU32(index), toI32(bounds.origin.x), toI32(bounds.origin.y), toU32(bounds.size.columns), toU32(bounds.size.rows), toI32(depth)));
                    },
                };
                component.layout?.(layout, { columns: columns >>> 0, rows: rows >>> 0 });
            });
        },
        update(id, now, elapsed, motion, keys, out) {
            const runtime = getRuntime();
            return runtime.invoke(id, "update", component => {
                const reply = component.update?.({ now: BigInt.asUintN(64, now), elapsed: BigInt.asUintN(64, elapsed),
                    motion: motion === 0 ? "full" : "reduced",
                    keys: keys ? runtime.raw.withArena(arena => readKeysDown(arena, keys)) : noKeysDown });
                const next = reply?.next;
                runtime.native.argand_wasm_update_reply(out, toU32(invalidationCode[reply?.invalidate ?? "none"]), Number(next !== undefined), toU64(next ?? 0n));
            });
        },
        paint(id, context, columns, rows) {
            const runtime = getRuntime();
            return runtime.invoke(id, "paint", (component, borrow, owner) => {
                const paint = paintView(runtime, owner, context, borrow);
                component.paint?.(paint, { columns: columns >>> 0, rows: rows >>> 0 });
            });
        },
        event(id, context, input, reply, kind, at) {
            const runtime = getRuntime();
            let staged = 0;
            let stagedCause;
            const status = runtime.invoke(id, "event", (component, borrow, owner) => {
                let preparing = false;
                const writable = () => {
                    borrow();
                    if (preparing)
                        throw runtime.failure(6);
                };
                const stage = (call) => {
                    writable();
                    if (staged)
                        throw stagedCause;
                    preparing = true;
                    try {
                        return call();
                    }
                    catch (cause) {
                        if (cause instanceof NativeError) {
                            staged = cause.code;
                        }
                        else if (cause instanceof RangeError || cause instanceof TypeError) {
                            staged = 1;
                        }
                        else {
                            staged = 9;
                            owner.callbackFailure("event", cause);
                        }
                        stagedCause = cause;
                        throw cause;
                    }
                    finally {
                        preparing = false;
                    }
                };
                const phase = () => runtime.raw.withArena(arena => {
                    const result = arena.call("argand_event_phase", pointerSlot(arena, context));
                    return Number(arena.unsigned(result, arena.api.size("ArgandEventPhase")));
                });
                const observedInput = () => runtime.raw.withArena(arena => readObservedInput(runtime, arena, input));
                const localPosition = () => runtime.withBuffer(8, out => {
                    if (!runtime.native.argand_wasm_event_local(context, out))
                        return undefined;
                    const data = runtime.view();
                    return { x: data.getInt32(out, true), y: data.getInt32(out + 4, true) };
                });
                const clock = BigInt.asUintN(64, at);
                const ruleScope = {
                    context,
                    observe: () => ({ input: observedInput(), at: clock, phase: phase(), localPosition: localPosition() }),
                    node: (arena, node) => owner.eventNode(arena, node),
                    fail: (phase, cause) => owner.callbackFailure(phase, cause),
                };
                const event = {
                    kind, at: clock,
                    get input() { borrow(); return observedInput(); },
                    get phase() { borrow(); return phase(); },
                    get key() {
                        borrow();
                        return kind === EventKind.key ? observedInput().key : undefined;
                    },
                    get keysDown() {
                        borrow();
                        return runtime.raw.withArena(arena => readKeysDown(arena, arena.call("argand_event_keys_down", pointerSlot(arena, context))));
                    },
                    get text() {
                        borrow();
                        if (kind !== EventKind.text && kind !== EventKind.paste)
                            return undefined;
                        return observedInput().text;
                    },
                    get localPosition() { borrow(); return localPosition(); },
                    emit(kind, value) {
                        stage(() => runtime.withBytes(value, (bytes, count) => runtime.check(runtime.native.argand_wasm_event_emit(context, toU32(kind), bytes, count))));
                    },
                    emitFields(kind, fields) {
                        stage(() => runtime.raw.withArena(arena => {
                            const entries = Array.from(fields);
                            const nativeKind = enumSlot(arena, "uint32_t", kind);
                            const nativeFields = intentFieldArray(arena, entries);
                            arena.result("argand_event_emit_fields", pointerSlot(arena, context), nativeKind, pointerSlot(arena, nativeFields), sizeSlot(arena, entries.length));
                        }));
                    },
                    copy(value) {
                        stage(() => runtime.raw.withArena(arena => arena.result("argand_event_copy", pointerSlot(arena, context), arena.byteView(value))));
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
                }
                catch (cause) {
                    if (!staged || !Object.is(cause, stagedCause))
                        throw cause;
                }
            });
            return status || staged;
        },
        dispose(id) {
            const runtime = getRuntime();
            try {
                runtime.invoke(id, "dispose", component => component.dispose?.());
            }
            finally {
                runtime.release(id);
            }
        },
    };
}
/** The drawing surface of one live paint context, owned by the mounted node. */
function paintView(runtime, owner, context, borrow, host = owner?.hookHost) {
    let preparing = false;
    const writable = () => {
        borrow();
        if (preparing)
            throw runtime.failure(6);
    };
    const paint = {
        get clip() {
            writable();
            return runtime.raw.withArena(arena => nativeBounds(arena, arena.call("argand_paint_clip", pointerSlot(arena, context))));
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
            const failure = (code) => runtime.failure(code);
            runtime.raw.withArena(arena => arena.result("argand_paint_picture", pointerSlot(arena, context), boundsSlot(arena, bounds), pointerSlot(arena, pictureHandle(runtime.raw, picture, failure)), picturePaint(arena, paint, failure)));
        },
        eraseGlyph(at) {
            writable();
            runtime.raw.withArena(arena => arena.result("argand_paint_erase_glyph", pointerSlot(arena, context), cellPointSlot(arena, at)));
        },
        glyph(at, value, columns, style) {
            writable();
            runtime.withBytes(value, (address, count) => {
                runtime.check(runtime.native.argand_wasm_paint_glyph(context, toI32(at.x), toI32(at.y), address, count, toU32(columns), packedColor(style.foreground), packedColor(style.background)));
            });
        },
        fill(bounds, fill) {
            writable();
            runtime.check(runtime.native.argand_wasm_paint_fill(context, toI32(bounds.origin.x), toI32(bounds.origin.y), toU32(bounds.size.columns), toU32(bounds.size.rows), packedColor(fill)));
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
                    OwnedTextLayout.use(runtime, layout, handle => arena.result("argand_paint_styled_text", pointerSlot(arena, context), position, pointerSlot(arena, handle), settings, styles));
                });
            }
            finally {
                preparing = false;
            }
        },
        paintStyledText(at, layout, options, styles) {
            writable();
            preparing = true;
            try {
                runtime.raw.withArena(arena => drawStyledText(runtime, arena, "argand_paint_styled_text", pointerSlot(arena, context), at, layout, options, styles, borrow));
            }
            finally {
                preparing = false;
            }
        },
        paintTextEffect(at, layout, options, effect) {
            writable();
            preparing = true;
            try {
                runtime.raw.withArena(arena => drawTextEffect(runtime, arena, "argand_paint_text_effect", pointerSlot(arena, context), at, layout, options, effect, borrow));
            }
            finally {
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
            }
            finally {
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
            }
            finally {
                preparing = false;
            }
        },
        drawParticles(emitter, now, options = {}, motion = "full") {
            writable();
            const source = particleEmitterSources.get(emitter);
            if (source?.runtime !== runtime)
                throw runtime.failure(1);
            preparing = true;
            try {
                source.use((arena, native) => {
                    const style = particlePaint(arena, options);
                    const at = timeSlot(arena, now);
                    const policy = enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion));
                    borrow();
                    arena.result("argand_particle_emitter_draw", native, pointerSlot(arena, context), at, policy, pointerSlot(arena, style));
                });
            }
            finally {
                preparing = false;
            }
        },
        projectPanels(layers) {
            writable();
            preparing = true;
            try {
                if (!owner)
                    throw runtime.failure(7);
                projectPanelLayers(runtime, owner, context, layers);
            }
            finally {
                preparing = false;
            }
        },
        shade(bounds, shade) {
            writable();
            preparing = true;
            if (!host)
                throw runtime.failure(7);
            const made = cellShade(host, shade);
            try {
                runtime.raw.withArena(arena => {
                    const rect = arena.value("ArgandCellRect");
                    writeNativeBounds(arena, rect, bounds);
                    borrow();
                    arena.result("argand_paint_shade", pointerSlot(arena, context), rect, pointerSlot(arena, made.function), pointerSlot(arena, made.context));
                });
            }
            finally {
                made.registration.close();
                preparing = false;
            }
        },
        get now() {
            writable();
            return runtime.raw.withArena(arena => arena.unsigned(arena.call("argand_paint_time", pointerSlot(arena, context)), 8));
        },
        get motion() {
            writable();
            return runtime.raw.withArena(arena => Number(arena.unsigned(arena.call("argand_paint_motion", pointerSlot(arena, context)), arena.api.size("ArgandMotionPolicy"))) === 0 ? "full" : "reduced");
        },
        paintRaster(raster, origin, mode) {
            writable();
            preparing = true;
            try {
                runtime.spatialMeshes.paint(raster, context, origin, mode, borrow);
            }
            finally {
                preparing = false;
            }
        },
    };
    return paint;
}
/** Instantiate the core SDK with browser-compatible WebAssembly imports. */
export async function loadArgand(source) {
    const module = source instanceof WebAssembly.Module ? source : await WebAssembly.compile(source);
    let memory;
    let runtime;
    const imports = {
        argand: {
            ...hostCallbacks(() => runtime),
            raw_callback(token, id, result, args, count) {
                runtime.raw.invokeCallback(token, id, result, args, count);
            },
        },
        wasi_snapshot_preview1: {
            random_get(offset, length) {
                if (!memory)
                    return 21;
                const address = offset >>> 0;
                const count = length >>> 0;
                if (address + count > memory.buffer.byteLength)
                    return 21;
                if (!globalThis.crypto)
                    return 52;
                const destination = new Uint8Array(memory.buffer, address, count);
                for (let begin = 0; begin < count; begin += 65536) {
                    crypto.getRandomValues(destination.subarray(begin, begin + 65536));
                }
                return 0;
            },
        },
    };
    const instance = await WebAssembly.instantiate(module, imports);
    const native = instance.exports;
    memory = native.memory;
    native._initialize();
    runtime = new Runtime(native);
    const abiVersion = native.argand_wasm_abi_version();
    if (abiVersion !== 3)
        throw runtime.failure(7);
    const availableComponents = ["argand"];
    if (native.argand_wasm_tree_mount_graph && native.argand_wasm_tree_set_graph)
        availableComponents.push("graph");
    if (native.argand_wasm_vector_cross && native.argand_wasm_vector_normalize)
        availableComponents.push("spatial");
    if (native.argand_wasm_water_sample)
        availableComponents.push("simulation");
    return {
        abiVersion,
        get unicodeVersion() {
            return runtime.raw.withArena(arena => {
                const version = runtime.decodeCString(arena.pointer(arena.call("argand_unicode_version")));
                if (version === null)
                    throw runtime.failure(7);
                return version;
            });
        },
        availableComponents: Object.freeze(availableComponents),
        get raw() { return runtime.raw; },
        spatial: Object.freeze({ ...spatialGeometry(runtime.raw, code => runtime.failure(code)), ...runtime.spatialMeshes.methods,
            ...cameraPoses(runtime.raw, code => runtime.failure(code)), ...spatialGraphs(runtime.raw, code => runtime.failure(code)),
            ...layerRasterBindings(runtime.raw, code => runtime.failure(code), handle => new OwnedOffscreenFrame(runtime, handle)),
            ...backdropBindings(runtime.raw, code => runtime.failure(code), size => createOffscreen(runtime, size), (frame, use) => {
                const claim = frameSources.get(frame).claim();
                try {
                    use(claim.handle);
                }
                finally {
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
        ...depositBindings(runtime.raw, code => runtime.failure(code), (native, failures) => new CallError(native instanceof NativeError ? native : null, failures)),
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
                const moves = Object.keys(editorMove);
                return { bindings: Array.from({ length: count }, (_, index) => {
                        const entry = arena.value(bindingType);
                        arena.write(entry, arena.read(base + index * size, size));
                        const chord = entry + arena.api.field(bindingType, "chord").offset;
                        return { chord: { code: nativeField(arena, chord, "ArgandKeyChord", "key"), modifiers: nativeField(arena, chord, "ArgandKeyChord", "modifiers") },
                            action: nativeField(arena, entry, bindingType, "action"),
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
                sceneError: (code, explanation) => new SceneError(code, runtime.failure(code).nativeName, explanation),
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
                sceneError: (code, explanation) => new SceneError(code, runtime.failure(code).nativeName, explanation),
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
            if (typeof write !== "function")
                throw runtime.failure(1);
            const { status, bytes } = clipboardSequence(runtime.raw, value, limit);
            if (bytes.length)
                write(bytes);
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
                return readNativeRows(arena, "argand_line_breaks", type, [pointerSlot(arena, 0), arena.byteView(value)], row => ({ offset: nativeField(arena, row, type, "offset"), mandatory: nativeField(arena, row, type, "mandatory") !== 0 }));
            });
        },
        scriptRuns(value) {
            return runtime.raw.withArena(arena => {
                const type = "ArgandScriptRun";
                const script = arena.api.field(type, "script").offset;
                return readNativeRows(arena, "argand_script_runs", type, [pointerSlot(arena, 0), arena.byteView(value)], row => ({ ...nativeSourceSpan(arena, row, type), script: runtime.decode(row + script, 4) }));
            });
        },
        createBidi(value, direction = "auto") {
            if (!Object.hasOwn(bidiDirection, direction))
                throw runtime.failure(1);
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
                return { presentation: nativeField(arena, out, type, "presentation"),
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
            }
            finally {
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
            return runtime.raw.withArena(arena => readPaintColor(arena, arena.call("argand_color_from_rgba", rgbaSlot(arena, color))));
        },
        colorToRGBA(color, gamut = GamutPolicy.clip) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandRgba");
                arena.result("argand_color_to_rgba", paintColorSlot(arena, color), enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        colorToRGBAWith(color, conversion) {
            return runtime.raw.withArena(arena => {
                const type = "ArgandRgbaConversion", settings = arena.value(type), out = arena.value("ArgandRgba");
                setNativeField(arena, settings, type, "gamut", toU32(conversion.gamut ?? GamutPolicy.clip));
                setNativeField(arena, settings, type, "rounding", choiceCode(arena, ["encoded", "linear"], conversion.quantize));
                const steps = toU32(conversion.chromaSteps ?? 0);
                if (steps > 255)
                    throw new RangeError("Expected an unsigned 8-bit integer");
                setNativeField(arena, settings, type, "chroma_steps", steps);
                if (conversion.math)
                    setNativeField(arena, settings, type, "math", arena.pointer(mathPointer(arena, conversion.math, code => runtime.failure(code))));
                arena.result("argand_color_to_rgba_with", paintColorSlot(arena, color), settings, pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        convertColor(color, space, gamut = GamutPolicy.clip) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandColor");
                arena.result("argand_color_convert", paintColorSlot(arena, color), enumSlot(arena, "ArgandColorSpace", space), enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
                return readPaintColor(arena, out);
            });
        },
        mixColor(a, b, progress, interpolation) {
            return runtime.raw.withArena(arena => {
                const spec = arena.value("ArgandColorInterpolation");
                writeColorInterpolation(arena, spec, interpolation);
                const out = arena.value("ArgandColor");
                arena.result("argand_color_mix", paintColorSlot(arena, a), paintColorSlot(arena, b), floatSlot(arena, progress), spec, pointerSlot(arena, out));
                return readPaintColor(arena, out);
            });
        },
        parseBlendMode(name) {
            return parseNativeName(runtime, name, "ArgandBlendMode", "argand_blend_mode_parse");
        },
        parseCompositeOperator(name) {
            return parseNativeName(runtime, name, "ArgandCompositeOperator", "argand_composite_operator_parse");
        },
        compositeColor(backdrop, source, options) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandColor");
                arena.result("argand_color_composite", paintColorSlot(arena, backdrop), paintColorSlot(arena, source), compositePointer(arena, options), pointerSlot(arena, out));
                return readPaintColor(arena, out);
            });
        },
        applyColorEffects(color, effects) {
            return runtime.raw.withArena(arena => {
                const count = arena.value("size_t");
                arena.setUnsigned(count, arena.api.size("size_t"), BigInt(effects.length));
                return readRGBA(arena, arena.call("argand_rgba_apply_effects", rgbaSlot(arena, color), pointerSlot(arena, effectsArray(arena, effects)), count));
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
            return parseNativeName(runtime, name, "ArgandColorEffectKind", "argand_color_effect_parse");
        },
        compositeRGBA(backdrop, source, options) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandRgba");
                arena.result("argand_rgba_composite", rgbaSlot(arena, backdrop), rgbaSlot(arena, source), compositePointer(arena, options), pointerSlot(arena, out));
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
                arena.result("argand_palette_nearest", colors, paintColorSlot(arena, color), enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
                return Number(arena.unsigned(out, arena.api.size("size_t")));
            });
        },
        sampleGradient(gradient, coordinate) {
            return runtime.raw.withArena(arena => {
                const stops = arena.value("ArgandGradient");
                writeGradient(arena, stops, gradient);
                const out = arena.value("ArgandColor");
                arena.result("argand_gradient_sample", pointerSlot(arena, stops), floatSlot(arena, coordinate), pointerSlot(arena, out));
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
                arena.result("argand_optical_falloff", enumSlot(arena, "ArgandOpticalFalloff", falloff), floatSlot(arena, distance), pointerSlot(arena, out));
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
                arena.result("argand_field_sample", fieldPointer(runtime, arena, field), fieldQuerySlot(runtime, arena, query), pointerSlot(arena, out));
                return { value: arena.float64(out + arena.api.field(type, "value").offset),
                    coverage: arena.float64(out + arena.api.field(type, "coverage").offset) };
            });
        },
        fieldColor(field, ink, query) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandRgba");
                arena.result("argand_field_color", fieldPointer(runtime, arena, field), fieldInkPointer(arena, ink), fieldQuerySlot(runtime, arena, query), pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        fieldDeadline(field, now, frameIntervalUs, motion = "full") {
            return runtime.raw.withArena(arena => {
                const type = "ArgandDeadline", out = arena.value(type);
                arena.result("argand_field_deadline", fieldPointer(runtime, arena, field), timeSlot(arena, now), enumSlot(arena, "ArgandMotionPolicy", enumCode(runtime, motionCode, motion)), timeSlot(arena, frameIntervalUs), pointerSlot(arena, out));
                const at = arena.api.field(type, "at");
                return nativeField(arena, out, type, "scheduled") ? arena.unsigned(out + at.offset, at.size) : undefined;
            });
        },
        paintCoordinate(field, sample) {
            return runtime.raw.withArena(arena => {
                const descriptor = arena.value("ArgandPaintField");
                writePaintField(arena, descriptor, field);
                const out = arena.value("double");
                arena.result("argand_paint_coordinate", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample), pointerSlot(arena, out));
                return arena.float64(out);
            });
        },
        samplePaint(paint, sample) {
            return runtime.raw.withArena(arena => {
                const descriptor = paintSourceAddress(runtime, arena, paint);
                const out = arena.value("ArgandColor");
                arena.result("argand_paint_sample", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample), pointerSlot(arena, out));
                return readPaintColor(arena, out);
            });
        },
        samplePaintIndexRGBA(paint, sample, index) {
            return runtime.raw.withArena(arena => {
                const descriptor = paintSourceAddress(runtime, arena, paint);
                const out = arena.value("ArgandRgba"), conversion = arena.value("ArgandRgbaConversion");
                arena.result("argand_paint_sample_index_rgba", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample), floatSlot(arena, index), conversion, pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        samplePaintRGBA(paint, sample, gamut = GamutPolicy.clip) {
            return runtime.raw.withArena(arena => {
                const descriptor = paintSourceAddress(runtime, arena, paint);
                const out = arena.value("ArgandRgba");
                arena.result("argand_paint_sample_rgba", pointerSlot(arena, descriptor), paintSampleSlot(runtime, arena, sample), enumSlot(arena, "ArgandGamutPolicy", gamut), pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        textPoseMotion(sample, pose, motion) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandTextPose");
                writeTextPose(arena, out, pose);
                arena.result("argand_text_pose_motion", textEffectClock(arena, sample), textMotionSlot(arena, motion), pointerSlot(arena, out));
                return readTextPose(arena, out, pose.glyph);
            });
        },
        textPoseNoise(sample, pose, extent, intervalUs, smooth = false) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandTextPose"), axes = arena.value("ArgandPoint");
                writeTextPose(arena, out, pose);
                writeContinuousPoint(arena, axes, extent);
                arena.result("argand_text_pose_noise", textEffectClock(arena, sample), axes, timeSlot(arena, intervalUs), boolSlot(arena, smooth), pointerSlot(arena, out));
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
                arena.result("argand_editor_create", pointerSlot(arena, 0), arena.byteView(value), pointerSlot(arena, nativeOptions), pointerSlot(arena, editor));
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
                if (samples.length !== grid.columns * grid.rows || samples.length < 1 || samples.length > 32)
                    throw runtime.failure(1);
                const size = arena.value("ArgandCellSize"), sets = arena.value("uint32_t"), out = arena.value("ArgandSampledCell");
                writeNativeSize(arena, size, grid);
                arena.setUnsigned(sets, 4, BigInt(cellGlyphs(glyphs)));
                arena.result("argand_cell_fit", cellSamples(arena, samples), size, sets, pointerSlot(arena, out));
                return sampledCell(runtime, arena, out);
            });
        },
        fitCellFor(samples, grid, options = {}) {
            return runtime.raw.withArena(arena => {
                if (samples.length !== grid.columns * grid.rows || samples.length < 1 || samples.length > 32)
                    throw runtime.failure(1);
                return fitCellFor(arena, samples, grid, options, out => sampledCell(runtime, arena, out));
            });
        },
        cellShape(character, width, height) {
            const scalar = character.codePointAt(0);
            if (scalar === undefined)
                throw runtime.failure(1);
            return runtime.raw.withArena(arena => {
                const sides = [width, height].map(side => {
                    if (!Number.isInteger(side) || side < 0 || side > 0xffffffff)
                        throw runtime.failure(1);
                    return u32Slot(arena, side);
                });
                const drawn = arena.value("_Bool"), ask = (coverage, capacity) => arena.result("argand_cell_shape", u32Slot(arena, scalar), ...sides, pointerSlot(arena, coverage), pointerSlot(arena, capacity), pointerSlot(arena, drawn));
                ask(0, 0);
                if (!arena.read(drawn, 1)[0])
                    return undefined;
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
                arena.result("argand_frame_from_cells", pointerSlot(arena, 0), bounds, contentCells(runtime, arena, cells, count), sizeSlot(arena, count), pointerSlot(arena, out));
                return new OwnedOffscreenFrame(runtime, arena.pointer(out));
            });
        },
        sampleImage(image, u, v, sampling = {}) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("ArgandRgba");
                arena.result("argand_image_sample", imageView(arena, image), imageSampling(arena, sampling), floatSlot(arena, u), floatSlot(arena, v), pointerSlot(arena, out));
                return readRGBA(arena, out);
            });
        },
        rasterizeImage(image, extent, options = {}) {
            return runtime.raw.withArena(arena => {
                const bounds = arena.value("ArgandCellSize"), out = arena.value("pointer");
                writeNativeSize(arena, bounds, extent);
                const mode = glyphStyles.indexOf(options.sampling ?? "cell");
                if (mode < 0)
                    throw runtime.failure(1);
                const nativeMode = arena.value("ArgandGlyphStyle");
                arena.setUnsigned(nativeMode, arena.api.size("ArgandGlyphStyle"), BigInt(mode));
                arena.result("argand_image_rasterize", imageView(arena, image), imageSampling(arena, options), bounds, nativeMode, ownerSlot(arena, options.owner ?? 0n), pointerSlot(arena, 0), pointerSlot(arena, out));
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
            return runtime.raw.withArena(arena => particleDeadline(arena, runtime, visualBranchOptions(arena, options), "argand_visual_branch_deadline", now, motion, frameIntervalUs));
        },
        particleEffectRecipe(recipe) {
            return runtime.raw.withArena(arena => readParticleEffect(runtime, arena, arena.pointer(particleEffectRecipePointer(arena, recipe))));
        },
        createParticleEffectEmitter(effect) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("pointer");
                arena.result("argand_particle_effect_emitter_create", pointerSlot(arena, 0), authoredParticleEffectPointer(arena, effect, false), pointerSlot(arena, out));
                return ownedParticleEmitter(runtime, arena.pointer(out));
            });
        },
        createParticleEmitter(options = {}) {
            return runtime.raw.withArena(arena => {
                const out = arena.value("pointer");
                arena.result("argand_particle_emitter_create", pointerSlot(arena, 0), particleEmitterOptions(arena, options), pointerSlot(arena, out));
                return ownedParticleEmitter(runtime, arena.pointer(out));
            });
        },
        createTimeline(clips, options = {}) {
            const count = toU32(clips.length);
            if (count === 0)
                throw runtime.failure(1);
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
                const layouts = { sequence: 1, parallel: 2 };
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
                arena.result("argand_track_schedule", pointerSlot(arena, native), timeSlot(arena, rank), timeSlot(arena, item), timeSlot(arena, spanUs), pointerSlot(arena, out));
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
            if (!sample)
                throw runtime.failure(7);
            const { from, to } = tween;
            if (!Number.isFinite(from) || !Number.isFinite(to))
                throw runtime.failure(1);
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
                    phase: data.getInt32(out + 24, true),
                    direction: data.getInt32(out + 28, true),
                };
            });
        },
        sampleKeyframes(track, elapsedUs) {
            return runtime.raw.withArena(arena => {
                const nativeTrack = arena.value("ArgandKeyframeTrack");
                writeKeyframeTrack(arena, nativeTrack, track);
                const sample = "ArgandAnimationSample";
                const out = arena.value(sample);
                animationCall(runtime, arena, "argand_keyframes_sample", pointerSlot(arena, nativeTrack), timeSlot(arena, elapsedUs), pointerSlot(arena, out));
                const iteration = arena.api.field(sample, "iteration");
                return {
                    value: arena.float64(out + arena.api.field(sample, "value").offset),
                    progress: arena.float64(out + arena.api.field(sample, "progress").offset),
                    iteration: arena.unsigned(out + iteration.offset, iteration.size),
                    phase: nativeField(arena, out, sample, "phase"),
                    direction: nativeField(arena, out, sample, "direction", true),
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
                animationCall(runtime, arena, "argand_spring_init", pointer, settings, floatSlot(arena, value), floatSlot(arena, velocity), floatSlot(arena, target), timeSlot(arena, startUs));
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
                animationCall(runtime, arena, "argand_path_sample", pointerSlot(arena, native), floatSlot(arena, distance), pointerSlot(arena, out));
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
                arena.result("argand_panel_pose_at", pointerSlot(arena, native), timeSlot(arena, elapsedUs), policy, pointerSlot(arena, out));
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
                arena.result("argand_plot_clip_segment", bounds, first, last, pointerSlot(arena, visible), pointerSlot(arena, outFirst), pointerSlot(arena, outLast));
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
        }, decodeSplitIntent(intent) {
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
                const rect = (r) => {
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
                const choice = (type, index) => {
                    const at = arena.value(type);
                    arena.setUnsigned(at, arena.api.size(type), BigInt(index < 0 ? 0xffffffff : index));
                    return at;
                };
                arena.result("argand_place", rect(anchor), size, rect(area), choice("ArgandPlaceSide", placeSides.indexOf(wanted)), choice("ArgandAlign", placeAligns.indexOf(align)), pointerSlot(arena, out));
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
                return { kind: nativeField(arena, out, "ArgandControlEvent", "kind"),
                    value: arena.unsigned(out + value.offset, value.size) };
            });
        },
        layoutGraph(graph) {
            return graphSnapshot(runtime, graph);
        },
        decodeGraphIntent(intent) {
            requireGraph(runtime);
            if (intent?.kind !== GraphSelectionIntent || intent.payloadKind !== "fields")
                throw runtime.failure(1);
            const entries = intent.fields;
            if (entries.length !== 2)
                throw runtime.failure(1);
            const fields = Array.from({ length: 2 }, (_, index) => {
                const { id, value } = entries[index];
                if (value.kind !== "unsigned")
                    throw runtime.failure(1);
                return { id, value: { kind: "unsigned", value: value.value } };
            });
            return runtime.raw.withArena(arena => {
                const type = "ArgandEventIntentView", native = arena.value(type), out = arena.value("ArgandGraphHit");
                const view = native + arena.api.field(type, "intent").offset;
                setNativeField(arena, view, "ArgandIntentView", "kind", GraphSelectionIntent);
                setNativeField(arena, native, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS"));
                setNativeField(arena, native, type, "fields", intentFieldArray(arena, fields));
                setNativeField(arena, native, type, "field_count", fields.length);
                arena.result("argand_graph_event_decode", native, pointerSlot(arena, out));
                return graphHit(arena, out);
            });
        },
        decodeTableIntent: intent => runtime.raw.withArena(arena => {
            const type = "ArgandTableEvent", out = arena.value(type);
            arena.result("argand_table_event_decode", eventIntentInput(arena, intent), pointerSlot(arena, out));
            const field = (name) => nativeField(arena, out, type, name);
            return { kind: tableEvents[field("kind")], index: field("index"), order: tableOrders[field("order")],
                column: field("column"), width: field("width") };
        }),
        decodeLanesIntent: intent => runtime.raw.withArena(arena => lanesEvent(arena, eventIntentInput(arena, intent))),
        decodeDiffIntent: intent => runtime.raw.withArena(arena => diffEvent(arena, eventIntentInput(arena, intent))),
        decodeTerminalIntent: intent => runtime.raw.withArena(arena => terminalEvent(arena, eventIntentInput(arena, intent))),
        decodeNotificationIntent(intent) {
            if (intent.kind !== NotificationIntentKind || intent.payloadKind !== "fields")
                throw runtime.failure(1);
            const entries = intent.fields;
            if (entries.length !== 3)
                throw runtime.failure(1);
            const fields = Array.from({ length: 3 }, (_, index) => {
                const { id, value } = entries[index];
                if (value.kind !== "unsigned")
                    throw runtime.failure(1);
                return { id, value: { kind: "unsigned", value: value.value } };
            });
            return runtime.raw.withArena(arena => {
                const type = "ArgandEventIntentView", resultType = "ArgandNotificationEvent";
                const native = arena.value(type), out = arena.value(resultType);
                const view = native + arena.api.field(type, "intent").offset;
                setNativeField(arena, view, "ArgandIntentView", "kind", NotificationIntentKind);
                setNativeField(arena, native, type, "payload_kind", arena.api.constant("ARGAND_INTENT_FIELDS"));
                setNativeField(arena, native, type, "fields", intentFieldArray(arena, fields));
                setNativeField(arena, native, type, "field_count", fields.length);
                arena.result("argand_notification_event_decode", native, pointerSlot(arena, out));
                return { kind: nativeField(arena, out, resultType, "kind"),
                    notification: unsignedNativeField(arena, out, resultType, "notification"),
                    action: unsignedNativeField(arena, out, resultType, "action") };
            });
        },
        crossVector(left, right) {
            const cross = native.argand_wasm_vector_cross;
            if (!cross)
                throw runtime.failure(7);
            return runtime.withBuffer(24, out => {
                runtime.check(cross(left.x, left.y, left.z, right.x, right.y, right.z, out));
                return vectorAt(runtime.view(), out);
            });
        },
        normalizeVector(vector) {
            const normalize = native.argand_wasm_vector_normalize;
            if (!normalize)
                throw runtime.failure(7);
            return runtime.withBuffer(24, out => {
                runtime.check(normalize(vector.x, vector.y, vector.z, out));
                return vectorAt(runtime.view(), out);
            });
        },
        sampleWater(waves, x, z, seconds) {
            const sample = native.argand_wasm_water_sample;
            if (!sample)
                throw runtime.failure(7);
            const count = toU32(waves.length);
            if (count > 32)
                throw runtime.failure(2);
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
            if (!native.argand_wasm_water_sample)
                throw runtime.failure(7);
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
            if (!native.argand_wasm_water_sample)
                throw runtime.failure(7);
            return runtime.raw.withArena(arena => {
                const type = "ArgandThermalPair";
                const input = arena.value(type);
                const first = arena.api.field(type, "first").offset;
                const second = arena.api.field(type, "second").offset;
                for (const [offset, store] of [[first, stores.first], [second, stores.second]]) {
                    arena.setFloat64(input + offset + arena.api.field("ArgandThermalStore", "heat_capacity").offset, store.heatCapacity);
                    arena.setFloat64(input + offset + arena.api.field("ArgandThermalStore", "energy").offset, store.energy);
                }
                const elapsed = arena.value("ArgandTimeUs");
                arena.setUnsigned(elapsed, arena.api.size("ArgandTimeUs"), toU64(elapsedUs));
                const out = arena.value(type);
                arena.result("argand_thermal_exchange", pointerSlot(arena, input), floatSlot(arena, conductance), elapsed, pointerSlot(arena, out));
                return { first: thermalStore(arena, out + first), second: thermalStore(arena, out + second) };
            });
        },
    };
}
