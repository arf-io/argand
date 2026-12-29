import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, NamedKey, tabsIntentKind } from "../dist/index.js";

// Tabs, after tests/consumer/tabs.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("tabs select, put names that do not fit in a list, and are configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const tabs = tree.mountTabs({ names: ["One", "Two", "Three"] }, { focusable: true, hitTestable: true });
    let size = { columns: 30, rows: 6 };
    const press = (x, y) => {
      tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x, y }, button: 1, pressed: 1 });
      tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x, y }, button: 1, pressed: 0 });
      tree.publish(size);
    };
    const selected = () => {
      let page;
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === tabsIntentKind) page = sdk.decodeTabsIntent(intent);
        tree.popIntent();
      }
      return page;
    };
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 6, y: 0 }).glyph, "T");
    press(12, 0);
    assert.equal(selected(), 2);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: NamedKey.left, modifiers: 0 } });
    assert.equal(selected(), 1);

    size = { columns: 12, rows: 6 };
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 6, y: 0 }).glyph, "\u00bb");
    press(6, 0);
    assert.deepEqual(tree.tabs(tabs), { selected: 1, hidden: 1, highlighted: 1, open: true });
    press(3, 3);
    assert.equal(selected(), 2);

    tree.selectTab(tabs, 0);
    assert.equal(selected(), undefined);
    size = { columns: 30, rows: 6 };
    tree.configureTabs(tabs, { names: ["Left", "Right"], selected: 1, ascii: true });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 7, y: 0 }).glyph, "R");
    assert.throws(() => tree.configureTabs(tabs, { names: ["A"], selected: 2 }));
    assert.throws(() => tree.selectTab(tabs, 5));
  } finally {
    tree.close();
  }
});
