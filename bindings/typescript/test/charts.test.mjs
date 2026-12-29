import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, loadArgand } from "../dist/index.js";

// Expectations ported from charts() in tests/consumer/skin.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const red = [255, 0, 0, 255], blue = [0, 0, 255, 255], clearInk = [17, 23, 30, 255];
const display = { focusable: false, hitTestable: false };
const unit = { x: { min: 0, max: 1 }, y: { min: 0, max: 1 } };

function row(tree, y, expected) {
  assert.deepEqual(expected.map((_, x) => tree.frame.cell({ x, y }).glyph), expected, `row ${y}`);
}
const fg = (tree, x, y) => tree.frame.cell({ x, y }).style.foreground.slice(0, 3);

test("bars take slots, fills, gaps, growing and wiping reveals", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let options = { kind: "bars", data: [{ x: 0, y: 1, color: red }, { x: 1, y: 0.5, color: blue }], domain: unit,
      autoX: false, autoY: false, sampling: "braille", sampleColors: true, foreground: red, background: clearInk };
    const plot = tree.mountPlot(options, display);
    tree.publish({ columns: 4, rows: 1 });
    row(tree, 0, ["⣿", "⣿", "⣤", "⣤"]);
    options = { ...options, barFill: 1, barSnap: true, barGap: 2 };
    tree.setPlot(plot, options);
    tree.publish({ columns: 4, rows: 1 });
    row(tree, 0, ["⣿", "", "⣤", ""]);
    options = { ...options, barFill: 0.5, barGap: 0 };
    tree.setPlot(plot, options);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["", "⣿", "⣿", "", "", "⣤", "⣤", ""]);
    options = { ...options, reveal: { startUs: 0n, durationUs: 100n, style: "grow" } };
    tree.setPlot(plot, options);
    tree.tick(50n);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["", "⣤", "⣤", "", "", "⣀", "⣀", ""]);
    tree.setPlot(plot, { ...options, reveal: { ...options.reveal, style: "wipe" } });
    tree.tick(50n);
    tree.publish({ columns: 8, rows: 1 });
    row(tree, 0, ["", "⣿", "⣿", "", "", "", "", ""]);
    assert.throws(() => tree.setPlot(plot, { ...options, barFill: 1.5 }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    tree.close();
  }
});

test("pies take a start, direction, sweep, visible arc, rim inset and a host turn rule", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const base = { kind: "pie", data: [{ x: 0, y: 1, color: red }, { x: 1, y: 1, color: blue }], sampling: "braille",
      sampleColors: true, background: clearInk };
    const plot = tree.mountPlot(base, display);
    const size = { columns: 8, rows: 4 };
    tree.publish(size);
    assert.deepEqual([fg(tree, 5, 1), fg(tree, 2, 1)], [red.slice(0, 3), blue.slice(0, 3)]);
    tree.setPlot(plot, { ...base, startDegrees: 180 });
    tree.publish(size);
    assert.deepEqual([fg(tree, 5, 1), fg(tree, 2, 1)], [blue.slice(0, 3), red.slice(0, 3)]);
    tree.setPlot(plot, { ...base, counterclockwise: true });
    tree.publish(size);
    assert.deepEqual(fg(tree, 2, 1), red.slice(0, 3));
    tree.setPlot(plot, { ...base, sweepDegrees: 180 });
    tree.publish(size);
    assert.deepEqual([fg(tree, 5, 0), fg(tree, 5, 3)], [red.slice(0, 3), blue.slice(0, 3)]);
    assert.equal(tree.frame.cell({ x: 2, y: 1 }).glyph, "");
    tree.setPlot(plot, { ...base, sweepDegrees: 180, visibleDegrees: 90 });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 5, y: 3 }).glyph, "");
    tree.setPlot(plot, base);
    tree.publish(size);
    assert.notEqual(tree.frame.cell({ x: 7, y: 1 }).glyph, "");
    tree.setPlot(plot, { ...base, rimInset: 2 });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 7, y: 1 }).glyph, "");
    assert.throws(() => tree.setPlot(plot, { ...base, sweepDegrees: 400 }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    // A host turn rule mirrors the circle: the first slice moves to the left half.
    let turns = 0;
    tree.setPlot(plot, { ...base, turn: offset => {
      turns++;
      const turn = Math.atan2(offset.x, -offset.y) / (2 * Math.PI);
      return (1 - (turn < 0 ? turn + 1 : turn)) % 1;
    } });
    tree.publish(size);
    assert.ok(turns > 0);
    assert.deepEqual([fg(tree, 2, 1), fg(tree, 5, 1)], [red.slice(0, 3), blue.slice(0, 3)]);
  } finally {
    tree.close();
  }
});

