import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, menuIntentKind, NamedKey } from "../dist/index.js";

// The placement rule and the menu, after tests/consumer/placement.c and tests/consumer/menu.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const area = { x: 0, y: 0, columns: 40, rows: 12 };

test("the placement rule: sides, moves and refusals", async () => {
  const sdk = await loadArgand(source);
  assert.deepEqual(sdk.place({ x: 2, y: 1, columns: 6, rows: 1 }, 10, 4, area),
    { rect: { x: 2, y: 2, columns: 10, rows: 4 }, side: "below", moved: false, smaller: false });
  assert.deepEqual(sdk.place({ x: 39, y: 11, columns: 0, rows: 0 }, 8, 3, area),
    { rect: { x: 32, y: 8, columns: 8, rows: 3 }, side: "above", moved: true, smaller: false });
  assert.throws(() => sdk.place({ x: 0, y: 0, columns: 1, rows: 1 }, 0, 2, area));
});

test("a menu opens, chooses and closes", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const menu = tree.mountMenu({ items: [
      { label: "File", id: 1 }, { label: "New", shortcut: "^N", depth: 1, id: 10 }, { depth: 1, separator: true },
      { label: "Recent", depth: 1, id: 12 }, { label: "a.txt", depth: 2, id: 30, checked: true }, { label: "Help", id: 3 },
    ] }, { focusable: true, hitTestable: true });
    const size = { columns: 30, rows: 10 };
    const press = (x, y) => {
      tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x, y }, button: 1, pressed: 1 });
      tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x, y }, button: 1, pressed: 0 });
      tree.publish(size);
    };
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "F");
    press(2, 0);
    assert.deepEqual(tree.menu(menu), { open: 1, highlighted: undefined, active: true });
    assert.equal(tree.frame.cell({ x: 2, y: 2 }).glyph, "N");
    tree.dispatch(0n, { kind: EventKind.key, key: { code: NamedKey.down, modifiers: 0 } });
    assert.equal(tree.menu(menu).highlighted, 1);
    press(3, 2);
    let chosen;
    for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
      if (intent.kind === menuIntentKind) chosen = sdk.decodeMenuIntent(intent);
      tree.popIntent();
    }
    assert.deepEqual(chosen, { id: 10n, index: 1 });
    tree.openMenuAt(menu, 28, 9);
    assert.equal(tree.menu(menu).open, 1);
    tree.closeMenu(menu);
    tree.configureMenu(menu, { items: [{ label: "Go", id: 7 }], ascii: true });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "G");
    assert.throws(() => tree.configureMenu(menu, { items: [{ separator: true }] }));
  } finally {
    tree.close();
  }
});
