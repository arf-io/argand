import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, loadArgand } from "../dist/index.js";

// Expectations ported from caps(), slots() and piles() in tests/consumer/deposits.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const v = (x, y, z) => ({ x, y, z });
const triangle = { vertices: [v(0, 0, 0), v(1, 0, 0), v(0, 0, 1)], color: [1, 2, 3, 255] };

test("deposits are kept individually, then merge into tiles by key, kind and normal, and expire", async () => {
  const sdk = await loadArgand(wasm);
  const store = sdk.createDeposits({ capacity: 4, tileCapacity: 2 });
  try {
    const rules = { maxIndividual: 1, maxTiles: 1, overflow: "mergeToTile", retentionUs: 1000n, fadeUs: 400n };
    store.setRules(1, rules);
    assert.equal(store.rules(1).overflow, "mergeToTile");
    let leaf = { id: 1n, surface: 1, group: 7, kind: 9n, normal: v(0, 1, 0) };
    assert.deepEqual(store.add(leaf, 10n, triangle), { outcome: "stored", slot: 0 });
    leaf = { ...leaf, id: 2n };
    assert.deepEqual(store.add(leaf, 20n, triangle), { outcome: "tiled", slot: 0 });
    assert.deepEqual(store.add(leaf, 30n, triangle), { outcome: "merged", slot: 0 });
    assert.equal(store.add({ ...leaf, kind: 3n }, 40n, triangle).outcome, "rejected");
    assert.equal(store.add({ ...leaf, normal: v(0, 0, 1) }, 40n, triangle).outcome, "rejected");
    assert.equal(store.add({ ...leaf, key: [5n] }, 40n, triangle).outcome, "rejected");
    const tile = store.tile(0);
    assert.deepEqual([tile.count, tile.mass, tile.atUs, tile.openedUs, tile.group], [2, 2, 30n, 20n, 7]);
    assert.deepEqual([tile.shape.vertices.length, tile.shape.color[2], tile.first.id, tile.first.atUs], [3, 3, 2n, 20n]);
    assert.deepEqual(store.count(1), { held: 1, tiles: 1 });
    assert.ok(Math.abs(sdk.depositFade(rules, 10n, 710n) - 0.75) < 1e-15);
    assert.equal(sdk.depositFade(rules, 10n, 1010n), 0);
    assert.equal(sdk.depositFade({ retentionUs: 1000n }, 10n, 1009n), 1);
    store.advance(1010n);
    assert.equal(store.get(0), undefined);
    assert.ok(store.tile(0));
    store.advance(1030n);
    assert.equal(store.tile(0), undefined);
    assert.equal(store.add({ ...leaf, surface: 2 }, 40n, triangle).outcome, "rejected");
    assert.throws(() => store.setRules(256, rules), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => store.add({ ...leaf, position: v(NaN, 0, 0) }, 40n, triangle), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => store.add(leaf, 40n, { vertices: [v(0, 0, 0), v(1, 0, 0)] }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => store.get(4), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    assert.throws(() => sdk.createDeposits({ capacity: 4097 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  } finally {
    store.close();
  }
});

test("the lowest free slot is reused and caps count per surface", async () => {
  const sdk = await loadArgand(wasm);
  const store = sdk.createDeposits({ capacity: 4, tileCapacity: 2 });
  try {
    store.setRules(0, { maxIndividual: 3 });
    store.setRules(1, { maxIndividual: 1 });
    for (let i = 0; i < 3; i++) assert.deepEqual(store.add({ id: BigInt(i), surface: 0 }, 0n), { outcome: "stored", slot: i });
    assert.deepEqual(store.add({ id: 9n, surface: 1 }, 0n), { outcome: "stored", slot: 3 });
    store.remove(1);
    assert.throws(() => store.remove(1), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    assert.equal(store.add({ id: 10n, surface: 1 }, 0n).outcome, "rejected");
    assert.deepEqual(store.add({ id: 11n, surface: 0 }, 0n), { outcome: "stored", slot: 1 });
    assert.deepEqual(store.capacity, { deposits: 4, tiles: 2 });
  } finally {
    store.close();
  }
});

test("piles merge by cell, mix their color by mass, release on take and report expiry to a host hook", async () => {
  const sdk = await loadArgand(wasm);
  const seen = { tiles: 0, deposits: 0, last: -1 };
  let fail = false;
  const live = sdk.raw.liveCallbacks;
  const store = sdk.createDeposits({ capacity: 2, tileCapacity: 2, expired(slot, entry) {
    seen.tiles += entry.tile ? 1 : 0;
    seen.deposits += entry.deposit ? 1 : 0;
    seen.last = slot;
    if (fail) throw new Error("keep it");
  } });
  try {
    store.setRules(0, { maxTiles: 2, overflow: "mergeToTile", retentionUs: 100n, normalAgreement: -2, tileColor: "massMean" });
    assert.deepEqual(store.add({ key: [18n, 3n], mass: 1, color: [10, 0, 100, 255] }, 50n), { outcome: "tiled", slot: 0 });
    assert.deepEqual(store.add({ key: [18n, 3n], mass: 3, color: [20, 255, 0, 255], normal: v(0, 0, 1) }, 60n),
      { outcome: "merged", slot: 0 });
    const tile = store.tile(0);
    assert.deepEqual([tile.mass, tile.count, tile.shape.color], [4, 2, [18, 191, 25, 255]]);
    store.take(0, 1);
    assert.deepEqual([store.tile(0).mass, store.tile(0).count, store.tile(0).released], [2, 1, 1n]);
    assert.throws(() => store.take(0, 2), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    store.advance(159n);
    assert.equal(seen.tiles, 0);
    fail = true;
    assert.throws(() => store.advance(160n), error => error instanceof CallError
      && error.native?.nativeName === "ARGAND_RESULT_CALLBACK_FAILED" && error.callbacks[0].phase === "depositExpired");
    assert.ok(store.tile(0));
    assert.equal(seen.tiles, 1);
    fail = false;
    store.advance(160n);
    assert.equal(store.tile(0), undefined);
    assert.deepEqual(seen, { tiles: 2, deposits: 0, last: 0 });
  } finally {
    store.close();
  }
  assert.equal(sdk.raw.liveCallbacks, live);
});