test("scatter marks land on sample centers and draw plus marks; a plot ink callback recolors data", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let points = { kind: "scatter", data: [{ x: 0.9, y: 1 }], domain: unit, autoX: false, autoY: false,
      sampling: "braille", foreground: red, background: clearInk };
    const plot = tree.mountPlot(points, display);
    tree.publish({ columns: 4, rows: 1 });
    assert.equal(tree.frame.cell({ x: 3, y: 0 }).glyph, "⠈");
    points = { ...points, sampleCenters: true };
    tree.setPlot(plot, points);
    tree.publish({ columns: 4, rows: 1 });
    assert.equal(tree.frame.cell({ x: 3, y: 0 }).glyph, "⠁");
    points = { ...points, data: [{ x: 3 / 7, y: 2 / 3 }], marker: "plus" };
    tree.setPlot(plot, points);
    tree.publish({ columns: 4, rows: 1 });
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "⠺");
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).glyph, "⠂");
    const seen = [];
    tree.setPlot(plot, { ...points, ink: { color(at, ink) { seen.push([at.index, ink]); return blue; } } });
    tree.publish({ columns: 4, rows: 1 });
    assert.deepEqual(seen, [[0, red]]);
    assert.deepEqual(fg(tree, 1, 0), blue.slice(0, 3));
    tree.setPlot(plot, { ...points, ink: { color() { throw new Error("no ink"); } } });
    assert.throws(() => tree.publish({ columns: 4, rows: 1 }), error => error instanceof CallError
      && error.callbacks[0].phase === "plotInk");
  } finally {
    tree.close();
  }
});

test("a number keeps its shape in a tall field, or fills it when asked", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const number = { value: 62n, foreground: red, background: clearInk, face: "segments", stroke: 4, sampling: "braille" };
    const node = tree.mountDigits(number, display);
    const rows = options => {
      tree.setDigits(node, { ...number, ...options });
      tree.publish({ columns: 18, rows: 24 });
      const found = [];
      for (let y = 0; y < 24; y++) for (let x = 0; x < 18; x++)
        if (tree.frame.cell({ x, y }).glyph && found.at(-1) !== y) found.push(y);
      return found;
    };
    const kept = rows({});
    assert.ok(kept.length <= 10 && Math.abs(kept[0] - (23 - kept.at(-1))) <= 1, String(kept));
    assert.deepEqual(rows({ fit: "fill" }), [...Array(24).keys()]);
    assert.equal(rows({ across: "start", down: "end" }).at(-1), 23);
    for (const wrong of [{ fit: "stretch" }, { across: "left" }, { down: "bottom" }])
      assert.throws(() => tree.setDigits(node, { ...number, ...wrong }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    tree.close();
  }
});

