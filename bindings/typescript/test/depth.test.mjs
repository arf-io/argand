import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, ColorSpace, loadArgand } from "../dist/index.js";

// Expectations ported from tests/consumer/depth.c and sample_averages() in tests/consumer/skin.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const night = [10, 20, 30, 255], red = [200, 0, 0, 255], blue = [0, 0, 200, 255];

test("an empty canvas gains a depth plane on clear and skips every fragment", async () => {
  const sdk = await loadArgand(source);
  const canvas = sdk.createCanvas({ columns: 0, rows: 4 });
  try {
    const fragment = { sample: { x: 0, y: 0 }, depth: 1, ink: { color: red } };
    assert.throws(() => canvas.fragment(fragment), { nativeName: "ARGAND_RESULT_WRONG_PHASE" });
    canvas.depthClear(5);
    assert.equal(canvas.fragment(fragment), false);
    assert.throws(() => canvas.depth({ x: 0, y: 0 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  } finally {
    canvas.close();
  }
});

test("depth fragments test, mix, keep depth under glass and take a host blend", async () => {
  const sdk = await loadArgand(source);
  const canvas = sdk.createCanvas({ columns: 4, rows: 4 });
  try {
    canvas.clear(night);
    const at = { x: 1, y: 1 };
    const near = { sample: at, depth: 2, ink: { color: red, owner: 7n } };
    assert.throws(() => canvas.depth({ x: 0, y: 0 }), { nativeName: "ARGAND_RESULT_WRONG_PHASE" });
    canvas.depthClear(100);
    assert.equal(canvas.depth(at), 100);
    assert.throws(() => canvas.depth({ x: 4, y: 0 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    assert.equal(canvas.fragment(near), true);
    assert.deepEqual([canvas.pixel(at).color, canvas.pixel(at).covered, canvas.pixel(at).owner], [red, true, 7n]);
    assert.equal(canvas.depth(at), 2);
    assert.equal(canvas.fragment({ sample: at, depth: 5, ink: { color: blue } }), false);
    const tie = { sample: at, depth: 2, ink: { color: blue } };
    assert.equal(canvas.fragment(tie), false);
    assert.equal(canvas.fragment(tie, { compare: "lessEqual" }), true);
    assert.deepEqual(canvas.pixel(at).color, blue);
    assert.equal(canvas.fragment({ sample: { x: 9, y: 9 }, depth: 1, ink: { color: red } }), false);

    canvas.clear(night);
    canvas.depthClear(0);
    const glass = { compare: "greaterEqual", mix: "ratioFloor", opacityScale: 1000, writeThreshold: 900 };
    const two = { x: 2, y: 2 };
    const wall = { sample: two, depth: 10, ink: { color: red }, opacity: 1000 };
    const pane = { sample: two, depth: 20, ink: { color: blue }, opacity: 333 };
    assert.equal(canvas.fragment(wall, glass), true);
    assert.equal(canvas.fragment(pane, glass), true);
    assert.deepEqual(canvas.pixel(two).color, [133, 0, 66, 255]);
    assert.equal(canvas.depth(two), 10);
    assert.equal(canvas.fragment({ ...wall, depth: 15 }, glass), true);
    assert.equal(canvas.depth(two), 15);
    assert.equal(canvas.fragment({ sample: two, depth: 30, ink: { color: blue }, opacity: 0 }, glass), false);
    canvas.clear(night);
    canvas.depthClear(0);
    canvas.fragment(wall, { ...glass, mix: "ratioNearest" });
    canvas.fragment(pane, { ...glass, mix: "ratioNearest" });
    assert.deepEqual(canvas.pixel(two).color, [133, 0, 67, 255]);

    canvas.clear([0, 0, 0, 255]);
    canvas.depthClear(9);
    const veil = { sample: { x: 0, y: 0 }, depth: 1, opacity: 1,
      ink: { color: [255, 255, 255, 255], composite: { space: ColorSpace.srgb } } };
    assert.equal(canvas.fragment(veil, { opacityScale: 2 }), true);
    const mixed = canvas.pixel({ x: 0, y: 0 }).color;
    assert.ok(mixed[0] >= 127 && mixed[0] <= 129 && mixed[3] === 255);

    let calls = 0;
    const halfway = { compare: "always", blend(fragment) {
      calls++;
      return [(fragment.backdrop[0] + fragment.source[0]) >> 1, 7, 7, 255];
    } };
    const live = sdk.raw.liveCallbacks;
    assert.equal(canvas.fragment({ sample: { x: 3, y: 3 }, depth: -4, ink: { color: [100, 0, 0, 255] } }, halfway), true);
    assert.equal(calls, 1);
    assert.equal(sdk.raw.liveCallbacks, live);
    assert.deepEqual(canvas.pixel({ x: 3, y: 3 }).color, [50, 7, 7, 255]);
    assert.throws(() => canvas.fragment({ sample: { x: 3, y: 3 }, depth: 0, ink: { color: red } },
      { compare: "always", blend() { throw new Error("no blend"); } }),
    error => error instanceof CallError && error.callbacks[0].phase === "fragmentBlend");
    assert.throws(() => canvas.fragment({ ...veil, opacity: 3 }, { opacityScale: 2 }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    canvas.close();
  }
});

test("contrast coverage and sRGB averages reduce a canvas cell and render", async () => {
  const sdk = await loadArgand(source);
  const canvas = sdk.createCanvas({ columns: 4, rows: 4 });
  try {
    canvas.clear(night);
    canvas.depthClear(0);
    const always = { compare: "always" };
    for (const [x, color] of [[0, red], [1, night], [2, [10, 0, 0, 255]], [3, [13, 0, 0, 255]]]) {
      canvas.fragment({ sample: { x, y: 0 }, depth: 1, ink: { color } }, always);
    }
    const geometric = { sample: { mode: "braille", average: "srgbFloor" }, coverage: "geometric" };
    const contrast = { ...geometric, coverage: "contrast" };
    assert.equal(canvas.cell({ x: 0, y: 0 }, geometric).glyph, "⠉");
    const cell = canvas.cell({ x: 0, y: 0 }, contrast);
    assert.deepEqual([cell.glyph, cell.style.foreground, cell.style.background], ["⠁", red, night]);
    assert.equal(canvas.cell({ x: 1, y: 0 }, contrast).style.foreground[0], 11);
    assert.equal(canvas.cell({ x: 1, y: 0 }, { ...contrast, sample: { mode: "braille", average: "srgb" } }).style.foreground[0], 12);
    assert.throws(() => canvas.cell({ x: 2, y: 0 }, contrast), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    const frame = canvas.render(contrast);
    try {
      assert.equal(frame.cell({ x: 0, y: 0 }).glyph, "⠁");
    } finally {
      frame.close();
    }
  } finally {
    canvas.close();
  }
});

test("sample averages: linear, sRGB, floor, OKLab, OKLCH, HSL, last and transparent weight", async () => {
  const sdk = await loadArgand(source);
  const blank = { color: [0, 0, 0, 0], owner: 0n, covered: false };
  const pixels = (a, b) => [{ color: a, owner: 0n, covered: true }, { color: b, owner: 0n, covered: true },
    ...Array(6).fill(blank)];
  const background = Array(8).fill([0, 0, 0, 0]);
  const reduce = (samples, average) => sdk.reduceCellSamples(samples, background, { mode: "braille", average });
  const pair = pixels([200, 0, 0, 255], [101, 0, 0, 255]);
  const srgb = reduce(pair, "srgb");
  assert.equal(srgb.glyph, "⠉");
  assert.deepEqual(srgb.style.foreground.slice(0, 3), [151, 0, 0]);
  assert.equal(reduce(pair, "srgbFloor").style.foreground[0], 150);
  assert.equal(reduce(pair, "last").style.foreground[0], 101);
  assert.deepEqual(reduce(pair, "linear"), sdk.reduceCellSamples(pair, background, "braille"));
  assert.ok(reduce(pair, "linear").style.foreground[0] > 151);
  const hues = pixels([255, 0, 0, 255], [0, 0, 255, 255]);
  const lab = reduce(hues, "oklab").style.foreground, lch = reduce(hues, "oklch").style.foreground;
  assert.ok(lab[0] && lab[2] && lch[0] && lch[2] && lch[1] < lab[1]);
  assert.deepEqual(reduce(hues, "hsl").style.foreground.slice(0, 3), [255, 0, 255]);
  const faint = pixels([255, 0, 0, 255], [0, 255, 0, 0]);
  for (const average of ["linear", "srgb", "srgbFloor", "oklab", "oklch", "hsl", "last"]) {
    assert.deepEqual(reduce(faint, average).style.foreground.slice(0, 3), [255, 0, 0], average);
  }
  assert.throws(() => reduce(pair, "median"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  // A block cell rule writes a full block over a partly covered tile.
  assert.equal(sdk.reduceCellSamples(pair, background, { mode: "cell" }, "block").glyph, "█");
});
