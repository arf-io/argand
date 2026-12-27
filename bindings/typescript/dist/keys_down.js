import { nativeField, setNativeField, toU64 } from "./native.js";
import { readTruth } from "./clipboard.js";
/** The keys that are down, the oldest first. */
export class KeysDown {
    keys;
    constructor(keys) {
        this.keys = keys;
    }
    get size() { return this.keys.length; }
    /** Whether a key is down, by what it types. */
    has(code) { return this.keys.some(key => key.code === code); }
    /** Whether a key is down, by where it is. A key whose place nobody said is where it types. */
    hasPlace(place) { return this.keys.some(key => (key.place || key.code) === place); }
}
export const noKeysDown = new KeysDown([]);
export function readKeysDown(arena, address) {
    const keys = nativeField(arena, address, "ArgandKeysView", "keys"), type = "ArgandHeldKey", size = arena.api.size(type);
    const since = arena.api.field(type, "since");
    return new KeysDown(Array.from({ length: nativeField(arena, address, "ArgandKeysView", "count") }, (_, i) => {
        const key = keys + i * size;
        return { code: nativeField(arena, key, type, "key"), place: nativeField(arena, key, type, "place"),
            since: arena.unsigned(key + since.offset, since.size) };
    }));
}
export function readKeyHold(arena, address) {
    const at = (name) => arena.api.field("ArgandKeyHold", name);
    const time = (name) => arena.unsigned(address + at(name).offset, at(name).size);
    return { repeats: readTruth(arena, address + at("repeats").offset), first: time("first_us"), next: time("next_us") };
}
export function keyHoldValue(arena, hold) {
    const type = "ArgandKeyHold", address = arena.value(type);
    setNativeField(arena, address, type, "repeats", hold.repeats ? 1 : 0);
    setNativeField(arena, address, type, "first_us", toU64(hold.first ?? 0n));
    setNativeField(arena, address, type, "next_us", toU64(hold.next ?? 0n));
    return address;
}
