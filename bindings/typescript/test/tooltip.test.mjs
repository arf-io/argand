import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand } from "../dist/index.js";

// Tooltips, after tests/consumer/tooltip.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const size = { columns: 30, rows: 6 };

function screen(tree, tooltips) {
  const host = tree.mountTooltips(tooltips);
  const column = tree.mountBoxLayout({ kind: "column", fallback: { columns: { min: 21, max: 21 }, rows: { min: 1, max: 1 } } },
    { parent: host });
  const interactive = { parent: column, focusable: true, hitTestable: true };
  return { host, save: tree.mountButton("Save", interactive), open: tree.mountButton("Open", interactive) };
}

function at(tree, now) {
  tree.tick(now);
  tree.publish(size);
}

function rest(tree, now, x, y) {
  tree.dispatch(now, { kind: EventKind.pointerMove, pointer: 1n, at: { x, y }, button: 0, pressed: 0 });
}

test("a tip shows after a rest, moves on at once, and goes when the pointer leaves", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const { host, save, open } = screen(tree, {});
    tree.setTooltip(host, save, "Save the file");
    tree.setTooltip(host, open, "Open");
    at(tree, 0n);
    rest(tree, 1_000_000n, 3, 0);
    at(tree, 1_000_000n);
    assert.deepEqual(tree.tooltips(host), { showing: undefined, waiting: save, tips: 2 });
    at(tree, 1_500_000n);
    assert.deepEqual(tree.tooltips(host).showing, save);
    assert.equal(tree.frame.cell({ x: 1, y: 1 }).glyph, "S");
    rest(tree, 1_600_000n, 3, 1);
    at(tree, 1_600_000n);
    assert.deepEqual(tree.tooltips(host).showing, open);
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "O");
    rest(tree, 1_700_000n, 25, 4);
    at(tree, 1_700_000n);
    assert.deepEqual(tree.tooltips(host), { showing: undefined, waiting: undefined, tips: 2 });
    tree.setTooltip(host, open, "");
    assert.equal(tree.tooltips(host).tips, 1);
  } finally {
    tree.close();
  }
});

test("a tip below, wrapped to its width, and what is refused", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const { host, save, open } = screen(tree, { width: 8, below: true, delayUs: 10n });
    tree.setTooltip(host, open, "Open a file");
    at(tree, 0n);
    rest(tree, 100n, 3, 1);
    at(tree, 100n);
    at(tree, 110n);
    assert.deepEqual([tree.frame.cell({ x: 1, y: 2 }).glyph, tree.frame.cell({ x: 1, y: 3 }).glyph], ["O", "f"]);
    tree.configureTooltips(host, { width: 40, below: true });
    at(tree, 200n);
    assert.equal(tree.frame.cell({ x: 8, y: 2 }).glyph, "f");
    assert.throws(() => tree.setTooltip(host, host, "itself"));
    assert.throws(() => tree.tooltips(save));
  } finally {
    tree.close();
  }
});
