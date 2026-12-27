import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { accordionIntentKind, EventKind, loadArgand, NamedKey } from "../dist/index.js";

// Accordions, after tests/consumer/accordion.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("an accordion opens and closes its sections by press, key and program, and is configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const titles = ["One", "Two", "Three"];
    const node = tree.mountAccordion({ titles, open: [0] }, { focusable: true, hitTestable: true });
    for (const text of ["first", "second", "third"]) tree.mountButton(text, { parent: node, focusable: true, hitTestable: true });
    const size = { columns: 30, rows: 8 };
    const press = (x, y) => {
      tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x, y }, button: 1, pressed: 1 });
      tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x, y }, button: 1, pressed: 0 });
      tree.publish(size);
    };
    const toggles = () => {
      const seen = [];
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === accordionIntentKind) seen.push(sdk.decodeAccordionIntent(intent));
        tree.popIntent();
      }
      return seen;
    };
    const glyph = (x, y) => tree.frame.cell({ x, y }).glyph;
    tree.publish(size);
    assert.deepEqual([glyph(3, 0), glyph(1, 1), glyph(3, 2)], ["O", "f", "T"]);
    press(3, 2);
    assert.deepEqual(toggles(), [{ index: 1, open: true }]);
    assert.equal(glyph(1, 3), "s");
    assert.deepEqual(tree.accordion(node), { current: 1, opened: 2 });
    tree.dispatch(0n, { kind: EventKind.key, key: { code: NamedKey.left, modifiers: 0 } });
    tree.publish(size);
    assert.deepEqual(toggles(), [{ index: 1, open: false }]);

    tree.configureAccordion(node, { titles, open: [2], single: true, ascii: true });
    tree.setSection(node, 0, true);
    tree.publish(size);
    assert.deepEqual(toggles(), []);
    assert.equal(tree.sectionOpen(node, 2), false);
    assert.equal(tree.sectionOpen(node, 0), true);
    assert.equal(glyph(1, 0), "v");
    assert.throws(() => tree.configureAccordion(node, { titles, open: [3] }), RangeError);
    assert.throws(() => tree.configureAccordion(node, { titles, open: [0, 1], single: true }));
    assert.throws(() => tree.setSection(node, 5, true));
    assert.throws(() => tree.sectionOpen(node, 5));
  } finally {
    tree.close();
  }
});
