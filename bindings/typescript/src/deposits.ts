import type { CallbackFailure, Color, Vec3 } from "./index.js";
import type { RawAPI, RawArena, RawCallbacks } from "./raw.js";
import { packedColor, pointerSlot, readRGBA, setNativeField, toU32, toU64 } from "./native.js";
import { field, readVector, writeVector } from "./spatial.js";

/* The one deposit store (<argand/deposit.h>): matter that settled on a
 * floor, on surface triangles or in cells. */

export interface DepositRules {
  /** Deposits kept individually per surface. */
  readonly maxIndividual?: number;
  readonly maxTiles?: number;
  /** Past maxIndividual, merge into tiles or reject. */
  readonly overflow?: "reject" | "mergeToTile";
  readonly retentionUs?: bigint;
  readonly fadeUs?: bigint;
  /** Normals merge when their dot exceeds this; zero selects 0.999999, below -1 any normal. */
  readonly normalAgreement?: number;
  readonly tileColor?: "first" | "massMean";
}

export interface Deposit {
  readonly id?: bigint;
  /** 0 to 255: the caller's receiver. */
  readonly surface?: number;
  readonly group?: number;
  /** Tiles merge equal keys: a triangle, a floor cell. */
  readonly key?: readonly [bigint?, bigint?, bigint?, bigint?];
  readonly kind?: bigint;
  readonly position?: Vec3;
  readonly normal?: Vec3;
  readonly size?: number;
  readonly angle?: number;
  /** Zero counts one. */
  readonly mass?: number;
  readonly color?: Color;
  readonly user?: bigint;
}

/** A stored deposit, with the clock the store set. */
export interface StoredDeposit extends Required<Omit<Deposit, "key">> {
  readonly key: readonly [bigint, bigint, bigint, bigint];
  readonly atUs: bigint;
}

/** What a newly opened tile looks like: a triangle, or a quad drawn as (0, 1, 2) and (0, 2, 3). */
export interface DepositShape {
  readonly vertices: readonly Vec3[];
  readonly color?: Color;
  readonly user?: bigint;
}

export interface DepositTile {
  readonly surface: number;
  readonly group: number;
  readonly key: readonly [bigint, bigint, bigint, bigint];
  readonly kind: bigint;
  readonly normal: Vec3;
  readonly shape: Required<DepositShape>;
  readonly count: number;
  readonly mass: number;
  readonly released: bigint;
  readonly openedUs: bigint;
  readonly atUs: bigint;
  readonly first: StoredDeposit;
}

export interface DepositsOptions {
  /** Zero or omission selects 512 deposits and 256 tiles. */
  readonly capacity?: number;
  readonly tileCapacity?: number;
  /** The most either capacity may be; zero or omission: 4096. */
  readonly maxCapacity?: number;
  /** Sees each entry retention removes, before it goes. A thrown cause stops the advance. */
  expired?(slot: number, entry: { readonly deposit?: StoredDeposit; readonly tile?: DepositTile }): void;
}

export interface Deposits {
  setRules(surface: number, rules: DepositRules): void;
  rules(surface: number): Required<DepositRules>;
  add(deposit: Deposit, now: bigint, shape?: DepositShape): { readonly outcome: "stored" | "merged" | "tiled" | "rejected"; readonly slot?: number };
  /** Remove the entries whose retention has run out by now. */
  advance(now: bigint): void;
  readonly capacity: { readonly deposits: number; readonly tiles: number };
  count(surface: number): { readonly held: number; readonly tiles: number };
  get(slot: number): StoredDeposit | undefined;
  tile(slot: number): DepositTile | undefined;
  remove(slot: number): void;
  /** Take count deposits out of a tile. */
  take(tileSlot: number, count: number): void;
  close(): void;
}

export interface DepositStores {
  createDeposits(options?: DepositsOptions): Deposits;
  /** Opacity of an entry whose clock reads atUs under rules. */
  depositFade(rules: DepositRules, atUs: bigint, now: bigint): number;
}

type Failure = (code: number) => Error;
type CallError = (native: Error | null, failures: readonly CallbackFailure[]) => Error;
const outcomes = ["stored", "merged", "tiled", "rejected"] as const;

function choice(names: readonly string[], value: string | undefined, failure: Failure): number {
  if (value === undefined) return 0;
  const index = names.indexOf(value);
  if (index < 0) throw failure(1);
  return index;
}

