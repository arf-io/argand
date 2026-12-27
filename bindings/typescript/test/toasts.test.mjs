import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand, ToastsCorner } from "../dist/index.js";

// Toasts, after tests/consumer/toasts.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("toasts stack cards in a corner, keep the older ones waiting, and are configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const node = tree.mountToasts({ gap: 1, margin: 1 }, { hitTestable: true });
    tree.mountButton("under", { parent: node });
    const size = { columns: 60, rows: 24 };
    const cards = ["One", "Two", "Three", "Four"].map((title, index) =>
      tree.postToast(node, { id: BigInt(index + 1), title, columns: 20 }));
    tree.publish(size);
    assert.deepEqual(tree.toasts(node), { shown: 3, waiting: 1 });
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "u");
    const newest = tree.geometry(cards[3]);
    assert.equal(newest.bounds.origin.x, 39);
    tree.postToast(node, { id: 9n, title: "Brief", columns: 20 }, 1000n);
    assert.deepEqual(tree.toasts(node), { shown: 3, waiting: 2 });
    tree.configureToasts(node, { corner: ToastsCorner.topStart, shown: 1 });
    tree.publish(size);
    assert.deepEqual(tree.toasts(node), { shown: 1, waiting: 4 });
    assert.throws(() => tree.configureToasts(node, { corner: 6 }));
    assert.throws(() => tree.postToast(node, { id: 0n }));
  } finally {
    tree.close();
  }
});
