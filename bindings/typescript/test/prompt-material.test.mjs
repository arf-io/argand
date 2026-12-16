import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { ColorSpace, loadArgand, paintTrackConstant } from "../dist/index.js";

// Expectations ported from tests/consumer/prompt_material.c: a prompt as a material with no callback, a paint for
// the field behind it, for the selection and for the ink of each character, and stock twinkling stars beneath.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const sdk = await loadArgand(wasm);
const display = { focusable: false, hitTestable: false };
const size = { columns: 24, rows: 3 };

const channels = (lightness, chroma, hue, hueStep = 0) => ({ kind: "channels", opacity: 1, channels: { space: ColorSpace.oklch,
  perIndex: true, hueStep, channel: [lightness, paintTrackConstant(chroma), paintTrackConstant(hue), paintTrackConstant(0)] } });
const hue = channels(paintTrackConstant(0.78), 0.13, 30, 40);
const bands = channels({ initial: 0.5, step: -0.15, minimum: 0, maximum: 1 }, 0.08, 260);
const sky = { seed: 4, density: 0.5, glyphs: "*", color: [255, 255, 255, 255],
  twinkle: { shape: "sine", periodUs: 2000000n, periodRangeUs: 2000000n, floor: 0.2 } };
const look = { flow: "grow", minRows: 3, maxRows: 3, text: { color: [200, 200, 200, 255], alpha: 1 }, fillPaint: bands,
  fillIndexRows: true, inkPaint: hue, inkIndexStep: 1, selectionPaint: { kind: "solid", opacity: 1,
    color: sdk.colorFromRGBA([255, 204, 51, 255]) }, stars: sky };

test("a prompt paints its field, selection and ink and draws twinkling stars beneath the text", () => {
  const editor = sdk.createEditor("night\nsky");
  const tree = sdk.createTree();
  try {
    editor.setSelection({ anchor: { offset: 1, affinity: "leading" }, active: { offset: 3, affinity: "leading" } });
    const prompt = tree.mountPrompt({ ...look, editor }, display);
    tree.tick(0n);
    tree.publish(size);
    assert.equal(tree.nextUpdate, 33333n);         // a prompt with a material repaints by itself
    const cell = (x, y) => tree.frame.cell({ x, y });

    let previous;
    for (let x = 0; x < 5; ++x) {
      assert.equal(cell(x, 0).glyph, "night"[x]);
      const expected = sdk.samplePaintIndexRGBA(hue, { position: { x, y: 0 }, motion: "full" }, x);
      if (x !== 1 && x !== 2) assert.deepEqual(cell(x, 0).style.foreground, expected);
      assert.notDeepEqual(cell(x, 0).style.foreground, previous);
      previous = cell(x, 0).style.foreground;
    }
    assert.equal(cell(0, 1).glyph, "s");
    const [row0, row1, row2] = [0, 1, 2].map(y => cell(20, y).style.background);
    assert.ok(row0[2] > row1[2] && row1[2] > row2[2]);
    const picked = cell(1, 0).style.background;
    assert.ok(picked[0] > 200 && picked[2] < 120);
    assert.deepEqual(cell(2, 0).style.background, picked);
    assert.notDeepEqual(cell(3, 0).style.background, picked);

    const before = [];
    for (let y = 0; y < 3; ++y) for (let x = 0; x < 24; ++x) {
      if (cell(x, y).glyph !== "*") continue;
      assert.ok(sdk.sampleCellStars(sky, 0n, x, y).visible, `${x},${y}`);
      before.push({ x, y, ink: cell(x, y).style.foreground });
    }
    assert.ok(before.length > 10 && before.length < 60);
    tree.tick(700000n);
    tree.publish(size);
    const changed = before.filter(({ x, y, ink }) => cell(x, y).glyph === "*" &&
      cell(x, y).style.foreground.some((channel, i) => channel !== ink[i])).length;
    assert.ok(changed > before.length / 3);
    assert.equal(cell(0, 0).glyph, "n");
    assert.throws(() => tree.setPrompt(prompt, { ...look, editor, stars: { density: 3 } }),
      error => error.nativeName === "ARGAND_RESULT_INVALID_ARGUMENT");
  } finally {
    tree.close();
    editor.close();
  }
});

test("a prompt samples its ink from the paint origin, index and step, with bare marks", () => {
  const editor = sdk.createEditor("abc");
  const tree = sdk.createTree();
  try {
    tree.mountPrompt({ editor, inkPaint: hue, inkIndex: 5, inkIndexStep: 2, paintOrigin: { x: 10, y: 4 }, bareMarks: true },
      display);
    tree.tick(0n);
    tree.publish({ columns: 24, rows: 1 });
    for (let x = 0; x < 3; ++x) {
      assert.deepEqual(tree.frame.cell({ x, y: 0 }).style.foreground,
        sdk.samplePaintIndexRGBA(hue, { position: { x: 10 + x, y: 4 }, motion: "full" }, 5 + 2 * x));
    }
  } finally {
    tree.close();
    editor.close();
  }
});

test("prompt material fields in a scene document", () => {
  const scene = sdk.createScene();
  try {
    const flat = value => ({ initial: value, minimum: value, maximum: value });
    scene.command([
      { op: "paint", id: "hue", kind: "channels", channels: { space: "oklch", perIndex: true, hueStep: 40,
        channels: [flat(0.78), flat(0.13), flat(30), {}] } },
      { op: "paint", id: "dusk", kind: "solid", solid: { space: "srgb", channels: [0.1, 0.1, 0.3, 0] } },
      { op: "prompt", id: "p", text: "abc", fillPaint: "dusk", inkPaint: "hue", inkIndexStep: 1,
        stars: { seed: 4, density: 0.5, glyphs: "*", twinkle: { shape: "sine", periodUs: 2000000, floor: 0.2 } } }]);
    scene.advance(0n);
    const frame = scene.render({ columns: 24, rows: 2 });
    const [a, b, c, far] = [0, 1, 2, 23].map(x => frame.cell({ x, y: 0 }));
    assert.deepEqual([a.glyph, b.glyph, c.glyph], ["a", "b", "c"]);
    assert.notDeepEqual(a.style.foreground, b.style.foreground);
    assert.notDeepEqual(b.style.foreground, c.style.foreground);
    assert.ok(far.style.background[2] > far.style.background[0] && far.style.background[2] >= 70);
    let stars = 0;
    for (let x = 3; x < 24; ++x) stars += frame.cell({ x, y: 0 }).glyph === "*" ? 1 : 0;
    assert.ok(stars > 3);
  } finally {
    scene.close();
  }
});