function writeRules(arena: RawArena, address: number, rules: DepositRules, failure: Failure): void {
  const type = "ArgandDepositRules";
  setNativeField(arena, address, type, "max_individual", toU32(rules.maxIndividual ?? 0));
  setNativeField(arena, address, type, "max_tiles", toU32(rules.maxTiles ?? 0));
  setNativeField(arena, address, type, "overflow", choice(["reject", "mergeToTile"], rules.overflow, failure));
  setNativeField(arena, address, type, "retention_us", toU64(rules.retentionUs ?? 0n));
  setNativeField(arena, address, type, "fade_us", toU64(rules.fadeUs ?? 0n));
  arena.setFloat64(field(arena, address, type, "normal_agreement"), rules.normalAgreement ?? 0);
  setNativeField(arena, address, type, "tile_color", choice(["first", "massMean"], rules.tileColor, failure));
}

function writeKey(arena: RawArena, address: number, key: Deposit["key"]): void {
  for (let i = 0; i < 4; i++) arena.setUnsigned(address + i * 8, 8, BigInt.asUintN(64, key?.[i] ?? 0n));
}

function readKey(arena: RawArena, address: number): [bigint, bigint, bigint, bigint] {
  return [0, 1, 2, 3].map(i => BigInt.asIntN(64, arena.unsigned(address + i * 8, 8))) as [bigint, bigint, bigint, bigint];
}

function writeDeposit(arena: RawArena, address: number, deposit: Deposit): void {
  const type = "ArgandDeposit";
  setNativeField(arena, address, type, "id", toU64(deposit.id ?? 0n));
  setNativeField(arena, address, type, "surface", toU32(deposit.surface ?? 0));
  setNativeField(arena, address, type, "group", toU32(deposit.group ?? 0));
  writeKey(arena, field(arena, address, type, "key"), deposit.key);
  setNativeField(arena, address, type, "kind", toU64(deposit.kind ?? 0n));
  if (deposit.position) writeVector(arena, field(arena, address, type, "position"), deposit.position);
  if (deposit.normal) writeVector(arena, field(arena, address, type, "normal"), deposit.normal);
  arena.setFloat64(field(arena, address, type, "size"), deposit.size ?? 0);
  arena.setFloat64(field(arena, address, type, "angle"), deposit.angle ?? 0);
  arena.setFloat64(field(arena, address, type, "mass"), deposit.mass ?? 0);
  if (deposit.color) setNativeField(arena, address, type, "color", packedColor(deposit.color));
  setNativeField(arena, address, type, "user", toU64(deposit.user ?? 0n));
}

function readDeposit(arena: RawArena, address: number): StoredDeposit {
  const type = "ArgandDeposit", wide = (name: string) => arena.unsigned(field(arena, address, type, name), 8);
  const word = (name: string) => Number(arena.unsigned(field(arena, address, type, name), 4));
  const real = (name: string) => arena.float64(field(arena, address, type, name));
  return { id: wide("id"), surface: word("surface"), group: word("group"), key: readKey(arena, field(arena, address, type, "key")),
    kind: wide("kind"), position: readVector(arena, field(arena, address, type, "position")),
    normal: readVector(arena, field(arena, address, type, "normal")), size: real("size"), angle: real("angle"),
    mass: real("mass"), color: readRGBA(arena, field(arena, address, type, "color")), user: wide("user"), atUs: wide("at_us") };
}

function writeShape(arena: RawArena, address: number, shape: DepositShape, failure: Failure): void {
  const type = "ArgandDepositShape", vertices = field(arena, address, type, "vertices"), size = arena.api.size("ArgandVec3");
  if (shape.vertices.length > 4) throw failure(1);
  shape.vertices.forEach((vertex, index) => writeVector(arena, vertices + index * size, vertex));
  setNativeField(arena, address, type, "vertex_count", shape.vertices.length);
  if (shape.color) setNativeField(arena, address, type, "color", packedColor(shape.color));
  setNativeField(arena, address, type, "user", toU64(shape.user ?? 0n));
}

