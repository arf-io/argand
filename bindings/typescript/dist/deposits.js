import { packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64 } from "./native.js";
import { field, readVector, writeVector } from "./spatial.js";
const outcomes = ["stored", "merged", "tiled", "rejected"];
function choice(names, value, failure) {
    if (value === undefined)
        return 0;
    const index = names.indexOf(value);
    if (index < 0)
        throw failure(1);
    return index;
}
function writeRules(arena, address, rules, failure) {
    const type = "ArgandDepositRules";
    setNativeField(arena, address, type, "max_individual", toU32(rules.maxIndividual ?? 0));
    setNativeField(arena, address, type, "max_tiles", toU32(rules.maxTiles ?? 0));
    setNativeField(arena, address, type, "overflow", choice(["reject", "mergeToTile"], rules.overflow, failure));
    setNativeField(arena, address, type, "retention_us", toU64(rules.retentionUs ?? 0n));
    setNativeField(arena, address, type, "fade_us", toU64(rules.fadeUs ?? 0n));
    arena.setFloat64(field(arena, address, type, "normal_agreement"), rules.normalAgreement ?? 0);
    setNativeField(arena, address, type, "tile_color", choice(["first", "massMean"], rules.tileColor, failure));
}
function writeKey(arena, address, key) {
    for (let i = 0; i < 4; i++)
        arena.setUnsigned(address + i * 8, 8, BigInt.asUintN(64, key?.[i] ?? 0n));
}
function readKey(arena, address) {
    return [0, 1, 2, 3].map(i => BigInt.asIntN(64, arena.unsigned(address + i * 8, 8)));
}
function writeDeposit(arena, address, deposit) {
    const type = "ArgandDeposit";
    setNativeField(arena, address, type, "id", toU64(deposit.id ?? 0n));
    setNativeField(arena, address, type, "surface", toU32(deposit.surface ?? 0));
    setNativeField(arena, address, type, "group", toU32(deposit.group ?? 0));
    writeKey(arena, field(arena, address, type, "key"), deposit.key);
    setNativeField(arena, address, type, "kind", toU64(deposit.kind ?? 0n));
    if (deposit.position)
        writeVector(arena, field(arena, address, type, "position"), deposit.position);
    if (deposit.normal)
        writeVector(arena, field(arena, address, type, "normal"), deposit.normal);
    arena.setFloat64(field(arena, address, type, "size"), deposit.size ?? 0);
    arena.setFloat64(field(arena, address, type, "angle"), deposit.angle ?? 0);
    arena.setFloat64(field(arena, address, type, "mass"), deposit.mass ?? 0);
    if (deposit.color)
        setNativeField(arena, address, type, "color", packedColor(deposit.color));
    setNativeField(arena, address, type, "user", toU64(deposit.user ?? 0n));
}
function readDeposit(arena, address) {
    const type = "ArgandDeposit", wide = (name) => arena.unsigned(field(arena, address, type, name), 8);
    const word = (name) => Number(arena.unsigned(field(arena, address, type, name), 4));
    const real = (name) => arena.float64(field(arena, address, type, name));
    return { id: wide("id"), surface: word("surface"), group: word("group"), key: readKey(arena, field(arena, address, type, "key")),
        kind: wide("kind"), position: readVector(arena, field(arena, address, type, "position")),
        normal: readVector(arena, field(arena, address, type, "normal")), size: real("size"), angle: real("angle"),
        mass: real("mass"), color: readRGBA(arena, field(arena, address, type, "color")), user: wide("user"), atUs: wide("at_us") };
}
function writeShape(arena, address, shape, failure) {
    const type = "ArgandDepositShape", vertices = field(arena, address, type, "vertices"), size = arena.api.size("ArgandVec3");
    if (shape.vertices.length > 4)
        throw failure(1);
    shape.vertices.forEach((vertex, index) => writeVector(arena, vertices + index * size, vertex));
    setNativeField(arena, address, type, "vertex_count", shape.vertices.length);
    if (shape.color)
        setNativeField(arena, address, type, "color", packedColor(shape.color));
    setNativeField(arena, address, type, "user", toU64(shape.user ?? 0n));
}
function readTile(arena, address) {
    const type = "ArgandDepositTile", wide = (name) => arena.unsigned(field(arena, address, type, name), 8);
    const word = (name) => Number(arena.unsigned(field(arena, address, type, name), 4));
    const shape = field(arena, address, type, "shape"), shapeType = "ArgandDepositShape";
    const count = Number(arena.unsigned(field(arena, shape, shapeType, "vertex_count"), 4)), size = arena.api.size("ArgandVec3");
    return { surface: word("surface"), group: word("group"), key: readKey(arena, field(arena, address, type, "key")),
        kind: wide("kind"), normal: readVector(arena, field(arena, address, type, "normal")),
        shape: { vertices: Array.from({ length: count }, (_, i) => readVector(arena, field(arena, shape, shapeType, "vertices") + i * size)),
            color: readRGBA(arena, field(arena, shape, shapeType, "color")), user: arena.unsigned(field(arena, shape, shapeType, "user"), 8) },
        count: word("count"), mass: arena.float64(field(arena, address, type, "mass")), released: wide("released"),
        openedUs: wide("opened_us"), atUs: wide("at_us"), first: readDeposit(arena, field(arena, address, type, "first")) };
}
function sizeSlot(arena, value) {
    const out = arena.value("size_t");
    arena.setUnsigned(out, arena.api.size("size_t"), BigInt(toU32(value)));
    return out;
}
function timeSlot(arena, value) {
    const out = arena.value("ArgandTimeUs");
    arena.setUnsigned(out, 8, toU64(value));
    return out;
}
export function depositBindings(raw, failure, callError) {
    return Object.freeze({
        createDeposits(options = {}) {
            const failures = [];
            const expired = options.expired;
            const hook = expired ? raw.callbacks({
                "ArgandDepositsOptions.expired": frame => {
                    const arena = frame.arena;
                    const slot = Number(arena.unsigned(frame.argument(0), arena.api.size("size_t")));
                    const deposit = arena.pointer(frame.argument(1)), tile = arena.pointer(frame.argument(2));
                    try {
                        expired.call(options, slot, deposit ? { deposit: readDeposit(arena, deposit) } : { tile: readTile(arena, tile) });
                    }
                    catch (cause) {
                        failures.push({ phase: "depositExpired", cause });
                        const status = arena.value("ArgandResult");
                        arena.setUnsigned(status, arena.api.size("ArgandResult"), 9n);
                        return frame.returnValue(status);
                    }
                    return undefined;
                },
            }) : undefined;
            let handle;
            try {
                handle = raw.withArena(arena => {
                    const type = "ArgandDepositsOptions", settings = arena.value(type), out = arena.value("pointer");
                    setNativeField(arena, settings, type, "capacity", toU32(options.capacity ?? 0));
                    setNativeField(arena, settings, type, "tile_capacity", toU32(options.tileCapacity ?? 0));
                    setNativeField(arena, settings, type, "max_capacity", toU32(options.maxCapacity ?? 0));
                    if (hook) {
                        setNativeField(arena, settings, type, "expired", hook.function("ArgandDepositsOptions.expired"));
                        setNativeField(arena, settings, type, "user", hook.context);
                    }
                    arena.result("argand_deposits_create", pointerSlot(arena, 0), pointerSlot(arena, settings), pointerSlot(arena, out));
                    return arena.pointer(out);
                });
            }
            catch (cause) {
                hook?.close();
                throw cause;
            }
            const use = (call) => raw.withArena(arena => {
                if (!handle)
                    throw failure(5);
                try {
                    return call(arena, pointerSlot(arena, handle));
                }
                catch (cause) {
                    const causes = failures.splice(0);
                    if (causes.length)
                        throw callError(cause instanceof Error ? cause : null, causes);
                    throw cause;
                }
            });
            const used = (arena, flag) => arena.unsigned(flag, arena.api.size("_Bool")) !== 0n;
            return Object.freeze({
                setRules: (surface, rules) => use((arena, store) => {
                    const native = arena.value("ArgandDepositRules");
                    writeRules(arena, native, rules, failure);
                    const index = arena.value("uint32_t");
                    arena.setUnsigned(index, 4, BigInt(toU32(surface)));
                    arena.result("argand_deposits_set_rules", store, index, pointerSlot(arena, native));
                }),
                rules: surface => use((arena, store) => {
                    const type = "ArgandDepositRules", out = arena.value(type), index = arena.value("uint32_t");
                    arena.setUnsigned(index, 4, BigInt(toU32(surface)));
                    arena.result("argand_deposits_rules", store, index, pointerSlot(arena, out));
                    const word = (name) => Number(arena.unsigned(field(arena, out, type, name), 4));
                    return { maxIndividual: word("max_individual"), maxTiles: word("max_tiles"),
                        overflow: ["reject", "mergeToTile"][word("overflow")],
                        retentionUs: arena.unsigned(field(arena, out, type, "retention_us"), 8),
                        fadeUs: arena.unsigned(field(arena, out, type, "fade_us"), 8),
                        normalAgreement: arena.float64(field(arena, out, type, "normal_agreement")),
                        tileColor: ["first", "massMean"][word("tile_color")] };
                }),
                add: (deposit, now, shape) => use((arena, store) => {
                    const native = arena.value("ArgandDeposit");
                    writeDeposit(arena, native, deposit);
                    let shapeSlot = pointerSlot(arena, 0);
                    if (shape) {
                        const record = arena.value("ArgandDepositShape");
                        writeShape(arena, record, shape, failure);
                        shapeSlot = pointerSlot(arena, record);
                    }
                    const outcome = arena.value("ArgandDepositOutcome"), slot = arena.value("size_t");
                    arena.result("argand_deposits_add", store, pointerSlot(arena, native), shapeSlot, timeSlot(arena, now), pointerSlot(arena, outcome), pointerSlot(arena, slot));
                    const result = outcomes[Number(arena.unsigned(outcome, arena.api.size("ArgandDepositOutcome")))];
                    return result === "rejected" ? { outcome: result }
                        : { outcome: result, slot: Number(arena.unsigned(slot, arena.api.size("size_t"))) };
                }),
                advance: now => use((arena, store) => arena.result("argand_deposits_advance", store, timeSlot(arena, now))),
                get capacity() {
                    return use((arena, store) => {
                        const deposits = arena.value("size_t"), tiles = arena.value("size_t");
                        arena.result("argand_deposits_capacity", store, pointerSlot(arena, deposits), pointerSlot(arena, tiles));
                        const size = arena.api.size("size_t");
                        return { deposits: Number(arena.unsigned(deposits, size)), tiles: Number(arena.unsigned(tiles, size)) };
                    });
                },
                count: surface => use((arena, store) => {
                    const held = arena.value("size_t"), tiles = arena.value("size_t"), index = arena.value("uint32_t");
                    arena.setUnsigned(index, 4, BigInt(toU32(surface)));
                    arena.result("argand_deposits_count", store, index, pointerSlot(arena, held), pointerSlot(arena, tiles));
                    const size = arena.api.size("size_t");
                    return { held: Number(arena.unsigned(held, size)), tiles: Number(arena.unsigned(tiles, size)) };
                }),
                get: slot => use((arena, store) => {
                    const flag = arena.value("_Bool"), out = arena.value("ArgandDeposit");
                    arena.result("argand_deposits_get", store, sizeSlot(arena, slot), pointerSlot(arena, flag), pointerSlot(arena, out));
                    return used(arena, flag) ? readDeposit(arena, out) : undefined;
                }),
                tile: slot => use((arena, store) => {
                    const flag = arena.value("_Bool"), out = arena.value("ArgandDepositTile");
                    arena.result("argand_deposits_tile", store, sizeSlot(arena, slot), pointerSlot(arena, flag), pointerSlot(arena, out));
                    return used(arena, flag) ? readTile(arena, out) : undefined;
                }),
                remove: slot => use((arena, store) => arena.result("argand_deposits_remove", store, sizeSlot(arena, slot))),
                take: (slot, count) => use((arena, store) => {
                    const amount = arena.value("uint32_t");
                    arena.setUnsigned(amount, 4, BigInt(toU32(count)));
                    arena.result("argand_deposits_take", store, sizeSlot(arena, slot), amount);
                }),
                close() {
                    if (!handle)
                        return;
                    const native = handle;
                    handle = 0;
                    raw.withArena(arena => arena.call("argand_deposits_destroy", pointerSlot(arena, native)));
                    hook?.close();
                },
            });
        },
        depositFade: (rules, atUs, now) => raw.withArena(arena => {
            const native = arena.value("ArgandDepositRules"), out = arena.value("double");
            writeRules(arena, native, rules, failure);
            arena.result("argand_deposits_fade", pointerSlot(arena, native), timeSlot(arena, atUs), timeSlot(arena, now), pointerSlot(arena, out));
            return arena.float64(out);
        }),
    });
}
