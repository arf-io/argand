import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, loadArgand, NamedKey } from "../dist/index.js";

// Expectations ported from tests/consumer/modal.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const size = { columns: 10, rows: 5 };

test("a modal stack dims the base, places layers, captures pointers, scopes focus and restores it", async () => {
  const sdk = await loadArgand(wasm);
  const tree = sdk.createTree();
  try {
    const presses = { under: 0, over: 0 };
    const probe = (name, fill) => ({
      measure: (_, limits) => ({ columns: limits.columns.max ?? 1, rows: limits.rows.max ?? 1 }),
      paint(paint, area) { paint.fill({ origin: { x: 0, y: 0 }, size: area }, fill); },
      event(event) { if (event.kind === EventKind.pointerDown) presses[name]++; },
    });
    const stack = tree.mountModalStack({ hitTestable: true });
    const base = tree.mountComponent(probe("under", [0x80, 0x60, 0x40, 255]), { parent: stack, focusable: true, hitTestable: true });
    tree.publish(size);
    let now = 1n;
    const click = (x, y) => {
      const at = { x, y };
      const down = tree.dispatch(now++, { kind: EventKind.pointerDown, pointer: 1n, button: 1, pressed: 1, at });
      tree.dispatch(now++, { kind: EventKind.pointerUp, pointer: 1n, button: 1, at });
      return down;
    };
    tree.setFocus(base);
    click(0, 0);
    assert.equal(presses.under, 1);

    const dim = sample => ({ style: { ...sample.below.style,
      background: sample.below.style.background.map((channel, index) => index === 3 ? channel : channel >> 1) } });
    const layer = tree.pushModal(stack, { bounds: { origin: { x: 2, y: 1 }, size: { columns: 6, rows: 3 } },
      dismissible: true, backdrop: dim });
    const content = tree.mountComponent(probe("over", [0x20, 0x30, 0x40, 255]), { parent: layer, focusable: true, hitTestable: true });
    tree.publish(size);
    assert.equal(tree.sameNode(tree.focus, content), true);
    const background = (x, y) => tree.frame.cell({ x, y }).style.background;
    assert.deepEqual(background(0, 0).slice(0, 2), [0x40, 0x30]);
    assert.equal(background(2, 1)[0], 0x20);
    assert.equal(background(7, 3)[0], 0x20);
    assert.equal(background(8, 3)[0], 0x40);

    click(0, 0);
    assert.equal(presses.under, 1);
    click(3, 2);
    assert.equal(presses.over, 1);
    tree.dispatch(now++, { kind: EventKind.key, key: { code: NamedKey.escape } });
    assert.equal(tree.peekIntent()?.kind, Number(sdk.raw.constant("ARGAND_INTENT_MODAL_DISMISS")));
    tree.popIntent();

    const sticky = tree.pushModal(stack, { dismissible: false });
    assert.equal(tree.modalDepth(stack), 2);
    assert.equal(tree.sameNode(tree.modalTop(stack), sticky), true);
    assert.equal(tree.dismissModal(stack), false);
    assert.equal(tree.dismissModal(stack, true), true);
    assert.equal(tree.sameNode(tree.modalTop(stack), layer), true);
    const live = sdk.raw.liveCallbacks;
    assert.equal(tree.dismissModal(stack), true);
    assert.equal(sdk.raw.liveCallbacks, live - 1);
    assert.equal(tree.sameNode(tree.focus, base), true);
    assert.equal(tree.modalTop(stack), undefined);
    tree.publish(size);
    assert.equal(background(0, 0)[0], 0x80);
    click(0, 0);
    assert.equal(presses.under, 2);
  } finally {
    tree.close();
  }
});
