import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { ColorSpace, GamutPolicy, HueInterpolation, Letters, loadArgand } from "../dist/index.js";

// After tests/consumer/gradient_fill.c, gradient_view.c and cell_fit.c.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const red = [255, 0, 0, 255], blue = [0, 0, 255, 255], black = [0, 0, 0, 255], white = [255, 255, 255, 255];
const size = (columns, rows) => ({ columns, rows });
const whole = (columns, rows) => ({ origin: { x: 0, y: 0 }, size: size(columns, rows) });
const invalid = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" }, tooFar = { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" };
const paint = ([r, g, b]) => ({ space: ColorSpace.srgb, channels: [r / 255, g / 255, b / 255], alpha: 1 });
const gradient = (...colors) => ({ stops: colors.map((color, index) => ({ position: index / (colors.length - 1), color: paint(color) })) });
const sweep = { gradient: gradient(red, blue) };
const oneOf = (palette, color) => palette.some(each => String(each) === String(color));

/** What a fill leaves on a frame of 12 by 2 cells. */
function painted(fill) {
  const frame = sdk.createOffscreenFrame(size(12, 2));
  try {
    frame.surface().fillGradient(whole(12, 2), fill);
    return Array.from({ length: 12 }, (_, x) => frame.background({ x, y: 1 }).color);
  } finally {
    frame.close();
  }
}

test("a gradient on a surface", t => {
  const stock = painted(sweep);
  assert.ok(stock[0][0] > 230 && stock[0][2] < 60 && stock[11][2] > 230 && stock[11][0] < 60);
  // Nothing said is OKLab, and so is a member that is missing; sRGB is taken where it is named.
  assert.deepEqual(painted({ ...sweep, interpolation: {} }), stock);
  assert.notDeepEqual(painted({ ...sweep, interpolation: { space: ColorSpace.srgb } })[6], stock[6]);
  const round = painted({ ...sweep, interpolation: { hue: HueInterpolation.longer } });
  assert.deepEqual(round, painted({ ...sweep, interpolation: { space: ColorSpace.oklch, gamut: GamutPolicy.reduceChroma, hue: HueInterpolation.longer } }));
  assert.notDeepEqual(round[6], stock[6]);
  for (const [space, gamut] of [[ColorSpace.oklab, GamutPolicy.reduceChroma], [ColorSpace.default, GamutPolicy.default]])
    assert.deepEqual(painted({ ...sweep, interpolation: { space, gamut } }), stock);
  assert.deepEqual(painted({ ...sweep, composite: {} })[0], stock[0]);

  const frame = sdk.createOffscreenFrame(size(12, 2));
  t.after(() => frame.close());
  const surface = frame.surface();
  for (const wrong of [{ gradient: { stops: [] } }, { ...sweep, from: [3, 0], to: [3, 0] }, { ...sweep, glyphs: ["sextants"] },
                       { ...sweep, background: gradient(blue, red) }, { ...sweep, shape: "round" }, { ...sweep, target: "sky" },
                       { ...sweep, target: "cell", glyphs: ["dots"] }, { ...sweep, composite: { method: "subcell" } }]) {
    assert.throws(() => surface.fillGradient(whole(12, 2), wrong), invalid);
  }
  assert.throws(() => surface.fillGradient({ origin: { x: 12, y: 0 }, size: size(3, 2) }, sweep), tooFar);
  assert.deepEqual(frame.background({ x: 6, y: 0 }).color, [0, 0, 0, 0]);
});

test("a gradient inside the cells keeps to the terminal's colors", t => {
  const terminal = { depth: "palette", palette: [black, white] };
  const frame = sdk.createOffscreenFrame(size(16, 4));
  t.after(() => frame.close());
  frame.surface().fillGradient(whole(16, 4), { gradient: gradient(black, white), target: "cell", terminal });
  let drawn = 0;
  for (let x = 0; x < 16; x++) {
    const cell = frame.cell({ x, y: 1 });
    assert.ok(oneOf(terminal.palette, frame.background({ x, y: 1 }).color));
    if (cell.glyph.trim()) {
      drawn++;
      assert.ok(oneOf(terminal.palette, cell.style.foreground));
    }
  }
  assert.ok(drawn > 5, `${drawn} cells mix the two colors`);
});

