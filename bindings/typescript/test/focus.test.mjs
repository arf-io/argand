import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EventKind, FocusMark, NamedKey, KeyModifier, loadArgand, StopKind, TabUse } from "../dist/index.js";

// After tests/consumer/focus_stops.c: buttons in a row, one in each section; what Tab asks for is shown later.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const refused = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" };
const size = { columns: 20, rows: 2 };

function buttons() {
  const state = { shown: 2, kind: StopKind.click, pressed: [], tree: sdk.createTree(), now: 0n };
  state.node = state.tree.mountComponent({
    measure: () => size,
    paint: paint => {
      for (let section = 0; section < state.shown; section++) {
        paint.stop({ bounds: { origin: { x: section * 6, y: 0 }, size: { columns: 4, rows: 1 } }, id: 7, data: section, section,
          kind: state.kind });
      }
    },
    event: event => {
      if (event.kind !== EventKind.pointerDown) return;
      state.pressed.push(event.localPosition.x);
      event.consume();
    },
  }, { focusable: true, hitTestable: true });
  state.tree.publish(size);
  state.press = (code, modifiers = 0) => {
    state.now += 1000n;
    const { consumed } = state.tree.dispatch(state.now, { kind: EventKind.key, key: { code, modifiers } }, { traverseFocus: true });
    state.tree.publish(size);
    return consumed;
  };
  state.at = () => {
    const found = state.tree.focusStop();
    if (!found) return undefined;
    assert.ok(state.tree.sameNode(found.node, state.node));
    assert.deepEqual([found.stop.id, found.stop.section, found.stop.kind], [7, found.stop.data, StopKind.click]);
    return found.stop.data;
  };
  return state;
}

test("Tab goes from button to button, and Enter presses", () => {
  const state = buttons(), { tree, node, press, at } = state, asked = [];
  try {
    tree.setFocusReveal(node, reveal => {
      if (reveal.reverse || reveal.from !== 1 || state.shown !== 2) return undefined;
      if (!reveal.asking) asked.push(reveal);
      return 2;
    });
    tree.setFocusOptions({ leaves: true });
    assert.deepEqual(tree.focusOptions(), { mark: FocusMark.automatic, color: [0, 0, 0, 0], leaves: true,
      accent: [0, 0, 0, 0], ascii: false });
    tree.focusOutside();
    assert.equal(at(), undefined);
    assert.equal(press(NamedKey.tab), true);
    assert.equal(at(), 0);
    assert.equal(tree.focusByKey(), true);
    assert.equal(press(NamedKey.tab), true);
    assert.equal(press(NamedKey.enter), true);
    assert.equal(state.pressed.length, 1);
    assert.ok(state.pressed[0] >= 6 && state.pressed[0] < 10);
    assert.equal(tree.tabLeaves(), false);
    assert.deepEqual(asked, []);
    assert.equal(press(NamedKey.tab), true);
    assert.deepEqual(asked, [{ from: 1, reverse: false, asking: false }]);
    state.shown = 3;
    tree.invalidate(node, "paint");
    tree.publish(size);
    assert.equal(at(), 2);
    assert.equal(tree.tabLeaves(), true);
    assert.equal(press(NamedKey.tab), false);
    assert.equal(at(), undefined);
    assert.equal(press(NamedKey.tab, KeyModifier.shift), true);
    assert.equal(at(), 2);
    tree.setFocusReveal(node);
  } finally {
    tree.close();
  }
});

test("a revealer that throws is told", () => {
  const { tree, node, press } = buttons();
  try {
    tree.setFocusReveal(node, () => { throw new Error("nothing there"); });
    assert.throws(() => { for (let i = 0; i < 4; i++) press(NamedKey.tab); });
  } finally {
    tree.close();
  }
});

test("a node says what it does with Tab, and what is unknown is refused", () => {
  const state = buttons(), { tree, node } = state;
  try {
    assert.equal(tree.tab(node), TabUse.automatic);
    tree.setTab(node, TabUse.passed);
    assert.equal(tree.tab(node), TabUse.passed);
    assert.throws(() => tree.setTab(node, 99), refused);
    assert.throws(() => tree.setFocusOptions({ mark: 99 }), refused);
    assert.equal(sdk.focusMark("edge"), FocusMark.edge);
    assert.equal(sdk.focusMark("strong"), FocusMark.edge);
    assert.equal(sdk.focusMark("calm"), FocusMark.automatic);
    tree.setFocusOptions({ accent: [200, 220, 120, 255], ascii: true });
    assert.deepEqual(tree.focusOptions(), { mark: FocusMark.automatic, color: [0, 0, 0, 0], leaves: false,
      accent: [200, 220, 120, 255], ascii: true });
    assert.throws(() => sdk.focusMark("bold"));
    state.kind = 99;
    tree.invalidate(node, "paint");
    assert.throws(() => tree.publish(size));
  } finally {
    tree.close();
  }
});

