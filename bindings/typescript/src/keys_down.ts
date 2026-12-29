import { nativeField, setNativeField, toU64 } from "./native.js";
import { readTruth } from "./clipboard.js";
import type { RawArena } from "./raw.js";

/** A key that is down. `place` is where it is: the key that is there on a US keyboard, in lower case; 0 when the host
 * does not know. */
export interface HeldKey {
  readonly code: number;
  readonly place: number;
  readonly since: bigint;
}

/** The keys that are down, the oldest first. */
export class KeysDown {
  constructor(readonly keys: readonly HeldKey[]) {}
  get size(): number { return this.keys.length; }
  /** Whether a key is down, by what it types. */
  has(code: number): boolean { return this.keys.some(key => key.code === code); }
  /** Whether a key is down, by where it is. A key whose place nobody said is where it types. */
  hasPlace(place: number): boolean { return this.keys.some(key => (key.place || key.code) === place); }
}

export const noKeysDown = new KeysDown([]);

/** For a host that has no releases: a key counts as let go when its repeats stop. A keyboard repeats only the key that
 * was pressed last. */
export interface KeyHold {
  readonly repeats: boolean;
  /** How long the first repeat may take, in microseconds; 0: 700 ms, */
  readonly first?: bigint;
  /** and each one after it; 0: 150 ms. */
  readonly next?: bigint;
}

export function readKeysDown(arena: RawArena, address: number): KeysDown {
  const keys = nativeField(arena, address, "ArgandKeysView", "keys"), type = "ArgandHeldKey", size = arena.api.size(type);
  const since = arena.api.field(type, "since");
  return new KeysDown(Array.from({ length: nativeField(arena, address, "ArgandKeysView", "count") }, (_, i) => {
    const key = keys + i * size;
    return { code: nativeField(arena, key, type, "key"), place: nativeField(arena, key, type, "place"),
      since: arena.unsigned(key + since.offset, since.size) };
  }));
}

export function readKeyHold(arena: RawArena, address: number): Required<KeyHold> {
  const at = (name: string) => arena.api.field("ArgandKeyHold", name);
  const time = (name: string) => arena.unsigned(address + at(name).offset, at(name).size);
  return { repeats: readTruth(arena, address + at("repeats").offset), first: time("first_us"), next: time("next_us") };
}

export function keyHoldValue(arena: RawArena, hold: KeyHold): number {
  const type = "ArgandKeyHold", address = arena.value(type);
  setNativeField(arena, address, type, "repeats", hold.repeats ? 1 : 0);
  setNativeField(arena, address, type, "first_us", toU64(hold.first ?? 0n));
  setNativeField(arena, address, type, "next_us", toU64(hold.next ?? 0n));
  return address;
}
