import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from mixing() and painting() in tests/consumer/cell_layer.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const rgb = value => [value >> 16 & 255, value >> 8 & 255, value & 255, 255];

test("the shared mix and flatten rules part where the C rules do", async () => {
  const sdk = await loadArgand(wasm);
  assert.equal(sdk.mixRgba(rgb(0), rgb(0x030303), 0.5, { rounding: "weighted" })[0], 2);
  assert.equal(sdk.mixRgba(rgb(0), rgb(0xffffff), 2, { rounding: "nearest" })[0], 255);
  const half = { foreground: rgb(0x204060), background: rgb(0) };
  assert.deepEqual(sdk.flattenGlyph("▀", half, { rounding: "weighted", flatten: "halfBlocks" }), rgb(0x102030));
  assert.deepEqual(sdk.flattenGlyph("▀", half, { flatten: "background" }), rgb(0));
  const lit = { foreground: rgb(0x808080), background: rgb(0) };
  assert.deepEqual(sdk.flattenGlyph("⣿", lit, { rounding: "nearest", flatten: "coverage" }), rgb(0x808080));
  assert.deepEqual(sdk.flattenGlyph("⣿", lit, { rounding: "weighted", flatten: "halfBlocks" }), rgb(0));
});

test("a cell layer stamps glyphs, accumulates braille dots and lines, tints and composites", async () => {
  const sdk = await loadArgand(wasm);
  const layer = sdk.createCellLayer({ columns: 6, rows: 3 });
  const tile = sdk.createCellLayer({ columns: 3, rows: 1 });
  try {
    assert.deepEqual(layer.size, { columns: 6, rows: 3 });
    layer.fill({ glyph: " ", foreground: rgb(0x111111), background: rgb(0x101010) });
    layer.set({ x: 1, y: 1 }, { glyph: "▀", foreground: rgb(0x204060), background: rgb(0) });
    layer.glyph({ x: 1, y: 1 }, "*", rgb(0xffffff), 0.5);
    assert.deepEqual(layer.get({ x: 1, y: 1 }), { glyph: "*", foreground: rgb(0x889098), background: rgb(0x102030) });
    layer.glyph({ x: -1, y: 9 }, "*", rgb(0xffffff), 1);
    layer.dot({ x: 0, y: 0 }, rgb(0xff0000), 1);
    layer.dot({ x: 1, y: 3 }, rgb(0x0000ff), 1);
    assert.deepEqual(layer.get({ x: 0, y: 0 }), { glyph: "⢁", foreground: rgb(0x0000ff), background: rgb(0x101010) });
    layer.line({ x: 0, y: 1 }, { x: 5.5, y: 1 }, rgb(0x00ff00), 1);
    for (let x = 2; x < 6; x++) assert.equal(layer.get({ x, y: 1 }).glyph, "⠉");
    layer.line({ x: -9, y: -9 }, { x: -5, y: -1 }, rgb(0x00ff00), 1);
    layer.line({ x: -2, y: 2.25 }, { x: 20, y: 2.25 }, rgb(0x00ff00), 1);
    assert.equal(layer.get({ x: 0, y: 2 }).glyph, "⠒");
    assert.equal(layer.get({ x: 5, y: 2 }).glyph, "⠒");
    layer.tint({ x: 4, y: 0 }, rgb(0xffffff), 1);
    assert.deepEqual(layer.get({ x: 4, y: 0 }).background, rgb(0xffffff));
    assert.throws(() => layer.line({ x: 0, y: 0 }, { x: NaN, y: 1 }, rgb(0), 1), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });

    tile.tint({ x: 0, y: 0 }, rgb(0x646464), 1);
    tile.glyph({ x: 2, y: 0 }, "+", rgb(0xc8c8c8), 1);
    layer.fill({ glyph: " ", foreground: rgb(0), background: rgb(0) });
    layer.composite(tile, { origin: { x: 2.6, y: 0.2 }, pivot: { x: 1, y: 0 }, backgroundWeight: 0.5 });
    assert.deepEqual(layer.get({ x: 2, y: 0 }).background, rgb(0x323232));
    assert.equal(layer.get({ x: 3, y: 0 }).glyph, " ");
    assert.deepEqual(layer.get({ x: 4, y: 0 }), { glyph: "+", foreground: rgb(0xc8c8c8), background: rgb(0) });
  } finally {
    tile.close();
    layer.close();
  }
  assert.throws(() => layer.size, { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
});

test("host mix and classify callbacks replace the rounding and the flatten", async () => {
  const sdk = await loadArgand(wasm);
  const seen = [];
  const swap = { mix(from, to, coverage) { seen.push(coverage); return [to[2], to[1], to[0], 255]; } };
  assert.deepEqual(sdk.mixRgba(rgb(0), rgb(0x0000ff), 0.25, swap), [255, 0, 0, 255]);
  assert.deepEqual(seen, [0.25]);
  const quarter = { rounding: "nearest", classify: glyph => ({ coverage: glyph === "#" ? 0.25 : 0 }) };
  assert.deepEqual(sdk.flattenGlyph("#", { foreground: rgb(0xffffff), background: rgb(0) }, quarter), [64, 64, 64, 255]);
  assert.deepEqual(sdk.flattenGlyph("@", { foreground: rgb(0xffffff), background: rgb(0) }, quarter), [0, 0, 0, 255]);
  const layer = sdk.createCellLayer({ columns: 2, rows: 1 });
  try {
    layer.fill({ glyph: " ", foreground: rgb(0), background: rgb(0x102030) });
    layer.tint({ x: 0, y: 0 }, rgb(0xffffff), 0.5, false, { mix: () => [1, 2, 3, 255] });
    assert.deepEqual(layer.get({ x: 0, y: 0 }).background, [1, 2, 3, 255]);
    assert.throws(() => layer.tint({ x: 1, y: 0 }, rgb(0xffffff), 0.5, false, { mix() { throw new RangeError("no mix"); } }), RangeError);
  } finally {
    layer.close();
  }
  assert.equal(sdk.raw.liveCallbacks, 0);
});
