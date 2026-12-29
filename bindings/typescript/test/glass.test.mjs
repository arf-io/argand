import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { ColorSpace, GamutPolicy, loadArgand } from "../dist/index.js";

// After tests/consumer/glass_panel.c and cell_blend_surface.c.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const red = [255, 0, 0, 255], blue = [0, 0, 255, 255], black = [0, 0, 0, 255], white = [255, 255, 255, 255], clear = [0, 0, 0, 0];
const row = columns => ({ origin: { x: 0, y: 0 }, size: { columns, rows: 1 } });
const ink = foreground => ({ foreground, background: clear });
const invalid = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" };
const subcell = { method: "subcell" };

/** A blue left half of a cell, a letter, and night. */
function stage(t) {
  const frame = sdk.createOffscreenFrame({ columns: 6, rows: 1 });
  t.after(() => frame.close());
  const surface = frame.surface();
  surface.fill(row(6), black, 3n);
  surface.glyph({ x: 0, y: 0 }, "\u258c", 1, ink(blue), 3n);
  surface.glyph({ x: 3, y: 0 }, "a", 1, ink(white), 3n);
  return { surface, frame, cell: x => frame.cell({ x, y: 0 }), all: () => Array.from({ length: 6 }, (_, x) => frame.cell({ x, y: 0 })) };
}

const both = ({ style }) => [style.foreground, style.background].map(String).sort().join(" ") === [red, blue].map(String).sort().join(" ");

test("glass on a surface", t => {
  let { surface, cell, all } = stage(t);
  const before = all();
  surface.glass(row(6), {});
  assert.deepEqual(all(), before);
  surface.glass(row(6), { tint: [255, 0, 0, 128] }, 9n);
  assert.equal(cell(3).glyph, "a");
  assert.equal(cell(3).owner, 9n);
  assert.ok(cell(3).style.background[0] > 60 && cell(3).style.foreground[1] < 250);

  ({ surface, cell, all } = stage(t));
  surface.glass(row(6), { frost: 1.5 });
  assert.ok(all().every(({ glyph }) => glyph !== "a"));
  ({ surface, cell, all } = stage(t));
  surface.glass(row(6), { refraction: [1, 0] });
  assert.equal(cell(4).glyph, "a");
  for (const wrong of [{ frost: -1 }, { frost: 65 }, { refraction: [NaN, 0] }, { composite: { glyphs: ["sextants"] } }, { composite: { method: "ink" } }])
    assert.throws(() => surface.glass(row(6), wrong), invalid);
  assert.equal(cell(4).glyph, "a");
});

test("cells over cells", t => {
  const above = [{ glyph: "\u2590", style: ink(red) }];
  let { surface, cell } = stage(t);
  surface.blendCells(row(1), above, subcell, 5n);
  assert.ok(both(cell(0)), JSON.stringify(cell(0).style));
  assert.equal(cell(0).owner, 5n);
  surface.blendFill(row(1), [0, 255, 0, 255]);
  assert.deepEqual(cell(0).style.background, [0, 255, 0, 255]);
  surface.blendCells(row(1), [{ style: { foreground: clear, background: red } }]);
  assert.deepEqual(cell(0).style.background, red);
  assert.throws(() => surface.blendCells(row(2), above), RangeError);
  assert.throws(() => surface.blendCells(row(1), above, { method: "ink" }), invalid);

  // A layer that says nothing replaces the character; one that mixes inside the cells keeps both halves.
  const source = sdk.createOffscreenFrame({ columns: 1, rows: 1 });
  t.after(() => source.close());
  source.setGlyph({ x: 0, y: 0 }, "\u2590", 1, ink(red), 4n);
  for (const composite of [undefined, subcell]) {
    const below = stage(t);
    below.surface.compose([{ source, region: row(1), position: { x: 0, y: 0 }, composite }]);
    assert.equal(both(below.cell(0)), composite === subcell);
  }
});

test("a panel of glass", t => {
  const tree = sdk.createTree(), shown = (x, y) => {
    tree.publish({ columns: 15, rows: 3 });
    return tree.frame.cell({ x, y });
  };
  t.after(() => tree.close());
  const layers = tree.mountBoxLayout({ kind: "stack", fallback: { growColumns: true, growRows: true } });
  tree.mountLabel("letters beneath", { parent: layers });
  const node = tree.mountGlassPanel({ framed: true, border: { foreground: [255, 255, 255, 255], background: [0, 0, 0, 0] } }, { tint: [255, 0, 0, 128] }, { parent: layers });
  assert.notEqual(shown(0, 0).glyph, "l");
  assert.ok(shown(3, 1).style.background[0] > 60);
  const letters = { tint: [0, 0, 255, 128], composite: { space: ColorSpace.oklab, gamut: GamutPolicy.reduceChroma } };
  tree.setGlassPanel(node, {}, letters);
  assert.equal(shown(0, 0).glyph, "l");
  assert.ok(shown(3, 1).style.background[2] > 60);
  assert.throws(() => tree.setGlassPanel(node, {}, { frost: -1 }), invalid);
  assert.equal(shown(0, 0).glyph, "l");
});
