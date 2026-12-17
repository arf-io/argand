import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from tests/consumer/skin.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const ink = { foreground: [113, 194, 188, 255], background: [17, 23, 30, 255] };
const dim = { foreground: [41, 66, 70, 255], background: [17, 23, 30, 255] };
const display = { focusable: false, hitTestable: false };
const interactive = { focusable: true, hitTestable: true };
const column = { kind: "column", fallback: { growColumns: true } };

function row(tree, y, expected) {
  assert.deepEqual(expected.map((_, x) => tree.frame.cell({ x, y }).glyph), expected, `row ${y}`);
}

test("glyph, ramp, pattern, border and mark values follow the C constructors", async () => {
  const sdk = await loadArgand(source);
  assert.equal(sdk.glyph("█"), "█");
  for (const refused of ["ab", "漢"]) assert.throws(() => sdk.glyph(refused), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  assert.equal(sdk.glyphRamp("eighthsRight").length, 9);
  assert.deepEqual(sdk.glyphRamp("brailleRight").length, 3);
  assert.deepEqual(sdk.glyphRamp("ascii"), ["-", "#"]);
  const pattern = sdk.glyphPattern("─·_‾-━", 150000n);
  assert.equal(pattern.glyphs.length, 6);
  assert.equal(pattern.stepUs, 150000n);
  assert.equal(pattern.glyphs[5], "━");
  // Any number of glyphs, more than the eight a pattern once held.
  assert.deepEqual(sdk.glyphPattern("123456789").glyphs, [..."123456789"]);
  assert.throws(() => sdk.glyphPattern("a漢"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  assert.deepEqual(sdk.glyphPattern("").glyphs, []);
  assert.equal(sdk.borderGlyphs("rounded").topLeft, "╭");
  assert.equal(sdk.defaultControlMarks().checkboxOn, "[x] ");
});

test("progress draws stock eighths, braille, ASCII, reversed, vertical and caller ramps", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let options = { value: 21, maximum: 64, filled: ink, remaining: dim };
    const node = tree.mountProgress(options, display);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["█", "█", "▋", " ", " ", " ", " ", " "]);
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).style.foreground[0], ink.foreground[0]);
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).style.background[0], dim.background[0]);

    options = { ...options, ramp: "brailleRight", value: 20 };
    tree.setProgress(node, options);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["⣿", "⣿", "⡇", " ", " ", " ", " ", " "]);
    assert.deepEqual(tree.progress(node).ramp, sdk.glyphRamp("brailleRight"));

    options = { ...options, ramp: undefined, ascii: true };
    tree.setProgress(node, options);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["#", "#", "-", "-", "-", "-", "-", "-"]);

    options = { ...options, ascii: false, reversed: true, value: 32 };
    tree.setProgress(node, options);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, [" ", " ", " ", " ", "█", "█", "█", "█"]);
    assert.equal(tree.progress(node).reversed, true);

    options = { ...options, vertical: true, value: 20 };
    tree.setProgress(node, options);
    tree.publish({ columns: 1, rows: 4 });
    assert.equal(tree.frame.cell({ x: 0, y: 3 }).glyph, "█");
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "▂");
    assert.equal(tree.frame.cell({ x: 0, y: 1 }).glyph, " ");

    options = { ...options, ramp: ["·", "◆"], vertical: false, reversed: false, value: 32 };
    tree.setProgress(node, options);
    tree.publish({ columns: 4, rows: 1 });
    row(tree, 0, ["◆", "◆", "·", "·"]);
    assert.deepEqual(tree.progress(node).ramp, ["·", "◆"]);
    // Seventeen steps, more than the nine a ramp once held, resolve a sixteenth of a cell.
    const seventeen = [..."abcdefghijklmnopq"];
    tree.setProgress(node, { ...options, ramp: seventeen, value: 41 });
    tree.publish({ columns: 2, rows: 1 });
    row(tree, 0, ["q", "e"]);
    assert.deepEqual(tree.progress(node).ramp, seventeen);
    tree.setProgress(node, options);
    tree.publish({ columns: 4, rows: 1 });
    assert.throws(() => tree.setProgress(node, { ...options, ramp: ["·"] }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => tree.setProgress(node, { ...options, ramp: ["·", "漢"] }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    tree.publish({ columns: 4, rows: 1 });
    row(tree, 0, ["◆", "◆", "·", "·"]);
  } finally {
    tree.close();
  }
});

