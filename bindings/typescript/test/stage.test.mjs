import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from wrapping_item() and offset_layout() in tests/consumer/stage.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const display = { focusable: false, hitTestable: false };
const fixed = (columns, rows) => ({ columns: { min: columns, max: columns }, rows: { min: rows, max: rows } });

function screen(tree, columns, rows) {
  const panel = tree.mountPanel({ fill: [10, 12, 16, 255] }, display);
  return tree.mountBoxLayout({ kind: "stack", fallback: fixed(columns, rows) }, { ...display, parent: panel });
}

test("a stage item wraps its label over its rows, and one row by default", async () => {
  const sdk = await loadArgand(wasm);
  const empty = Object.fromEntries(Object.keys(sdk.defaultControlMarks()).map(key => [key, ""]));
  const style = { normal: { foreground: [200, 200, 200, 255], background: [0, 0, 0, 0] },
    focused: { foreground: [255, 255, 255, 255], background: [0, 0, 0, 0] },
    engaged: { foreground: [255, 255, 255, 255], background: [0, 0, 0, 0] }, marks: empty };
  for (const wrap of ["cluster", "none"]) {
    const tree = sdk.createTree();
    try {
      const slot = tree.mountBoxLayout({ kind: "stack", fallback: fixed(3, 2) }, { ...display, parent: screen(tree, 3, 2) });
      tree.mountItem("abcdef", false, { ...display, parent: slot }, { ...style, wrap });
      tree.publish({ columns: 3, rows: 2 });
      const glyph = (x, y) => tree.frame.cell({ x, y }).glyph;
      if (wrap === "cluster") assert.deepEqual([glyph(0, 0), glyph(0, 1), glyph(2, 1)], ["a", "d", "f"]);
      else assert.deepEqual([glyph(0, 0), glyph(0, 1)], ["a", ""]);
    } finally {
      tree.close();
    }
  }
});

test("a box layout offset shifts its children and clips what lands before the box", async () => {
  const sdk = await loadArgand(wasm);
  const tree = sdk.createTree();
  try {
    const layout = { kind: "stack", fallback: fixed(4, 3), offset: { x: -2, y: -1 } };
    const shifted = tree.mountBoxLayout(layout, { ...display, parent: screen(tree, 4, 2) });
    const column = tree.mountBoxLayout({ kind: "column" }, { ...display, parent: shifted });
    const ink = { foreground: [200, 200, 200, 255], background: [0, 0, 0, 0] };
    tree.mountLabel("abcd", { ...display, parent: column }, ink);
    tree.mountLabel("efgh", { ...display, parent: column }, ink);
    tree.publish({ columns: 4, rows: 2 });
    assert.deepEqual([0, 1, 2].map(x => tree.frame.cell({ x, y: 0 }).glyph), ["g", "h", ""]);
    tree.setBoxLayout(shifted, { ...layout, offset: { x: -9, y: 0 } });
    tree.publish({ columns: 4, rows: 2 });
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "");
  } finally {
    tree.close();
  }
});