const low = { columns: 20, rows: 3 };

function hands(tree) {
  tree.publish(low);
  const pressed = () => {
    const key = tree.takePressedKey();
    return key && [String.fromCodePoint(key.key.code), key.key.modifiers];
  };
  return { pressed, click: (x, y) => {
    const pointer = { pointer: 1n, at: { x, y }, button: 1 };
    tree.dispatch(0n, { kind: EventKind.pointerDown, ...pointer, pressed: 1 });
    tree.dispatch(0n, { kind: EventKind.pointerUp, ...pointer, pressed: 0 });
    tree.publish(low);
    return pressed();
  } };
}

test("a line of hints is read", () => {
  const hint = (begin, end, code, modifiers = 0, more = 0) => ({ begin, end, code, modifiers, more });
  assert.deepEqual(sdk.keyHints("\u2190 back   ctrl+s save   1-9 colour"),
    [hint(0, 6, NamedKey.left), hint(9, 20, 115, KeyModifier.control), hint(23, 33, 49, 0, 8)]);
  assert.deepEqual(sdk.keyHints(new TextEncoder().encode("\u2190 back   q")), [hint(0, 8, NamedKey.left), hint(11, 12, 113)]);
  assert.deepEqual(sdk.keyHints("only words"), []);
  const bounds = { origin: { x: 2, y: 1 }, size: { columns: 6, rows: 1 } };
  assert.deepEqual(sdk.keyHintStop(hint(0, 6, 110), bounds, 4), { bounds, id: 0, data: 110, section: 4, kind: StopKind.key });
});

test("each hint of a label can be pressed, and a finger has more of it", () => {
  const tree = sdk.createTree();
  try {
    const node = tree.mountLabel("n next   1-9 it", { focusable: true, hitTestable: true }, undefined, "", 0, true);
    const { click, pressed } = hands(tree);
    assert.equal(pressed(), undefined);
    assert.deepEqual([click(1, 0), click(10, 0), click(10, 0), click(7, 0)], [["n", 0], ["1", 0], ["2", 0], undefined]);
    const found = tree.stopAt({ x: 1, y: 0 });
    assert.ok(tree.sameNode(found.node, node));
    assert.deepEqual([found.stop.kind, found.stop.data], [StopKind.key, 110]);
    assert.equal(tree.stopAt({ x: 7, y: 0 }), undefined);
    for (const code of [NamedKey.tab, NamedKey.enter]) {
      tree.dispatch(0n, { kind: EventKind.key, key: { code } }, { traverseFocus: true });
      tree.publish(low);
    }
    assert.deepEqual(pressed(), ["n", 0]);
    tree.setLabel(node, "q", undefined, "", 0, true);
    tree.publish(low);
    const finger = sdk.fingerCells({ width: 9, height: 18 });
    assert.deepEqual(finger, { columns: 5, rows: 3 });
    assert.equal(click(4, 2), undefined);
    tree.setFingerSize(finger);
    assert.deepEqual(tree.fingerSize(), finger);
    assert.deepEqual(click(4, 2), ["q", 0]);
    tree.setFingerSize({ columns: 0, rows: 0 });
    assert.equal(click(4, 2), undefined);
    assert.throws(() => tree.setFingerSize({ columns: 1000, rows: 3 }), refused);
  } finally {
    tree.close();
  }
});

test("a component presses a key", () => {
  const tree = sdk.createTree();
  try {
    tree.mountComponent({ measure: () => low, event: event => {
      if (event.kind !== EventKind.pointerDown) return;
      event.pressKey({ code: 120, modifiers: KeyModifier.control });
      event.consume();
    } }, { hitTestable: true });
    assert.deepEqual(hands(tree).click(1, 1), ["x", KeyModifier.control]);
  } finally {
    tree.close();
  }
});