test("scrollbar, cursor and wait draw stock strokes, focus strokes, caller glyphs and ASCII", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const box = tree.mountBoxLayout(column, display);
    let options = { content: 40, viewport: 10, offset: 30, thumb: ink, track: dim };
    const bar = tree.mountScrollbar(options, { ...interactive, parent: box });
    const cursor = tree.mountCursor({ style: ink, visible: true, glyph: "▁" }, { ...display, parent: box });
    tree.mountWait({ style: ink, phaseUs: 10n, frames: { glyphs: "◐◓◑◒◇" } }, { ...display, parent: box });
    tree.tick(0n);
    tree.publish({ columns: 8, rows: 3 });
    row(tree, 0, ["─", "─", "─", "─", "─", "─", "█", "█"]);
    assert.equal(tree.frame.cell({ x: 0, y: 1 }).glyph, "▁");
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "◐");
    tree.tick(40n);
    tree.publish({ columns: 8, rows: 3 });
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "◇");
    tree.setFocus(bar);
    tree.publish({ columns: 8, rows: 3 });
    row(tree, 0, ["━", "━", "━", "━", "━", "━", "█", "█"]);

    options = { ...options, thumbGlyph: "▓", trackGlyph: "░", focusedThumbGlyph: "◆" };
    tree.setScrollbar(bar, options);
    tree.publish({ columns: 8, rows: 3 });
    row(tree, 0, ["░", "░", "░", "░", "░", "░", "◆", "◆"]);
    assert.deepEqual(tree.scrollbar(bar), { ...options, vertical: false });
    tree.setFocus(undefined);
    tree.publish({ columns: 8, rows: 3 });
    assert.equal(tree.frame.cell({ x: 7, y: 0 }).glyph, "▓");

    options = { content: 40, viewport: 10, offset: 0, thumb: ink, track: dim, ascii: true };
    tree.setScrollbar(bar, options);
    tree.setFocus(bar);
    tree.publish({ columns: 8, rows: 3 });
    row(tree, 0, ["@", "@", ".", ".", ".", ".", ".", "."]);
    tree.setScrollbar(bar, { ...options, vertical: true, ascii: false });
    tree.setFocus(undefined);
    tree.publish({ columns: 8, rows: 10 });
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "█");
    assert.equal(tree.frame.cell({ x: 0, y: 7 }).glyph, "│");
    assert.throws(() => tree.setCursor(cursor, { style: ink, visible: true, glyph: "ab" }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    tree.close();
  }
});

test("rule and panel draw travelling patterns, border presets and single strokes", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const box = tree.mountBoxLayout(column, display);
    const ruleOptions = { style: ink, pattern: { glyphs: "─·_‾-━", stepUs: 150n } };
    const rule = tree.mountRule(ruleOptions, { ...display, parent: box });
    let frame = { framed: true, border: ink, glyphs: "rounded" };
    const panel = tree.mountPanel(frame, { ...display, parent: box });
    tree.mountRule({ style: ink }, { ...display, parent: panel });
    tree.tick(0n);
    assert.equal(tree.nextUpdate, 150n);
    tree.publish({ columns: 8, rows: 4 });
    row(tree, 0, ["─", "·", "_", "‾", "-", "━", "─", "·"]);
    row(tree, 1, ["╭", "─", "─", "─", "─", "─", "─", "╮"]);
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "│");
    assert.equal(tree.frame.cell({ x: 1, y: 2 }).glyph, "─");
    row(tree, 3, ["╰", "─", "─", "─", "─", "─", "─", "╯"]);

    tree.tick(310n);
    tree.publish({ columns: 8, rows: 4 });
    row(tree, 0, ["_", "‾", "-", "━", "─", "·", "_", "‾"]);
    assert.equal(tree.nextUpdate, 450n);
    tree.tick(450n, "reduced");
    tree.publish({ columns: 8, rows: 4 });
    row(tree, 0, ["─", "·", "_", "‾", "-", "━", "─", "·"]);
    assert.equal(tree.nextUpdate, undefined);

    tree.setRule(rule, { style: ink });
    frame = { ...frame, glyphs: { topLeft: "◆", horizontal: "═" } };
    tree.setPanel(panel, frame);
    tree.tick(460n);
    assert.equal(tree.nextUpdate, undefined);
    tree.publish({ columns: 8, rows: 4 });
    assert.equal(tree.frame.cell({ x: 3, y: 0 }).glyph, "─");
    row(tree, 1, ["◆", "═", "═", "═", "═", "═", "═", "┐"]);
    assert.throws(() => tree.setPanel(panel, { ...frame, glyphs: { vertical: "漢" } }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => tree.setRule(rule, { pattern: { glyphs: ["-", "漢"] } }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    // Ten glyphs, more than the eight a pattern once held, repeat along the rule.
    tree.setRule(rule, { style: ink, pattern: { glyphs: "0123456789" } });
    tree.publish({ columns: 12, rows: 4 });
    row(tree, 0, [..."012345678901"]);
  } finally {
    tree.close();
  }
});