test("the components", t => {
  const tree = sdk.createTree(), shown = x => {
    tree.publish(size(12, 2));
    return tree.frame.cell({ x, y: 0 });
  };
  t.after(() => tree.close());
  const fill = tree.mountGradientFill(sweep), back = { gradient: gradient(blue, red), shape: "diamond" };
  assert.ok(shown(0).style.background[0] > 230);
  tree.configureGradientFill(fill, back);
  assert.ok(shown(11).style.background[0] > 200);
  assert.throws(() => tree.configureGradientFill(fill, { gradient: { stops: [] } }), invalid);
  assert.ok(shown(11).style.background[0] > 200);
  tree.remove(fill);

  const text = { text: "gradients", link: "https://example.org/", letters: Letters.bold, ink: sweep, under: back };
  const node = tree.mountGradientText(text);
  assert.equal(Array.from({ length: 9 }, (_, x) => shown(x).glyph).join(""), "gradients");
  assert.ok(shown(0).style.foreground[0] > 230 && shown(8).style.foreground[2] > 220);
  assert.equal(shown(0).link, "https://example.org/");
  assert.equal(shown(0).letters, Letters.bold);
  assert.throws(() => tree.configureGradientText(node, { ...text, ink: { ...sweep, target: "both" } }), invalid);
  tree.configureGradientText(node, { text: "new", ink: sweep });
  assert.equal(shown(0).glyph, "n");
  assert.ok(!shown(0).link);
});

test("what the terminal shows is said to a tree and a scene", t => {
  const shows = { depth: "palette", palette: [red, blue, red], matte: [0, 9, 0, 255], ascii: true, lacks: ["braille"] };
  const tree = sdk.createTree(), scene = sdk.createScene();
  t.after(() => { scene.close(); tree.close(); });
  assert.equal(tree.terminalColors.depth, "truecolor");
  assert.deepEqual(tree.terminalColors.palette, []);
  for (const owner of [tree, scene]) {
    owner.terminalColors = shows;
    assert.throws(() => { owner.terminalColors = { depth: "sixteen" }; });
    const { width, ...has } = owner.terminalColors;
    assert.deepEqual(has, { ...shows, palette: [red, blue] });
  }
  scene.command({ op: "gradient-fill", id: "sky", target: "cell",
    stops: [{ position: 0, color: "#ff0000" }, { position: 1, color: "#0000ff" }] });
  scene.advance(1000n);
  const cell = scene.render(size(8, 2)).cell({ x: 4, y: 1 });
  assert.ok(cell.glyph.length < 2 && cell.glyph < "\x7f" && oneOf(shows.palette, cell.style.background));
});

test("a cell for a terminal", () => {
  const gray = Array(32).fill([128, 128, 128, 255]), grid = size(4, 8);
  assert.deepEqual(sdk.fitCellFor(gray, grid), sdk.fitCell(gray, grid));
  assert.ok(sdk.fitCellFor(gray, grid, { terminal: { depth: "mono" }, cell: { x: 3, y: 0 } }).glyph.trim());
  assert.ok(sdk.fitCellFor(gray, grid, { terminal: { depth: "mono" }, glyphs: ["braille"] }).glyph >= "\u2800");
  /* A gray of 128 fills half a cell in sRGB, a quarter in linear light and three fifths in OKLab. */
  const dots = [ColorSpace.oklab, ColorSpace.srgb, ColorSpace.linearSrgb]
    .map(space => sdk.fitCellFor(gray, grid, { terminal: { depth: "mono" }, glyphs: ["braille"], space }).glyph);
  assert.equal(new Set(dots).size, 3);
  assert.throws(() => sdk.fitCellFor(gray, grid, { space: ColorSpace.hsl }), invalid);
  const green = [0, 255, 0, 255], strong = [0, 0, 255, 255], mixed = [green, strong, strong, green, green, strong, strong, green];
  assert.notDeepEqual(sdk.fitCellFor(mixed, size(2, 4), { glyphs: ["quadrants"] }).style.background,
    sdk.fitCellFor(mixed, size(2, 4), { glyphs: ["quadrants"], gamut: GamutPolicy.reduceChroma }).style.background);
  assert.throws(() => sdk.fitCell(gray, grid, ["halfBlocks"]), invalid);
  assert.throws(() => sdk.fitCellFor(gray, grid, { terminal: { depth: "palette", palette: Array(257).fill(red) } }), tooFar);
  assert.throws(() => sdk.fitCellFor(gray.slice(1), grid), invalid);
});
