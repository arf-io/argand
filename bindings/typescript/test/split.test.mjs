import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, NamedKey, splitIntentKind } from "../dist/index.js";

// Splits, after tests/consumer/split.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("splits share the room, drag, step and go back, and refuse a share that is not above zero", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const split = tree.mountSplit({ shares: [1, 2], least: [3] }, { focusable: true, hitTestable: true });
    for (const text of ["left", "right"]) tree.mountLabel(text, { parent: split });
    let size = { columns: 21, rows: 2 };
    const moves = () => {
      const seen = [];
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === splitIntentKind) seen.push(sdk.decodeSplitIntent(intent));
        tree.popIntent();
      }
      return seen;
    };
    tree.publish(size);
    assert.deepEqual(tree.splitSizes(split), [7, 13]);
    assert.equal(tree.frame.cell({ x: 7, y: 0 }).glyph, "\u2502");
    tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x: 7, y: 0 }, button: 1, pressed: 1 });
    assert.deepEqual(tree.split(split), { parts: 2, edge: 0, held: 0 });
    tree.dispatch(0n, { kind: EventKind.pointerMove, pointer: 1n, at: { x: 12, y: 0 }, button: 0, pressed: 1 });
    tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x: 1, y: 0 }, button: 1, pressed: 0 });
    assert.deepEqual(moves(), [{ edge: 0, at: 12, done: false }, { edge: 0, at: 3, done: true }]);
    tree.publish(size);
    assert.deepEqual(tree.splitSizes(split), [3, 17]);
    assert.equal(tree.split(split).held, undefined);

    tree.setFocus(split);
    tree.publish(size);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: NamedKey.enter, modifiers: 0 } });
    assert.deepEqual(moves(), [{ edge: 0, at: 7, done: true }]);
    tree.setSplit(split, [1, 1]);
    tree.publish(size);
    assert.deepEqual([tree.splitSizes(split), moves()], [[10, 10], []]);

    tree.configureSplit(split, { stacked: true, ascii: true, doublePressUs: 250000n });
    size = { columns: 4, rows: 5 };
    tree.publish(size);
    assert.deepEqual(tree.splitSizes(split), [2, 2]);
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "-");

    assert.throws(() => tree.setSplit(split, [Number.NaN]));
    assert.throws(() => tree.configureSplit(split, { shares: [-1] }));
    assert.throws(() => tree.mountSplit({ shares: [1, 0] }, { parent: split }));
    assert.throws(() => sdk.decodeSplitIntent({ kind: splitIntentKind, payload: new Uint8Array([1]) }));
  } finally {
    tree.close();
  }
});
