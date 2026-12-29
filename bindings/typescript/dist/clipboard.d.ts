import type { KeyInput, LinkRun, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
/** What became of copied text. */
export declare const CopyStatus: Readonly<{
    readonly none: 0;
    /** Written to the terminal, which has not yet said whether it takes it. */
    readonly sent: 1;
    /** Written, and the terminal says that programs may write its clipboard. */
    readonly taken: 2;
    /** Written, and the terminal does not say so: it may have dropped it. */
    readonly unsure: 3;
    /** Longer than the limit: not written. */
    readonly tooLong: 4;
}>;
export type CopyStatus = typeof CopyStatus[keyof typeof CopyStatus];
export type ClipboardKey = "copy" | "cut" | "paste" | "selectAll";
export declare function readText(arena: RawArena, address: number): string;
export declare const readTruth: (arena: RawArena, address: number) => boolean;
export declare function clipboardKey(raw: RawAPI, key: KeyInput): ClipboardKey | undefined;
/** The OSC 52 sequence for a text; empty for no text and for one over the limit. */
export declare function clipboardSequence(raw: RawAPI, value: Utf8, limit: number): {
    status: CopyStatus;
    bytes: Uint8Array;
};
/** The links of a frame, whose address is in the slot, in reading order. */
export declare function readLinks(arena: RawArena, frame: number): LinkRun[];
