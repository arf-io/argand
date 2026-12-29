import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CopyStatus, EventKind, KeyModifier, KeyState, loadArgand } from "../dist/index.js";

// After tests/consumer/clipboard.c and tests/consumer/links.c.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const one = "https://example.org/one", two = "https://example.org/two";
const ink = { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] };
const asked = { clipboard: true };
const refused = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" };
const letter = character => character.charCodeAt(0);
const control = character => ({ kind: EventKind.key, key: { code: letter(character), modifiers: KeyModifier.control } });
const run = (x, y, columns, address) => ({ at: { x, y }, columns, address });

test("a key asks for one of four things", () => {
  const wants = character => sdk.clipboardKey(control(character).key);
  assert.deepEqual(["c", "x", "v", "a", "b"].map(wants), ["copy", "cut", "paste", "selectAll", undefined]);
  assert.equal(sdk.clipboardKey({ code: letter("c") }), undefined);
  assert.equal(sdk.clipboardKey({ ...control("c").key, state: KeyState.release }), undefined);
});

test("an editor in a tree copies, cuts and takes text", () => {
  const editor = sdk.createEditor("draft ☾"), tree = sdk.createTree();
  try {
    const node = tree.mountEditorView({ editor }, { focusable: true });
    tree.publish({ columns: 20, rows: 1 });
    assert.equal(tree.takesText(), false);
    tree.setFocus(node);
    assert.equal(tree.takesText(), true);
    // Nothing is a clipboard key until the program asks for it.
    tree.dispatch(1n, { kind: EventKind.selectAll });
    assert.equal(tree.dispatch(2n, control("c")).copied, false);
    assert.equal(tree.copied, "");
    assert.equal(tree.dispatch(3n, control("a"), asked).consumed, true);
    assert.equal(tree.dispatch(4n, control("c"), asked).copied, true);
    assert.equal(tree.copied, "draft ☾");
    editor.private = true;
    assert.equal(editor.private, true);
    assert.equal(tree.dispatch(5n, { kind: EventKind.cut }, asked).copied, false);
    editor.private = false;
    assert.equal(tree.dispatch(6n, { kind: EventKind.cut }, asked).copied, true);
    tree.dispatch(7n, { kind: EventKind.paste, text: "a\x1b[Ab" }, asked);
    assert.equal(editor.value, "a[Ab");
    tree.copy("a button's");
    assert.equal(tree.dispatch(8n, { kind: EventKind.text, text: "!" }, asked).copied, true);
    assert.equal(tree.copied, "a button's");
  } finally {
    tree.close();
    editor.close();
  }
});

test("a component links what it draws and answers a copy", () => {
  const tree = sdk.createTree();
  try {
    const node = tree.mountComponent({
      measure: () => ({ columns: 4, rows: 1 }),
      paint(paint) {
        paint.link(one);
        paint.glyph({ x: 0, y: 0 }, "a", 1, ink);
        paint.glyph({ x: 1, y: 0 }, "b", 1, ink);
        paint.link("");
        paint.glyph({ x: 2, y: 0 }, "c", 1, ink);
      },
      event(event) {
        if (event.kind !== EventKind.copy) return;
        event.copy("badge ✓");
        event.consume();
      },
    }, { focusable: true });
    tree.publish({ columns: 4, rows: 1 });
    assert.deepEqual(tree.frame.links(), [run(0, 0, 2, one)]);
    tree.setFocus(node);
    assert.equal(tree.dispatch(1n, { kind: EventKind.copy }).copied, true);
    assert.equal(tree.copied, "badge ✓");
  } finally {
    tree.close();
  }
});

test("a scene links its labels and copies", () => {
  const scene = sdk.createScene(), size = { columns: 20, rows: 4 };
  try {
    scene.command([{ op: "box", kind: "column", id: "root" },
      { op: "label", id: "l", parent: "root", text: "docs", foreground: "#ffffff", link: one },
      { op: "prompt", id: "p", parent: "root", text: "inner", focusable: true }]);
    assert.deepEqual(scene.render(size).links(), [run(0, 0, 4, one)]);
    scene.command({ op: "focus", id: "p" });
    scene.render(size);
    assert.equal(scene.takesText(), true);
    assert.equal(scene.dispatch(1n, { kind: "key", ...control("a").key }, asked).consumed, true);
    assert.equal(scene.dispatch(2n, { kind: "copy" }).copied, true);
    assert.equal(scene.copied, "inner");
    scene.copy("whole");
    assert.equal(scene.copied, "whole");
  } finally {
    scene.close();
  }
});

test("a terminal gets the text or a reason", () => {
  const wrote = [];
  const write = bytes => wrote.push(new TextDecoder().decode(bytes));
  assert.equal(sdk.copyToTerminal("hié", write), CopyStatus.sent);
  assert.deepEqual(wrote, ["\x1b]52;c;aGnDqQ==\x07"]);
  wrote.length = 0;
  assert.equal(sdk.copyToTerminal("", write), CopyStatus.none);
  assert.equal(sdk.copyToTerminal("x".repeat(13), write, 12), CopyStatus.tooLong);
  assert.deepEqual(wrote, []);
  assert.throws(() => sdk.copyToTerminal("x", () => { throw new Error("gone"); }), /gone/);
});

test("labels and table cells lead somewhere", () => {
  const tree = sdk.createTree(), rows = sdk.createTree(), size = { columns: 12, rows: 3 };
  try {
    const label = tree.mountLabel("水 docs", {}, ink, one);
    tree.publish(size);
    assert.deepEqual(tree.frame.links(), [run(0, 0, 7, one)]);
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).link, one);
    assert.equal(tree.frame.cell({ x: 8, y: 0 }).link, "");
    for (const address of ["two words", "https://example.org/é", "a\x1bb"])
      assert.throws(() => tree.setLabel(label, "docs", ink, address), refused);
    tree.setLabel(label, "docs", ink);
    tree.publish(size);
    assert.deepEqual(tree.frame.links(), []);

    const table = { columns: [{ title: "Name", width: 5 }, { title: "Page", width: 5 }],
      rows: [["ant", "one"], ["bee", "two"]], links: [["", one], ["", two]],
      linkForeground: [90, 160, 255, 255] };
    rows.mountTable(table);
    rows.publish(size);
    assert.deepEqual(rows.frame.links().map(link => [link.at.y, link.address]), [[1, one], [2, two]]);
    const inks = [0, rows.frame.links()[1].at.x].map(x => rows.frame.cell({ x, y: 2 }).style.foreground);
    assert.deepEqual(inks[1], table.linkForeground);
    assert.notDeepEqual(inks[0], table.linkForeground);
    assert.throws(() => rows.mountTable({ ...table, links: [[one]] }));
  } finally {
    tree.close();
    rows.close();
  }
});

test("a frame and a surface link what they write", () => {
  const frame = sdk.createOffscreenFrame({ columns: 6, rows: 1 }), at = x => ({ x, y: 0 });
  try {
    const surface = frame.surface();
    surface.link(two);
    surface.glyph(at(1), "b", 1, ink);
    surface.link("");
    surface.glyph(at(2), "c", 1, ink);
    assert.deepEqual(frame.links(), [run(1, 0, 1, two)]);
    assert.throws(() => surface.link("no spaces"), refused);
  } finally {
    frame.close();
  }
});
