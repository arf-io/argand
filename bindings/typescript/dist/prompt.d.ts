import type { BorderGlyphs, Color, KeyChord, Motion, PaintSource, Point, Tint, Utf8 } from "./index.js";
import type { CellStars } from "./twinkle.js";
import type { RawArena, RawCallbackFrame } from "./raw.js";
import { Registration, type HookHost } from "./hooks.js";
import { type MixRules } from "./charts.js";
import { type Glyph, type GlyphPattern } from "./skin.js";
declare const shapes: readonly ["tint", "glyph", "glyphOnSpace", "hidden"];
export type CaretShape = typeof shapes[number];
/** What the caret is about to draw, handed to a caret style callback. */
export interface CaretState {
    readonly now: bigint;
    readonly motion: Motion;
    readonly cell: Point;
    readonly under: string;
    readonly visible: boolean;
    readonly shape: CaretShape;
    readonly glyph: Glyph;
    readonly color: Color;
    readonly alpha: number;
    readonly tintAlpha: number;
}
export type CaretChange = Partial<Pick<CaretState, "visible" | "shape" | "glyph" | "color" | "alpha" | "tintAlpha">>;
/** Omitted members keep the prompt's stock caret: a steady tinted block in the engaged color. */
export interface CaretOptions {
    readonly shape?: CaretShape;
    readonly glyph?: Glyph;
    readonly frames?: GlyphPattern;
    readonly color?: Color;
    readonly secondary?: Color;
    readonly alpha?: number;
    readonly tintAlpha?: number;
    readonly ink?: "fixed" | "pulse" | "cycle";
    readonly inkPeriodUs?: bigint;
    readonly blinkUs?: bigint;
    readonly duty?: number;
    readonly eraseHidden?: boolean;
    /** Change what the caret draws, each paint. */
    style?(state: CaretState): CaretChange | undefined | void;
}
export interface PromptLabel {
    readonly text?: Utf8;
    readonly anchor?: "topLeft" | "topRight" | "bottomLeft" | "bottomRight";
    readonly offset?: Point;
    readonly maxColumns?: number;
    readonly ink?: Tint;
    readonly above?: boolean;
    /** Its own text, the hosted modal editor's mode label, or its command line and message. */
    readonly source?: "text" | "mode" | "status";
}
export interface InputEffectOptions {
    readonly enabled?: boolean;
    readonly paste?: "each" | "burst" | "off";
    readonly intensity?: number;
    readonly limit?: number;
    readonly capacity?: number;
    readonly deletions?: boolean;
    readonly submissions?: boolean;
}
export interface InputEffect {
    readonly serial: bigint;
    readonly kind: "typed" | "pasted" | "drafted" | "deleted" | "submitted";
    readonly at: bigint;
    /** Frame coordinates. */
    readonly cell: Point;
    readonly offset: number;
    readonly text: Glyph;
    readonly intensity: number;
}
/** The prompt's look and behaviour. Omitted members keep argand_prompt_options_default. */
export interface PromptLook {
    readonly flow?: "marquee" | "grow" | "grow-words";
    readonly unit?: "cluster" | "scalar";
    readonly minRows?: number;
    readonly maxRows?: number;
    readonly extraRows?: number;
    readonly sizeByTextRows?: boolean;
    readonly overhangRows?: number;
    readonly insets?: {
        readonly left?: number;
        readonly top?: number;
        readonly right?: number;
        readonly bottom?: number;
    };
    readonly fill?: Tint;
    readonly framed?: boolean;
    readonly border?: BorderGlyphs;
    readonly borderInk?: Tint;
    readonly labels?: readonly PromptLabel[];
    readonly gutter?: {
        readonly minColumns?: number;
        readonly ink?: Tint;
    };
    readonly prefix?: string;
    readonly prefixInk?: Tint;
    readonly text?: Tint;
    readonly textScrim?: Tint;
    readonly textMix?: MixRules;
    readonly show?: "all" | "beforeCaretTail" | "beforeCaretHead";
    readonly center?: boolean;
    readonly newline?: Glyph;
    /** Per-cluster ink; return a color to replace the text ink. */
    ink?(cluster: number, now: bigint, ink: Color): Color | undefined | void;
    readonly selection?: Tint;
    readonly selectionAbove?: boolean;
    readonly caret?: CaretOptions;
    readonly submitOnEnter?: boolean;
    readonly effects?: InputEffectOptions;
    readonly repaintUs?: bigint;
    /** Under the scalar unit, store a lone combining mark alone in its cell instead of on a dotted circle. */
    readonly bareMarks?: boolean;
    /** The prompt as a material, with no callback. Each paint is sampled at paintOrigin plus the cell, in place of
     * fill's, selection's or the text's color. With fillIndexRows the fill's sample index is each row's distance
     * from the caret's row; the ink's cluster n samples at inkIndex + inkIndexStep * n when there is no ink
     * callback. stars draws stock twinkling cells over the fill and beneath the text. With any of these and no
     * repaintUs the prompt repaints 30 times a second. */
    readonly fillPaint?: PaintSource;
    readonly selectionPaint?: PaintSource;
    readonly inkPaint?: PaintSource;
    readonly fillIndexRows?: boolean;
    readonly inkIndex?: number;
    readonly inkIndexStep?: number;
    readonly stars?: CellStars;
    readonly paintOrigin?: Point;
}
/** Override a caret record in place; a style callback is registered with keep. */
export declare function writeCaret(host: HookHost, arena: RawArena, address: number, caret: CaretOptions, keep: (registration: Registration) => void): void;
/** Override the look members of an ArgandPromptOptions record (from argand_prompt_options_default). */
export declare function writePromptLook(host: HookHost, arena: RawArena, options: number, look: PromptLook, keep: (registration: Registration) => void): void;
export declare function readInputEffect(arena: RawArena, address: number): InputEffect;
declare const actions: readonly ["unbound", "move", "operator", "command", "register", "commandLine", "enter"];
export interface ModalBinding {
    /** A key chord, or one printable character. */
    readonly chord: KeyChord | string;
    readonly action: typeof actions[number];
    /** A motion, operator or command name such as "wordNext", "delete" or "putAfter". */
    readonly value?: string;
    readonly big?: boolean;
    readonly extend?: boolean;
    readonly collapse?: boolean;
    readonly notAfterOperator?: boolean;
    /** The mode index to enter afterwards; omitted stays. */
    readonly nextMode?: number;
}
export interface ModalMode {
    readonly label?: Utf8;
    readonly bindings?: readonly ModalBinding[];
    readonly inserts?: boolean;
    readonly counts?: boolean;
    readonly registers?: boolean;
    readonly commandLine?: boolean;
    /** The mode index after a command line ends. */
    readonly returnMode?: number;
    /** This mode's own caret replaces the prompt's. */
    readonly caret?: CaretOptions;
}
export interface ModalEditorOptions {
    readonly modes: readonly ModalMode[];
    readonly initialMode?: number;
    readonly countLimit?: number;
    /** One character each. */
    readonly unnamedRegister?: string;
    readonly discardRegister?: string;
    readonly searchPrefix?: string;
    readonly notFound?: Utf8;
    /** Runs a finished command line; set the message through the context. */
    execute?(line: string, context: {
        setMessage(message: Utf8): void;
    }): void;
    /** Classify a scalar: blank 0, word 1, punctuation 2. */
    wordClass?(scalar: number): number;
}
/** Fill an ArgandModalOptions record; strings and tables live in arena, callbacks are registered with keep. */
export declare function writeModalOptions(host: HookHost, arena: RawArena, options: number, modal: ModalEditorOptions, keep: (registration: Registration) => void, execute: (frame: RawCallbackFrame, line: string, modal: number) => void): void;
export {};
