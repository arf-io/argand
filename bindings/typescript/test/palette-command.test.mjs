import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, menuIntentKind, NamedKey } from "../dist/index.js";

// The command palette, after tests/consumer/palette_command.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("a command palette matches, chooses and is configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const items = [
      { label: "File" }, { label: "New", shortcut: "Ctrl+N", depth: 1, id: 1 }, { label: "Save", depth: 1, id: 2 },
      { label: "Save As", depth: 1, id: 3 }, { label: "View" }, { label: "Zoom", depth: 1, disabled: true },
      { label: "In", depth: 2, id: 5 }, { label: "Help", id: 6 },
    ];
    const node = tree.mountPaletteCommand({ items, placeholder: "Find", ascii: true },
      { focusable: true, hitTestable: true });
    tree.publish({ columns: 40, rows: 10 });
    tree.setFocus(node);
    assert.deepEqual(tree.paletteCommand(node), { commands: 5, matches: 5, highlighted: 1 });
    tree.setPaletteQuery(node, "sav");
    assert.deepEqual(tree.paletteMatches(node), [2, 3]);
    tree.dispatch(0n, { kind: EventKind.text, text: "a" });
    assert.equal(tree.paletteQuery(node), "sava");
    for (const code of [NamedKey.backspace, NamedKey.down, NamedKey.enter])
      tree.dispatch(0n, { kind: EventKind.key, key: { code, modifiers: 0 } });
    let chosen;
    for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
      if (intent.kind === menuIntentKind) chosen = sdk.decodeMenuIntent(intent);
      tree.popIntent();
    }
    assert.deepEqual(chosen, { id: 3n, index: 3 });
    tree.setPaletteQuery(node, "zi");
    assert.deepEqual(tree.paletteCommand(node), { commands: 5, matches: 1, highlighted: undefined });
    tree.configurePaletteCommand(node, { items: [{ label: "Zip", id: 9 }] });
    assert.deepEqual(tree.paletteCommand(node), { commands: 1, matches: 1, highlighted: 0 });
    assert.throws(() => tree.setPaletteQuery(node, "two\nlines"));
    assert.throws(() => tree.configurePaletteCommand(node, { items: [{ label: "Deep", depth: 1 }] }));
    assert.equal(tree.paletteQuery(node), "zi");
  } finally {
    tree.close();
  }
});
