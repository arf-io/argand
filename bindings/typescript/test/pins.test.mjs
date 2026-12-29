import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from tests/consumer/pins.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const { availableComponents } = await loadArgand(wasm);
const spatialOnly = { skip: !availableComponents.includes("spatial") && "requires the spatial component" };
const cube = "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
  + "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

test("words follow points of a model and hide behind its body", spatialOnly, async () => {
  const sdk = await loadArgand(wasm);
  const mesh = sdk.spatial.decodeOBJ(cube), tree = sdk.createTree();
  try {
    const pins = tree.mountPins({ gap: 1 });
    tree.mountModelView({ mesh }, { parent: pins });
    const front = tree.mountPin(pins, { point: { x: 0, y: 0, z: 1 }, side: "right" });
    tree.mountLabel("door", { parent: front });
    const back = tree.mountPin(pins, { point: { x: 0, y: 0, z: -1 }, rank: -3 });
    tree.mountLabel("yard", { parent: back });
    assert.equal(tree.pinReport(front).state, "nowhere");
    tree.tick(0n);
    tree.publish({ columns: 40, rows: 16 });
    const shown = tree.pinReport(front), hidden = tree.pinReport(back);
    assert.deepEqual([shown.state, shown.side, shown.at.size.columns, shown.at.size.rows], ["shown", "right", 4, 1]);
    assert.equal(tree.frame.cell(shown.at.origin).glyph, "d");
    assert.deepEqual([hidden.state, hidden.at, hidden.side], ["behind", undefined, undefined]);
    assert.ok(shown.depth > 0 && shown.depth < hidden.depth);

    tree.setPin(back, { point: { x: 0, y: 0, z: -1 }, through: true, over: true });
    tree.setPins(pins, { crowd: true });
    tree.publish({ columns: 40, rows: 16 });
    assert.equal(tree.pinReport(back).state, "shown");
    assert.throws(() => tree.mountPin(front, {}));
    assert.throws(() => tree.setPin(front, { side: "beside" }));
  } finally {
    tree.close();
    mesh.close();
  }
});
