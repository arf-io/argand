import type { CallbackFailure, Color, Vec3 } from "./index.js";
import type { RawAPI } from "./raw.js";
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
    expired?(slot: number, entry: {
        readonly deposit?: StoredDeposit;
        readonly tile?: DepositTile;
    }): void;
}
export interface Deposits {
    setRules(surface: number, rules: DepositRules): void;
    rules(surface: number): Required<DepositRules>;
    add(deposit: Deposit, now: bigint, shape?: DepositShape): {
        readonly outcome: "stored" | "merged" | "tiled" | "rejected";
        readonly slot?: number;
    };
    /** Remove the entries whose retention has run out by now. */
    advance(now: bigint): void;
    readonly capacity: {
        readonly deposits: number;
        readonly tiles: number;
    };
    count(surface: number): {
        readonly held: number;
        readonly tiles: number;
    };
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
export declare function depositBindings(raw: RawAPI, failure: Failure, callError: CallError): DepositStores;
export {};