test("segment digits take the room there is and take ink from a host callback on a cadence", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let calls = 0;
    const ink = { repaintUs: 100n, color(segment) {
      calls++;
      const color = segment.slot ? [...blue] : [...red];
      if (segment.now >= 100n) color[1] = 200;
      return color;
    } };
    let number = { value: 7n, foreground: red, background: clearInk, face: "segments", minimumDigits: 2,
      sampling: "braille", ink };
    const digits = tree.mountDigits(number, display);
    tree.tick(0n);
    assert.equal(tree.nextUpdate, 100n);
    tree.publish({ columns: 8, rows: 3 });
    assert.equal(calls, 9);
    row(tree, 0, ["⣤", "⠛", "⣤", "", "", "⠛", "⣤", ""]);
    row(tree, 1, ["⠛", "", "⠛", "", "", "", "⠛", ""]);
    row(tree, 2, ["⠛", "⣤", "⠛", "", "", "", "⠛", ""]);
    assert.deepEqual([fg(tree, 0, 0), fg(tree, 6, 2)], [red.slice(0, 3), blue.slice(0, 3)]);
    tree.tick(100n);
    assert.equal(tree.time, 100n);
    tree.publish({ columns: 8, rows: 3 });
    assert.deepEqual(fg(tree, 0, 0), [255, 200, 0]);
    number = { ...number, stroke: 4 };
    tree.setDigits(digits, number);
    tree.tick(200n, "reduced");
    assert.equal(tree.nextUpdate, undefined);
    tree.publish({ columns: 16, rows: 6 });
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).glyph, "⣿");
    assert.equal(tree.frame.cell({ x: 0, y: 1 }).glyph, "⣿");
    assert.equal(tree.frame.cell({ x: 2, y: 2 }).glyph, "");
    // The strokes face takes a caller glyph, and zero padding widens it.
    const live = sdk.raw.liveCallbacks;
    tree.setDigits(digits, { value: 7n, foreground: red, background: clearInk, minimumDigits: 2, glyph: "▓" });
    assert.equal(sdk.raw.liveCallbacks, live - 1);
    tree.publish({ columns: 8, rows: 5 });
    row(tree, 0, ["▓", "▓", "▓", "", "▓", "▓", "▓", ""]);
    row(tree, 1, ["▓", "", "▓", "", "", "", "▓", ""]);
    assert.throws(() => tree.setDigits(digits, { value: 7n, minimumDigits: 20 }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    tree.close();
  }
});

test("a cells face draws each character from host cells colored by segment ink", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const cells = { columns: 2, rows: 1, gap: 1, cell: (character, x) => ({ glyph: x ? character : "<", segment: x }) };
    const ink = { color: segment => segment.segment ? blue : red };
    tree.mountDigits({ value: 0n, text: "ab", face: "cells", cells, ink, foreground: red, background: clearInk }, display);
    tree.publish({ columns: 5, rows: 1 });
    row(tree, 0, ["<", "a", "", "<", "b"]);
    assert.deepEqual([fg(tree, 0, 0), fg(tree, 1, 0)], [red.slice(0, 3), blue.slice(0, 3)]);
  } finally {
    tree.close();
  }
});

test("a mounted plot ground takes a host mix that lives as long as the options", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const live = sdk.raw.liveCallbacks;
    let mixes = 0;
    const options = { kind: "bars", data: [{ x: 0, y: 1 }], domain: unit, autoX: false, autoY: false, sampling: "cell",
      foreground: red, background: clearInk, ground: { kind: "fill", inkAlpha: 0.5, mix: { mix() { mixes++; return [7, 8, 9, 255]; } } } };
    const plot = tree.mountPlot(options, display);
    assert.equal(sdk.raw.liveCallbacks, live + 1);
    tree.publish({ columns: 1, rows: 1 });
    assert.ok(mixes > 0);
    const cell = tree.frame.cell({ x: 0, y: 0 });
    assert.ok(cell.style.foreground.slice(0, 3).join() === "7,8,9" || cell.style.background.slice(0, 3).join() === "7,8,9");
    tree.setPlot(plot, { ...options, ground: { kind: "fill" } });
    assert.equal(sdk.raw.liveCallbacks, live);
  } finally {
    tree.close();
  }
});
