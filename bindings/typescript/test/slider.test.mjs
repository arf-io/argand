import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, NamedKey, sliderIntentKind } from "../dist/index.js";

// Sliders, after tests/consumer/slider.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("sliders step, drag, hold a range and refuse what is not in it", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const slider = tree.mountSlider({ maximum: 10, step: 1, value: 3, showValue: true }, { focusable: true, hitTestable: true });
    let size = { columns: 24, rows: 1 };
    const changes = () => {
      const seen = [];
      for (let intent = tree.peekIntent(); intent; intent = tree.peekIntent()) {
        if (intent.kind === sliderIntentKind) seen.push(sdk.decodeSliderIntent(intent));
        tree.popIntent();
      }
      return seen;
    };
    const key = code => tree.dispatch(0n, { kind: EventKind.key, key: { code, modifiers: 0 } });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 6, y: 0 }).glyph, "\u25cf");
    assert.equal(tree.frame.cell({ x: 22, y: 0 }).glyph, "3");
    tree.setFocus(slider);
    tree.publish(size);
    key(NamedKey.right);
    assert.deepEqual(changes(), [{ value: 4, high: 4, thumb: 0, done: true }]);
    tree.dispatch(0n, { kind: EventKind.pointerDown, pointer: 1n, at: { x: 10, y: 0 }, button: 1, pressed: 1 });
    assert.deepEqual(tree.slider(slider), { value: 5, high: 5, thumb: 0, held: 1, typing: false });
    tree.dispatch(0n, { kind: EventKind.pointerUp, pointer: 1n, at: { x: 20, y: 0 }, button: 1, pressed: 0 });
    assert.deepEqual(changes(), [{ value: 5, high: 5, thumb: 0, done: false }, { value: 10, high: 10, thumb: 0, done: true }]);

    tree.configureSlider(slider, { maximum: 100, value: 20, high: 80, range: true });
    size = { columns: 21, rows: 1 };
    tree.publish(size);
    key(" ".codePointAt(0));
    key(NamedKey.pageUp);
    assert.deepEqual(changes(), [{ value: 20, high: 90, thumb: 1, done: true }]);
    tree.setSlider(slider, 30, 40);
    assert.deepEqual(changes(), []);
    assert.throws(() => tree.setSlider(slider, 50, 40));
    assert.throws(() => tree.configureSlider(slider, { minimum: 2, maximum: 1 }));
    assert.equal(tree.slider(slider).high, 40);
  } finally {
    tree.close();
  }
});