function readTile(arena: RawArena, address: number): DepositTile {
  const type = "ArgandDepositTile", wide = (name: string) => arena.unsigned(field(arena, address, type, name), 8);
  const word = (name: string) => Number(arena.unsigned(field(arena, address, type, name), 4));
  const shape = field(arena, address, type, "shape"), shapeType = "ArgandDepositShape";
  const count = Number(arena.unsigned(field(arena, shape, shapeType, "vertex_count"), 4)), size = arena.api.size("ArgandVec3");
  return { surface: word("surface"), group: word("group"), key: readKey(arena, field(arena, address, type, "key")),
    kind: wide("kind"), normal: readVector(arena, field(arena, address, type, "normal")),
    shape: { vertices: Array.from({ length: count }, (_, i) => readVector(arena, field(arena, shape, shapeType, "vertices") + i * size)),
      color: readRGBA(arena, field(arena, shape, shapeType, "color")), user: arena.unsigned(field(arena, shape, shapeType, "user"), 8) },
    count: word("count"), mass: arena.float64(field(arena, address, type, "mass")), released: wide("released"),
    openedUs: wide("opened_us"), atUs: wide("at_us"), first: readDeposit(arena, field(arena, address, type, "first")) };
}

function sizeSlot(arena: RawArena, value: number): number {
  const out = arena.value("size_t");
  arena.setUnsigned(out, arena.api.size("size_t"), BigInt(toU32(value)));
  return out;
}

function timeSlot(arena: RawArena, value: bigint): number {
  const out = arena.value("ArgandTimeUs");
  arena.setUnsigned(out, 8, toU64(value));
  return out;
}

export function depositBindings(raw: RawAPI, failure: Failure, callError: CallError): DepositStores {
  return Object.freeze({
    createDeposits(options: DepositsOptions = {}): Deposits {
      const failures: CallbackFailure[] = [];
      const expired = options.expired;
      const hook: RawCallbacks | undefined = expired ? raw.callbacks({
        "ArgandDepositsOptions.expired": frame => {
          const arena = frame.arena;
          const slot = Number(arena.unsigned(frame.argument(0), arena.api.size("size_t")));
          const deposit = arena.pointer(frame.argument(1)), tile = arena.pointer(frame.argument(2));
          try {
            expired.call(options, slot, deposit ? { deposit: readDeposit(arena, deposit) } : { tile: readTile(arena, tile) });
          } catch (cause) {
            failures.push({ phase: "depositExpired", cause });
            const status = arena.value("ArgandResult");
            arena.setUnsigned(status, arena.api.size("ArgandResult"), 9n);
            return frame.returnValue(status);
          }
          return undefined;
        },
      }) : undefined;
      let handle: number;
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
      } catch (cause) {
        hook?.close();
        throw cause;
      }
      const use = <T>(call: (arena: RawArena, store: number) => T): T => raw.withArena(arena => {
        if (!handle) throw failure(5);
        try {
          return call(arena, pointerSlot(arena, handle));
        } catch (cause) {
          const causes = failures.splice(0);
          if (causes.length) throw callError(cause instanceof Error ? cause : null, causes);
          throw cause;
        }
      });
      const used = (arena: RawArena, flag: number) => arena.unsigned(flag, arena.api.size("_Bool")) !== 0n;
      return Object.freeze<Deposits>({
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
          const word = (name: string) => Number(arena.unsigned(field(arena, out, type, name), 4));
          return { maxIndividual: word("max_individual"), maxTiles: word("max_tiles"),
            overflow: (["reject", "mergeToTile"] as const)[word("overflow")],
            retentionUs: arena.unsigned(field(arena, out, type, "retention_us"), 8),
            fadeUs: arena.unsigned(field(arena, out, type, "fade_us"), 8),
            normalAgreement: arena.float64(field(arena, out, type, "normal_agreement")),
            tileColor: (["first", "massMean"] as const)[word("tile_color")] };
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
          arena.result("argand_deposits_add", store, pointerSlot(arena, native), shapeSlot, timeSlot(arena, now),
            pointerSlot(arena, outcome), pointerSlot(arena, slot));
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
          if (!handle) return;
          const native = handle;
          handle = 0;
          raw.withArena(arena => arena.call("argand_deposits_destroy", pointerSlot(arena, native)));
          hook?.close();
        },
      });
    },
    depositFade: (rules: DepositRules, atUs: bigint, now: bigint) => raw.withArena(arena => {
      const native = arena.value("ArgandDepositRules"), out = arena.value("double");
      writeRules(arena, native, rules, failure);
      arena.result("argand_deposits_fade", pointerSlot(arena, native), timeSlot(arena, atUs), timeSlot(arena, now), pointerSlot(arena, out));
      return arena.float64(out);
    }),
  });
}
