import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { ColorPickerIntent, colorPickerWords, ColorSpace, EventKind, GamutPolicy, loadArgand, NamedKey } from "../dist/index.js";

// Colors in words, page palettes, color maps, glyph styles and the color picker, after tests/color_picker.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const blue = { space: ColorSpace.oklch, channels: [0.72, 0.13, 250, 0], alpha: 1 };
const invalid = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" };
const interactive = { enabled: true, focusable: true, hitTestable: true };

function picture(tree, columns, rows) {
  tree.publish({ columns, rows });
  const line = y => Array.from({ length: columns }, (_, x) => tree.frame.cell({ x, y }).glyph || " ").join("");
  return Array.from({ length: rows }, (_, y) => line(y)).join("\n");
}

const key = (tree, code, modifiers = 0) => tree.dispatch(0n, { kind: EventKind.key, key: { code, modifiers } });

function next(sdk, tree) {
  const intent = tree.peekIntent();
  if (!intent) return undefined;
  assert.equal(intent.kind, ColorPickerIntent);
  const event = sdk.decodeColorPickerIntent(intent);
  tree.popIntent();
  return event;
}

test("colors in words", async () => {
  const sdk = await loadArgand(wasm);
  assert.equal(sdk.formatColor(blue), "oklch 0.72 0.13 250");
  assert.deepEqual(sdk.parseColor("oklch 0.72 0.13 250"), blue);
  assert.deepEqual(sdk.parseColor("hsl(200, 0.5, 0.6 / 0.8)"), { space: ColorSpace.hsl, channels: [200, 0.5, 0.6, 0], alpha: 0.8 });
  for (const refused of ["", "sea", "oklch 0.72", "#12"]) assert.throws(() => sdk.parseColor(refused), invalid);
  for (const space of Object.values(ColorSpace).filter(space => space !== ColorSpace.default)) assert.equal(sdk.parseColorSpace(sdk.colorSpaceName(space)), space);
  for (const none of [ColorSpace.default, 8]) assert.throws(() => sdk.colorSpaceName(none), invalid);
  assert.throws(() => sdk.parseColorSpace("sea"));
  const channels = sdk.colorChannels(ColorSpace.oklch);
  assert.deepEqual(channels.map(channel => channel.name), ["lightness", "chroma", "hue"]);
  assert.deepEqual([channels[2].high, channels[2].turns, sdk.colorChannels(ColorSpace.cmyk).length], [360, true, 4]);
});

