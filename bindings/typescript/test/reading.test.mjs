import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand, readingStates, roles } from "../dist/index.js";

// What the screen says, after tests/consumer/reading.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("a reading tells the screen, and names come from the program", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    assert.throws(() => tree.read(), { code: 6 });
    const button = tree.mountButton("Save", { focusable: true });
    tree.publish({ columns: 12, rows: 1 });
    tree.setFocus(button);
    const reading = tree.read({ frontOnly: true });
    assert.equal(reading.text, 'button "Save", focused\n');
    const [item] = reading.items;
    assert.ok(tree.sameNode(item.node, button));
    assert.deepEqual([item.role, item.states, item.name, item.value, item.level, item.bounds.size.rows, item.places],
      ["button", ["focused"], "Save", "", 0, 1, 0]);
    tree.setName(button, "Save the draft");
    assert.equal(tree.name(button), "Save the draft");
    assert.equal(tree.read().items[0].name, "Save the draft");
    assert.equal(item.name, "Save");
    assert.throws(() => tree.setName(button, Uint8Array.of(0xff)), { code: 1 });
    tree.setName(button, "");
    assert.equal(tree.name(button), "");
  } finally {
    tree.close();
  }
});

test("roles and states stand in the order of the C values", async () => {
  const sdk = await loadArgand(source);
  const constant = name => Number(sdk.raw.constant(name));
  const upper = name => name.replace(/[A-Z]/g, "_$&").toUpperCase();
  roles.forEach((role, at) => assert.equal(constant(`ARGAND_ROLE_${upper(role)}`), at, role));
  readingStates.forEach((state, bit) => assert.equal(constant(`ARGAND_READING_${upper(state)}`), 1 << bit, state));
});

test("a scene is read with the names it gives", async () => {
  const sdk = await loadArgand(source);
  const scene = sdk.createScene();
  try {
    scene.command([{ op: "label", id: "l", text: "12 %", says: "Load" }]);
    assert.throws(() => scene.read(), { code: 6 });
    scene.render({ columns: 12, rows: 1 });
    const { items } = scene.read();
    assert.deepEqual(items.map(item => [item.role, item.name, item.node]), [["text", "Load", undefined]]);
  } finally {
    scene.close();
  }
});
