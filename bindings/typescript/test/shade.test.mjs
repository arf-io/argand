import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, loadArgand } from "../dist/index.js";

// Expectations ported from panel_background() in tests/consumer/shade.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const display = { focusable: false, hitTestable: false };

test("a panel background shades what is beneath it and draws under the frame", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let calls = 0;
    const tint = sample => {
      calls++;
      const [r, g, b] = sample.below.style.background;
      return { style: { ...sample.below.style, background: [r, g + 0x10, b, 255] } };
    };
    const back = tree.mountPanel({ fill: [0x30, 0, 0, 255] }, display);
    const white = { foreground: [255, 255, 255, 255], background: [0, 0, 0, 255] };
    const glass = tree.mountPanel({ framed: true, border: white, background: tint, titleInset: 2, title: "AB",
      titleStyle: { foreground: [255, 255, 255, 255], background: [0, 0, 0, 0] } }, { ...display, parent: back });
    tree.tick(0n);
    tree.publish({ columns: 6, rows: 4 });
    assert.equal(calls, 24);
    assert.deepEqual(tree.frame.cell({ x: 2, y: 2 }).style.background, [0x30, 0x10, 0, 255]);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "┌");
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "─");
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).glyph, "A");
    // Clearing the background releases the shade.
    const live = sdk.raw.liveCallbacks;
    tree.setPanel(glass, { framed: true, border: white });
    assert.equal(sdk.raw.liveCallbacks, live - 1);
    tree.publish({ columns: 6, rows: 4 });
    assert.equal(calls, 24);
    assert.deepEqual(tree.frame.cell({ x: 2, y: 2 }).style.background, [0x30, 0, 0, 255]);
  } finally {
    tree.close();
  }
});

test("surface and paint shades rewrite drawn cells and report a thrown cause", async () => {
  const sdk = await loadArgand(source);
  const frame = sdk.createOffscreenFrame({ columns: 4, rows: 1 });
  try {
    const surface = frame.surface();
    surface.glyph({ x: 0, y: 0 }, "a", 1, { foreground: [200, 0, 0, 255], background: [0, 0, 40, 255] });
    surface.shade({ origin: { x: 0, y: 0 }, size: { columns: 2, rows: 1 } }, sample =>
      sample.below.glyph === "a" ? { glyph: "Z" } : { style: { ...sample.below.style, background: [1, 2, 3, 255] } });
    assert.equal(frame.cell({ x: 0, y: 0 }).glyph, "Z");
    assert.deepEqual(frame.background({ x: 1, y: 0 }).color, [1, 2, 3, 255]);
    assert.throws(() => surface.shade({ origin: { x: 0, y: 0 }, size: { columns: 1, rows: 1 } }, () => { throw new Error("no"); }),
      error => error instanceof CallError && error.callbacks[0].phase === "shade");
  } finally {
    frame.close();
  }

  const tree = sdk.createTree();
  try {
    let at;
    tree.mountComponent({
      measure: () => ({ columns: 3, rows: 1 }),
      paint(paint, size) {
        at = [paint.now, paint.motion];
        paint.fill({ origin: { x: 0, y: 0 }, size }, [10, 10, 10, 255]);
        paint.shade({ origin: { x: 1, y: 0 }, size: { columns: 1, rows: 1 } }, () => ({ glyph: "#", columns: 1 }));
      },
    });
    tree.tick(7n, "reduced");
    tree.publish({ columns: 3, rows: 1 });
    assert.deepEqual(at, [7n, "reduced"]);
    assert.deepEqual([0, 1, 2].map(x => tree.frame.cell({ x, y: 0 }).glyph), ["", "#", ""]);
  } finally {
    tree.close();
  }
});
