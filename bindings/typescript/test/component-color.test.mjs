import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { BlendMode, ColorEffectKind as E, ColorSpace, loadArgand, NativeError, paintTrackConstant,
  SceneError } from "../dist/index.js";

// Expectations ported from tests/consumer/component_color.c: color effects, a material whose index steps along a
// label's characters, blend modes on what a stock component writes, and the same as scene material fields.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const sdk = await loadArgand(wasm);
const teal = [40, 180, 160, 200], night = [20, 30, 60, 255], paper = [240, 240, 240, 255];
const orange = [250, 150, 40, 255], mint = [200, 255, 220, 255];
const display = { focusable: false, hitTestable: false };
const one = (kind, amount) => sdk.applyColorEffects(teal, [{ kind, amount }]);
const near = (a, b) => a.slice(0, 3).every((channel, i) => Math.abs(channel - b[i]) <= 1);
// C's zeroed composite record: encoded sRGB.
const blend = mode => ({ blend: mode, space: ColorSpace.srgb });

test("color effects have known values, apply in order and validate", () => {
  assert.deepEqual(sdk.applyColorEffects(teal, []), teal);
  assert.deepEqual(one(E.invert, 1), [215, 75, 95, 200]);
  assert.deepEqual(one(E.invert, 0), teal);
  assert.deepEqual(one(E.opacity, 0.5), [40, 180, 160, 100]);
  const gray = one(E.grayscale, 1);
  assert.ok(gray[0] === gray[1] && gray[1] === gray[2] && gray[0] > 40 && gray[0] < 180 && gray[3] === 200);
  const up = one(E.exposure, 1);
  assert.ok(up[0] > 40 && up[1] > 180 && up[2] > 160);
  assert.deepEqual(one(E.exposure, 0), teal);
  assert.deepEqual(one(E.contrast, 1), teal);
  assert.deepEqual(one(E.contrast, 0), [128, 128, 128, 200]);
  assert.deepEqual(one(E.contrast, 2), [0, 233, 193, 200]);
  assert.deepEqual(one(E.gamma, 1), teal);
  assert.ok(one(E.gamma, 2)[0] > 40 && one(E.gamma, 0.5)[0] < 40);
  assert.deepEqual(one(E.posterize, 2), [0, 255, 255, 200]);
  assert.deepEqual(one(E.posterize, 3), [0, 128, 128, 200]);
  assert.deepEqual(one(E.threshold, 0.2), [255, 255, 255, 200]);
  assert.deepEqual(one(E.threshold, 0.6), [0, 0, 0, 200]);
  const turned = one(E.hue, 180);
  assert.ok(turned[0] > turned[1] && turned[3] === 200);
  assert.ok(near(one(E.hue, 360), teal) && near(one(E.saturate, 1), teal));
  assert.deepEqual(one(E.brightness, 0.5), [20, 90, 80, 200]);
  assert.deepEqual(one(E.brightness, 4), [160, 255, 255, 200]);
  const chain = [{ kind: E.grayscale, amount: 1 }, { kind: E.invert, amount: 1 }, { kind: E.opacity, amount: 0.25 }];
  const first = sdk.applyColorEffects(teal, chain.slice(0, 1)), all = sdk.applyColorEffects(teal, chain);
  assert.ok(all[0] === 255 - first[0] && all[3] === 50);
  for (const [kind, amount] of [[E.invert, 2], [E.gamma, 0], [E.posterize, 1], [E.contrast, -1], [E.opacity, NaN], [40, 1]]) {
    assert.ok(!sdk.colorEffectsValid([{ kind, amount }]));
    assert.deepEqual(sdk.applyColorEffects(teal, [{ kind, amount }]), teal);
  }
  assert.ok(sdk.colorEffectsValid([]));
  assert.equal(sdk.parseColorEffect("posterize"), E.posterize);
  assert.throws(() => sdk.parseColorEffect("sepia"), error => error instanceof NativeError &&
    error.nativeName === "ARGAND_RESULT_UNSUPPORTED_CAPABILITY");
});

