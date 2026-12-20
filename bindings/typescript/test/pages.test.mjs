import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, pagesIntentKind } from "../dist/index.js";

// Page numbers, after tests/consumer/pages.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("page numbers turn, fold what does not fit, and are configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const node = tree.mountPages({ count: 5 }, { focusable: true, hitTestable: true });
    let size = { columns: 40, rows: 3 };
    const press = x => {
      tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x, y: 0 }, button: 1, pressed: 1 });
      tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x, y: 0 }, button: 1, pressed: 0 });
      tree.publish(size);
    };
    const turned = () => {
      let page;
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === pagesIntentKind) page = sdk.decodePagesIntent(intent);
        tree.popIntent();
      }
      return page;
    };
    const glyph = x => tree.frame.cell({ x, y: 0 }).glyph;
    tree.publish(size);
    assert.deepEqual([glyph(1), glyph(4)], ["\u2039", "1"]);
    assert.deepEqual(tree.pages(node), { current: 0, count: 5 });
    press(10);
    assert.equal(turned(), 2);
    press(10);
    assert.equal(turned(), undefined);

    tree.configurePages(node, { count: 20, current: 9 });
    size = { columns: 30, rows: 3 };
    tree.publish(size);
    assert.equal(glyph(7), "\u2026");
    press(7);
    assert.equal(turned(), 4);

    tree.setPage(node, 19);
    assert.deepEqual(tree.pages(node), { current: 19, count: 20 });
    assert.throws(() => tree.setPage(node, 20));
    tree.configurePages(node, { count: 3, current: 99, ascii: true });
    tree.publish(size);
    assert.equal(glyph(1), "<");
    assert.equal(tree.pages(node).current, 2);
  } finally {
    tree.close();
  }
});
