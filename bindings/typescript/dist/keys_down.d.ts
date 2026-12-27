import type { RawArena } from "./raw.js";
/** A key that is down. `place` is where it is: the key that is there on a US keyboard, in lower case; 0 when the host
 * does not know. */
export interface HeldKey {
    readonly code: number;
    readonly place: number;
    readonly since: bigint;
}
/** The keys that are down, the oldest first. */
export declare class KeysDown {
    readonly keys: readonly HeldKey[];
    constructor(keys: readonly HeldKey[]);
    get size(): number;
    /** Whether a key is down, by what it types. */
    has(code: number): boolean;
    /** Whether a key is down, by where it is. A key whose place nobody said is where it types. */
    hasPlace(place: number): boolean;
}
export declare const noKeysDown: KeysDown;
/** For a host that has no releases: a key counts as let go when its repeats stop. A keyboard repeats only the key that
 * was pressed last. */
export interface KeyHold {
    readonly repeats: boolean;
    /** How long the first repeat may take, in microseconds; 0: 700 ms, */
    readonly first?: bigint;
    /** and each one after it; 0: 150 ms. */
    readonly next?: bigint;
}
export declare function readKeysDown(arena: RawArena, address: number): KeysDown;
export declare function readKeyHold(arena: RawArena, address: number): Required<KeyHold>;
export declare function keyHoldValue(arena: RawArena, hold: KeyHold): number;
