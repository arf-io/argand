import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { breadcrumbIntentKind, EventKind, loadArgand } from "../dist/index.js";

// Breadcrumbs, after tests/consumer/breadcrumb.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("a breadcrumb chooses a part, folds what does not fit into a list, and is configured", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const path = ["Home", "Projects", "Argand", "docs", "guide"];
    const node = tree.mountBreadcrumb({ parts: path }, { focusable: true, hitTestable: true });
    tree.mountButton("inside", { parent: node, focusable: true, hitTestable: true });
    let size = { columns: 50, rows: 8 };
    const press = (x, y) => {
      tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x, y }, button: 1, pressed: 1 });
      tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x, y }, button: 1, pressed: 0 });
      tree.publish(size);
    };
    const chosen = () => {
      let part;
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === breadcrumbIntentKind) part = sdk.decodeBreadcrumbIntent(intent);
        tree.popIntent();
      }
      return part;
    };
    const glyph = (x, y) => tree.frame.cell({ x, y }).glyph;
    tree.publish(size);
    assert.deepEqual([glyph(8, 0), glyph(1, 1)], ["P", "i"]);
    assert.deepEqual(tree.breadcrumb(node), { current: 4, hiddenFrom: 5, hiddenTo: 5, highlighted: undefined, open: false });
    press(20, 0);
    assert.equal(chosen(), 2);

    size = { columns: 30, rows: 8 };
    tree.publish(size);
    assert.equal(glyph(8, 0), "\u2026");
    press(8, 0);
    assert.deepEqual(tree.breadcrumb(node), { current: 2, hiddenFrom: 1, hiddenTo: 3, highlighted: 2, open: true });
    press(9, 2);
    assert.equal(chosen(), 1);

    tree.configureBreadcrumb(node, { parts: path.slice(0, 2), ascii: true });
    tree.publish(size);
    assert.equal(glyph(6, 0), ">");
    assert.throws(() => tree.configureBreadcrumb(tree.mountButton("x"), { parts: path }));
  } finally {
    tree.close();
  }
});