test("control marks draw caller glyphs, reserve width, allow empty marks and configure in place", async () => {
  const sdk = await loadArgand(source);
  const base = { normal: dim, focused: ink, engaged: ink };
  const style = { ...base, marks: { buttonOpen: "▐", buttonClose: "▌", itemOff: "○ ", itemOn: "● ",
    checkboxOff: "□ ", checkboxOn: "■■ ", radioOff: "◇ ", radioOn: "◆ ", choiceDisabled: "× ",
    selectClosed: "▾ ", selectOpen: "▴ " } };
  const entries = [{ label: "One" }, { label: "Two", disabled: true }, { label: "Six" }];
  let tree = sdk.createTree();
  try {
    const box = tree.mountBoxLayout(column, display);
    const at = { ...interactive, parent: box };
    const button = tree.mountButton("Go", at, style);
    const item = tree.mountItem("It", true, at, style);
    const check = tree.mountCheckbox("Ck", false, at, style);
    tree.mountChoice({ kind: "radio", entries, selected: 0, style }, at);
    tree.mountChoice({ kind: "select", entries, selected: 2, style }, at);
    tree.publish({ columns: 8, rows: 7 });
    row(tree, 0, ["▐", "G", "o", "", "", "", "", "▌"]);
    row(tree, 1, ["●", " ", "I", "t"]);
    row(tree, 2, ["□", " ", "", "C", "k"]);
    row(tree, 3, ["◆", " ", "O", "n", "e"]);
    row(tree, 4, ["×", " ", "T", "w", "o"]);
    row(tree, 5, ["◇", " ", "S", "i", "x"]);
    row(tree, 6, ["▾", " ", "S", "i", "x"]);
    tree.setItem(item, false);
    tree.setCheckbox(check, true);
    tree.publish({ columns: 8, rows: 7 });
    row(tree, 1, ["○", " ", "I", "t"]);
    row(tree, 2, ["■", "■", " ", "C", "k"]);
    // Configure keeps the node and its state, and replaces the label and marks.
    tree.configureCheckbox(check, "Ok", { ...base, marks: { checkboxOn: "✓ ", checkboxOff: "· " } });
    tree.configureButton(button, "Run", base);
    tree.publish({ columns: 8, rows: 7 });
    assert.equal(tree.checkbox(check), true);
    row(tree, 2, ["✓", " ", "O", "k"]);
    row(tree, 0, ["[", "R", "u", "n", "", "", "", "]"]);
  } finally {
    tree.close();
  }

  const empty = Object.fromEntries(Object.keys(sdk.defaultControlMarks()).map(key => [key, ""]));
  tree = sdk.createTree();
  try {
    const box = tree.mountBoxLayout(column, display);
    const at = { ...interactive, parent: box };
    const bare = { ...base, marks: empty };
    tree.mountButton("Go", at, bare);
    tree.mountItem("It", true, at, bare);
    tree.mountChoice({ kind: "select", entries, selected: 0, style: bare }, at);
    tree.publish({ columns: 8, rows: 3 });
    row(tree, 0, ["G", "o", ""]);
    row(tree, 1, ["I", "t", ""]);
    row(tree, 2, ["O", "n", "e"]);
    assert.throws(() => tree.mountItem("It", true, at, { ...base, marks: { itemOn: "漢" } }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    tree.close();
  }
});

test("a lone combining mark is a valid one-column glyph and mounts as a cursor", async () => {
  const sdk = await loadArgand(source);
  // A lone mark measures as an isolated mark of one column, so the C constructor keeps it.
  assert.equal(sdk.glyph("́"), "́");
  assert.deepEqual(sdk.measureGlyph("́").columns, 1);
  const tree = sdk.createTree();
  try {
    const cursor = tree.mountCursor({ style: ink, visible: true, glyph: "́" }, display);
    assert.ok(cursor);
    tree.publish({ columns: 2, rows: 1 });
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "́");
    tree.setCursor(cursor, { style: ink, visible: true, glyph: "▁" });
    tree.publish({ columns: 2, rows: 1 });
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "▁");
  } finally {
    tree.close();
  }
});
