import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { damageReasons, loadArgand } from "../dist/index.js";

// What each publish changed, read through tree.damage(), after tests/consumer/damage.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("a tree says what each publish changed", async () => {
  const sdk = await loadArgand(wasm), tree = sdk.createTree();
  try {
    assert.deepEqual(tree.damage(), { generation: 0n, reason: "first", rects: [] });
    tree.mountDigits({ value: 8n, face: "segments", foreground: [200, 210, 220, 255] });
    const size = { columns: 16, rows: 8 };
    tree.publish(size);
    assert.deepEqual(tree.damage(), { generation: 1n, reason: "first", rects: [] });
    tree.glyphStyle = "braille";
    tree.publish(size);
    assert.deepEqual(tree.damage(), { generation: 2n, reason: "glyphs", rects: [] });
    tree.publish(size);
    assert.deepEqual(tree.damage(), { generation: 3n, reason: "explicit", rects: [] });
    tree.publish({ columns: 18, rows: 8 });
    assert.equal(tree.damage().reason, "resize");
  } finally {
    tree.close();
  }
  assert.equal(damageReasons.length, 16);
  assert.equal(damageReasons[0], "partial");
  assert.equal(damageReasons.at(-1), "gap");
});
