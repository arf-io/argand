import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand } from "../dist/index.js";

// Popovers, after tests/consumer/popover.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const dismiss = 0x4e4d0001;

test("a popover stands beside its anchor, follows its options, and asks to close on a press outside", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const stack = tree.mountModalStack();
    const column = tree.mountBoxLayout({ kind: "column", fallback: { columns: { min: 10, max: 10 }, rows: { min: 1, max: 1 } } },
      { parent: stack });
    const interactive = { parent: column, focusable: true, hitTestable: true };
    const save = tree.mountButton("Save", interactive), open = tree.mountButton("Open", interactive);
    const pop = tree.pushPopover(stack, { anchor: save });
    assert.equal(tree.popoverPlaced(pop), undefined);
    const yes = tree.mountButton("Yes", { parent: pop, focusable: true, hitTestable: true });
    const size = { columns: 30, rows: 8 };
    tree.publish(size);
    const below = tree.popoverPlaced(pop);
    assert.deepEqual([below.rect.x, below.rect.y, below.side, below.moved, below.smaller], [0, 1, "below", false, false]);
    assert.equal(tree.frame.cell({ x: 1, y: 1 }).glyph, "Y");
    assert.deepEqual(tree.focus, yes);
    tree.setPopover(pop, { anchor: open, side: "right", size: { columns: 12, rows: 0 } });
    tree.publish(size);
    assert.deepEqual(tree.popoverPlaced(pop).rect, { x: 10, y: 1, columns: 12, rows: 1 });
    tree.setPopover(pop, { at: { origin: { x: 20, y: 3 }, size: { columns: 0, rows: 0 } } });
    tree.publish(size);
    assert.deepEqual([tree.popoverPlaced(pop).rect.x, tree.popoverPlaced(pop).rect.y], [20, 3]);
    tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x: 25, y: 6 }, button: 1, pressed: 1 });
    assert.equal(tree.peekIntent()?.kind, dismiss);
    tree.popIntent();
    tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x: 25, y: 6 }, button: 1, pressed: 0 });
    assert.throws(() => tree.setPopover(pop, { anchor: pop }));
    assert.throws(() => tree.setPopover(pop, { side: "inside" }));
    assert.equal(tree.dismissModal(stack), true);
  } finally {
    tree.close();
  }
});