/** A backing panel with the label ARCHWAYS over it, at (2, 1) of a 16 x 3 frame. */
function stage(back, ink, labelFill) {
  const tree = sdk.createTree();
  const panel = tree.mountPanel({ fill: back }, display);
  const stack = tree.mountBoxLayout({ kind: "stack", fallback: { columns: { min: 16, max: 16 }, rows: { min: 3, max: 3 } } },
    { ...display, parent: panel });
  const slot = tree.mountBoxLayout({ kind: "stack", padding: { left: 2, top: 1 },
    fallback: { columns: { min: 8, max: 8 }, rows: { min: 1, max: 1 } } }, { ...display, parent: stack });
  const label = tree.mountLabel("ARCHWAYS", { ...display, parent: slot }, { foreground: ink, background: labelFill });
  return {
    tree, stack, label,
    show(material, node = label) {
      if (material) tree.setMaterial(node, material);
      tree.tick(0n);
      tree.publish({ columns: 16, rows: 3 });
    },
    cell: (x, y) => tree.frame.cell({ x, y }),
  };
}

const hue = { kind: "channels", opacity: 1, channels: { space: ColorSpace.oklch, perIndex: true, hueStep: 30,
  channel: [paintTrackConstant(0.75), paintTrackConstant(0.14), paintTrackConstant(20), paintTrackConstant(0)] } };
const sampled = (x, index) => sdk.samplePaintIndexRGBA(hue, { position: { x, y: 0 }, motion: "full" }, index);

test("a material's ink steps along a label's characters and its fill along the cells", () => {
  const s = stage(night, paper, [0, 0, 0, 0]);
  try {
    s.show({ ink: hue });
    const flat = s.cell(2, 1).style.foreground;
    for (let x = 3; x < 10; ++x) assert.deepEqual(s.cell(x, 1).style.foreground, flat);
    s.show({ ink: hue, indexStep: 1 });
    for (let x = 2; x < 10; ++x) {
      assert.equal(s.cell(x, 1).glyph, "ARCHWAYS"[x - 2]);
      assert.deepEqual(s.cell(x, 1).style.foreground, sampled(x - 2, x - 2));
      if (x > 2) assert.notDeepEqual(s.cell(x, 1).style.foreground, s.cell(x - 1, 1).style.foreground);
    }
    s.show({ fill: hue, fillIndexStep: 2 });
    assert.deepEqual(s.cell(5, 1).style.background, sampled(3, 6));
    assert.notDeepEqual(s.cell(5, 1).style.background, s.cell(6, 1).style.background);
  } finally {
    s.tree.close();
  }
});

test("blend modes composite a stock component's fills, ink and fill paint", () => {
  const multiply = blend(BlendMode.multiply), screen = blend(BlendMode.screen);
  const s = stage(night, mint, orange);
  try {
    s.show();
    assert.deepEqual([s.cell(4, 1).style.background, s.cell(4, 1).style.foreground], [orange, mint]);
    s.show({ fillComposite: multiply, inkComposite: screen });
    const plate = sdk.compositeRGBA(night, orange, multiply);
    assert.deepEqual(s.cell(4, 1).style.background, plate);
    assert.ok(plate[0] < night[0] + 1);
    assert.deepEqual(s.cell(4, 1).style.foreground, sdk.compositeRGBA(plate, mint, screen));
    assert.equal(s.cell(4, 1).glyph, "C");
    assert.deepEqual(s.cell(0, 0).style.background, night);
    s.show({ inkComposite: multiply });
    assert.ok(near(s.cell(4, 1).style.background, orange));
    assert.deepEqual(s.cell(4, 1).style.foreground, sdk.compositeRGBA(orange, mint, multiply));
  } finally {
    s.tree.close();
  }
  const clear = stage(night, mint, [0, 0, 0, 0]);
  try {
    const wash = [255, 128, 128, 255];
    clear.show({ fill: { kind: "solid", opacity: 1, color: sdk.colorFromRGBA(wash) }, fillComposite: screen });
    const expected = sdk.compositeRGBA(night, wash, screen);
    assert.deepEqual(clear.cell(4, 1).style.background, expected);
    assert.ok(expected[2] > night[2] && expected[2] < 255);
  } finally {
    clear.tree.close();
  }
  const under = stage(night, mint, [0, 0, 0, 0]);
  try {
    const glass = [90, 60, 200, 255];
    const plateNode = under.tree.mountPanel({ fill: glass }, { ...display, parent: under.stack });
    under.show({ fillComposite: screen }, plateNode);
    const ground = sdk.compositeRGBA(night, glass, screen);
    assert.deepEqual(under.cell(4, 1).style.background, ground);
    assert.equal(under.cell(4, 1).glyph, "C");
    assert.deepEqual(under.cell(4, 1).style.foreground, sdk.compositeRGBA(mint, glass, screen));
  } finally {
    under.tree.close();
  }
  const half = stage(night, mint, [250, 150, 40, 128]);
  try {
    half.show({ fillComposite: { blend: BlendMode.dissolve, space: ColorSpace.srgb, seed: 5n } });
    const panel = [2, 3, 4, 5, 6, 7, 8, 9].filter(x => near(half.cell(x, 1).style.background, night)).length;
    assert.ok(panel > 0 && panel < 8);
  } finally {
    half.tree.close();
  }
});