test("colors for telling things apart", async () => {
  const sdk = await loadArgand(wasm);
  const four = [[112, 179, 247, 255], [222, 160, 82, 255], [225, 143, 198, 255], [97, 197, 148, 255]];
  assert.deepEqual(sdk.colorsApart(4), four);
  assert.deepEqual(sdk.colorsApart(9).slice(0, 4), four);
  assert.deepEqual(sdk.colorsApart(0), []);
  const paper = [250, 248, 240, 255], made = sdk.colorsApart(3, { ground: paper, contrast: 4.5, turn: 90 });
  assert.deepEqual(made[0], [142, 86, 124, 255]);
  assert.ok(made.every(color => sdk.colorContrast(color, paper) >= 4.5));
  assert.throws(() => sdk.colorsApart(2, { ground: [118, 118, 118, 255], contrast: 7 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  assert.throws(() => sdk.colorsApart(2, { lightness: 2 }), invalid);
});

test("page palettes, shipped palettes and color maps", async () => {
  const sdk = await loadArgand(wasm);
  const pages = sdk.pagePalettes(), shipped = sdk.shippedPalettes();
  assert.deepEqual([pages.length, pages[0].name, shipped.length], [9, "velvet", 48]);
  assert.deepEqual(sdk.pagePalette("tidal"), pages[1]);
  assert.throws(() => sdk.pagePalette("nowhere"), invalid);
  assert.deepEqual(sdk.shippedPalette(shipped[47].id), shipped[47]);
  assert.throws(() => sdk.shippedPalette("nowhere"), invalid);
  const { colors, background, ink } = shipped[0];
  const made = sdk.makePagePalette(colors, background, ink);
  assert.equal(new Set(Object.values(made.roles).map(String)).size, 16);
  assert.equal(made.name, undefined);
  assert.throws(() => sdk.makePagePalette([]), invalid);

  const { deep } = pages[0].roles, story = sdk.createColorStory(pages[0], pages[1]);
  assert.deepEqual(story.apply(deep), pages[1].roles.deep);
  const tree = sdk.createTree();
  const shown = () => {
    tree.publish({ columns: 4, rows: 2 });
    return tree.frame.cell({ x: 1, y: 1 }).style.background;
  };
  const panel = tree.mountPanel({ fill: deep });
  assert.deepEqual(shown(), deep);
  tree.setColorMap(story);
  assert.deepEqual(shown(), pages[1].roles.deep);
  tree.setOwnColors(panel, true);
  assert.deepEqual(shown(), deep);
  tree.setOwnColors(panel, false);
  assert.deepEqual(shown(), pages[1].roles.deep);
  assert.throws(() => story.close(), { nativeName: "ARGAND_RESULT_WRONG_PHASE" });
  tree.setColorMap();
  assert.deepEqual(shown(), deep);
  tree.setColorMap(story);
  tree.close();
  story.close();
  assert.throws(() => story.apply(deep), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
  assert.throws(() => sdk.createColorMap([]), invalid);
  assert.throws(() => sdk.createColorMap([[deep, ink], [deep, deep]]), invalid);
});

test("a glyph style for every picture of a tree", async () => {
  const sdk = await loadArgand(wasm), tree = sdk.createTree();
  try {
    tree.mountDigits({ value: 8n, face: "segments", foreground: [200, 210, 220, 255] });
    const drawn = picture(tree, 16, 8);
    assert.equal(tree.glyphStyle, "asDrawn");
    tree.glyphStyle = "braille";
    assert.equal(tree.glyphStyle, "braille");
    const dots = picture(tree, 16, 8);
    assert.notEqual(dots, drawn);
    assert.match(dots, /^[\s⠀-⣿]*[⠁-⣿][\s⠀-⣿]*$/);
    assert.throws(() => { tree.glyphStyle = "letters"; }, invalid);
  } finally {
    tree.close();
  }
});

test("a color is picked by key, copied, and set by the program", async () => {
  const sdk = await loadArgand(wasm), tree = sdk.createTree();
  try {
    const node = tree.mountColorPicker(blue, {}, interactive);
    tree.publish({ columns: 90, rows: 28 });
    tree.setFocus(node);
    assert.match(picture(tree, 90, 28), /chroma across, lightness up/);
    assert.deepEqual(tree.pickedColor(node), blue);
    key(tree, NamedKey.right);
    const moved = next(sdk, tree);
    assert.deepEqual(moved.changes, ["changed"]);
    assert.deepEqual(moved.color, tree.pickedColor(node));
    assert.ok(moved.color.channels[1] > 0.13 && moved.palette === undefined);
    key(tree, 99, 4);
    const copied = next(sdk, tree);
    assert.deepEqual([copied.changes, copied.text], [["copied"], sdk.formatColor(moved.color)]);
    tree.setPickedColor(node, sdk.parseColor("#ff8800"));
    assert.equal(next(sdk, tree), undefined);
    assert.match(picture(tree, 90, 28), /#ff8800/);
  } finally {
    tree.close();
  }
});

test("a picker made over, and what it refuses", async () => {
  const sdk = await loadArgand(wasm), tree = sdk.createTree();
  try {
    const mine = { id: "mine", name: "Harbour", group: "", note: "", colors: [[0x11, 0x22, 0x33, 255], [0x44, 0x55, 0x66, 255]] };
    const node = tree.mountColorPicker(blue, { parts: ["palettes", "hints"], palettes: [mine], paletteSets: ["own", "pages"],
      give: true, given: 1, page: sdk.pagePalette("ember"), words: { give: "u: take it" } }, interactive);
    tree.publish({ columns: 90, rows: 20 });
    tree.setFocus(node);
    const said = picture(tree, 90, 20);
    for (const words of ["Harbour", "#445566", "Velvet Circuitry", "u: take it"]) assert.ok(said.includes(words), `${words} in\n${said}`);
    key(tree, "u".codePointAt(0));
    const given = next(sdk, tree);
    assert.deepEqual([given.changes, given.palette], [["given"], 0]);
    tree.configureColorPicker(node, { form: "strip", spaces: [ColorSpace.hsl], gamut: GamutPolicy.reduceChroma, opaque: true });
    assert.equal(tree.pickedColor(node).space, ColorSpace.hsl);
    for (const refused of [{ channel: 5 }, { form: "round" }, { parts: ["sky"] }, { gamut: GamutPolicy.reject },
      { words: { nothing: "word" } }, { palettes: [{ ...mine, colors: [] }] }]) {
      assert.throws(() => tree.configureColorPicker(node, refused), invalid, JSON.stringify(refused));
    }
    assert.throws(() => sdk.decodeColorPickerIntent({ source: node, kind: 1, payload: new Uint8Array() }), invalid);
  } finally {
    tree.close();
  }
  // The names stand in the order of the library's words.
  assert.equal(colorPickerWords.length, Number(sdk.raw.constant("ARGAND_COLOR_WORDS")));
  for (const [word, stock] of [["hex", "hex"], ["title", "COLOR"], ["hintSwatches", undefined], ["badNumber", "takes a number."]]) {
    const said = sdk.colorPickerWord(word).split("\n")[0];
    if (stock) assert.equal(said, stock);
    else assert.ok(said.length);
  }
});
