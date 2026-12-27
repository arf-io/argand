import type { KeyInput, LinkRun, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { nativeCellPoint, nativeField, pointerSlot, setNativeField, toU32 } from "./native.js";

/* Copy, cut, paste and select all (<argand/clipboard.h>), and the links of a frame. */

const decoder = new TextDecoder();

/** What became of copied text. */
export const CopyStatus = Object.freeze({
  none: 0,
  /** Written to the terminal, which has not yet said whether it takes it. */
  sent: 1,
  /** Written, and the terminal says that programs may write its clipboard. */
  taken: 2,
  /** Written, and the terminal does not say so: it may have dropped it. */
  unsure: 3,
  /** Longer than the limit: not written. */
  tooLong: 4,
} as const);
export type CopyStatus = typeof CopyStatus[keyof typeof CopyStatus];

export type ClipboardKey = "copy" | "cut" | "paste" | "selectAll";

const wants: Readonly<Record<number, ClipboardKey>> = { 2: "paste", 12: "copy", 13: "cut", 14: "selectAll" };

export function readText(arena: RawArena, address: number): string {
  const count = nativeField(arena, address, "ArgandByteView", "count");
  return count ? decoder.decode(arena.read(nativeField(arena, address, "ArgandByteView", "data"), count)) : "";
}

export const readTruth = (arena: RawArena, address: number): boolean => arena.unsigned(address, arena.api.size("_Bool")) !== 0n;

export function clipboardKey(raw: RawAPI, key: KeyInput): ClipboardKey | undefined {
  return raw.withArena(arena => {
    const type = "ArgandKeyInput", native = arena.value(type), out = arena.value("ArgandEventKind");
    setNativeField(arena, native, type, "key", toU32(key.code));
    setNativeField(arena, native, type, "modifiers", toU32(key.modifiers ?? 0));
    setNativeField(arena, native, type, "state", toU32(key.state ?? 0));
    setNativeField(arena, native, type, "place", toU32(key.place ?? 0));
    return readTruth(arena, arena.call("argand_clipboard_key", pointerSlot(arena, native), pointerSlot(arena, out)))
      ? wants[Number(arena.unsigned(out, arena.api.size("ArgandEventKind")))] : undefined;
  });
}

/** The OSC 52 sequence for a text; empty for no text and for one over the limit. */
export function clipboardSequence(raw: RawAPI, value: Utf8, limit: number): { status: CopyStatus; bytes: Uint8Array } {
  const parts: Uint8Array[] = [];
  const callbacks = raw.callbacks({
    ArgandOutputWrite(callback) {
      const part = callback.argument(0);
      parts.push(callback.arena.read(nativeField(callback.arena, part, "ArgandByteView", "data"),
        nativeField(callback.arena, part, "ArgandByteView", "count")).slice());
    },
  });
  try {
    return raw.withArena(arena => {
      const bytes = arena.value("size_t"), out = arena.value("ArgandCopyStatus");
      arena.setUnsigned(bytes, arena.api.size("size_t"), BigInt(toU32(limit)));
      arena.result("argand_clipboard_to_terminal", arena.byteView(value), bytes,
        pointerSlot(arena, callbacks.function("ArgandOutputWrite")), pointerSlot(arena, callbacks.context), pointerSlot(arena, out));
      const all = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
      let at = 0;
      for (const part of parts) {
        all.set(part, at);
        at += part.length;
      }
      return { status: Number(arena.unsigned(out, arena.api.size("ArgandCopyStatus"))) as CopyStatus, bytes: all };
    });
  } finally {
    callbacks.close();
  }
}

/** The links of a frame, whose address is in the slot, in reading order. */
export function readLinks(arena: RawArena, frame: number): LinkRun[] {
  const type = "ArgandLinkRun", run = arena.value(type), slot = pointerSlot(arena, run), out: LinkRun[] = [];
  while (readTruth(arena, arena.call("argand_frame_next_link", frame, slot))) {
    out.push({ at: nativeCellPoint(arena, run + arena.api.field(type, "at").offset),
      columns: nativeField(arena, run, type, "columns"), address: readText(arena, run + arena.api.field(type, "address").offset) });
  }
  return out;
}