test("color effects apply to a stock component's ink and fills", () => {
  const gray = [{ kind: E.grayscale, amount: 1 }];
  const negative = [{ kind: E.invert, amount: 1 }, { kind: E.brightness, amount: 0.5 }];
  const s = stage(night, mint, orange);
  try {
    s.show({ inkEffects: gray, fillEffects: negative });
    assert.deepEqual(s.cell(4, 1).style.foreground, sdk.applyColorEffects(mint, gray));
    assert.deepEqual(s.cell(4, 1).style.background, sdk.applyColorEffects(orange, negative));
    assert.deepEqual(s.cell(0, 0).style.background, night);
    s.show({ ink: { kind: "solid", opacity: 1, color: sdk.colorFromRGBA([255, 0, 0, 255]) }, inkEffects: negative.slice(0, 1) });
    assert.deepEqual(s.cell(4, 1).style.foreground, [0, 255, 255, 255]);
    s.tree.setMaterial(s.label, { inkEffects: [{ kind: E.posterize, amount: 1 }] });
    assert.throws(() => s.tree.publish({ columns: 16, rows: 3 }), error => error.nativeName === "ARGAND_RESULT_INVALID_ARGUMENT");
    s.tree.setMaterial(s.label, undefined);
    s.show();
    assert.deepEqual(s.cell(4, 1).style.foreground, mint);
  } finally {
    s.tree.close();
  }
});

test("material fields in a scene document", () => {
  const scene = sdk.createScene();
  try {
    const flat = value => ({ initial: value, minimum: value, maximum: value });
    scene.command([
      { op: "paint", id: "hue", kind: "channels", channels: { space: "oklch", perIndex: true, hueStep: 30,
        channels: [flat(0.75), flat(0.14), flat(20), {}] } },
      { op: "material", id: "rainbow", ink: "hue", indexStep: 1, fillComposite: { blend: "multiply" },
        inkEffects: [{ kind: "brightness", amount: 0.5 }] },
      { op: "panel", id: "back", fill: "#fa9628" },
      { op: "label", id: "word", parent: "back", text: "ARCHWAYS", foreground: "#ffffff", material: "rainbow" }]);
    scene.advance(0n);
    const frame = scene.render({ columns: 12, rows: 2 });
    let previous;
    for (let x = 0; x < 8; ++x) {
      const cell = frame.cell({ x, y: 0 });
      assert.equal(cell.glyph, "ARCHWAYS"[x]);
      assert.notDeepEqual(cell.style.foreground, previous);
      previous = cell.style.foreground;
      assert.ok(cell.style.foreground.slice(0, 3).every(channel => channel <= 128));
    }
  } finally {
    scene.close();
  }
  for (const [command, where] of [
    [{ op: "material", id: "m", mix: { fillAlpha: 0.5 }, inkComposite: { blend: "screen" } }, "mix"],
    [{ op: "material", id: "m", inkEffects: [{ kind: "gamma", amount: 0 }] }, "inkEffects"],
    [{ op: "material", id: "m", fillEffects: [{ kind: "sepia", amount: 1 }] }, "kind"]]) {
    const scene = sdk.createScene();
    try {
      assert.throws(() => scene.command(command), error => error instanceof SceneError && error.message.includes(where));
    } finally {
      scene.close();
    }
  }
});
