import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, ControlEventKind, EditorAction, EventKind, loadArgand, NamedKey } from "../dist/index.js";

// Expectations ported from tests/consumer/prompt.c and tests/consumer/modal_edit.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const ground = [17, 16, 24, 255];
const display = { focusable: false, hitTestable: false };

function fixture(sdk, look, x, columns, value = "") {
  const tree = sdk.createTree();
  const editor = sdk.createEditor(value);
  const root = tree.mountPanel({ fill: ground }, display);
  const layers = tree.mountBoxLayout({ kind: "stack", padding: { left: x, bottom: 2 }, vertical: "end",
    fallback: { columns: { min: columns, max: columns }, rows: { min: 0 } } }, { ...display, parent: root });
  const prompt = tree.mountPrompt({ ...look, editor }, { parent: layers, focusable: true, hitTestable: true });
  let now = 0n;
  const publish = () => { tree.tick(now); tree.publish({ columns: 40, rows: 10 }); };
  publish();
  tree.setFocus(prompt);
  const glyph = (cx, cy) => tree.frame.cell({ x: cx, y: cy }).glyph;
  return { tree, editor, prompt, publish, glyph, set now(value) { now = value; }, get now() { return now; },
    send: (kind, text) => tree.dispatch(now, { kind, text }),
    close() { tree.close(); editor.close(); } };
}

test("prompt input effects land on the cells the next frame draws", async () => {
  const sdk = await loadArgand(wasm);
  const f = fixture(sdk, { insets: { left: 2, right: 1 }, text: { color: [228, 218, 204, 255], alpha: 1 },
    caret: { shape: "hidden" }, effects: { intensity: 0.6 } }, 0, 40);
  try {
    f.now = 5000n;
    f.publish();
    f.send(EventKind.text, "ab");
    f.now = 9000n;
    f.publish();
    f.send(EventKind.paste, "cd\nef");
    const records = f.tree.promptEffects(f.prompt);
    assert.equal(records.length, 6);
    f.publish();
    records.forEach((record, i) => {
      assert.deepEqual([record.serial, record.intensity, record.kind, record.at, record.cell.y],
        [BigInt(i + 1), 0.6, i < 2 ? "typed" : "pasted", i < 2 ? 5000n : 9000n, 7]);
      assert.equal(f.glyph(record.cell.x, record.cell.y), record.text);
    });
    assert.deepEqual([records[0].cell.x, records[5].cell.x], [2, 8]);
    assert.equal(f.tree.promptEffects(f.prompt).length, 0);
    f.tree.draftPrompt(f.prompt, "abXcd\nef", 3);
    const drafted = f.tree.promptEffects(f.prompt);
    assert.deepEqual(drafted.map(r => [r.kind, r.text]), [["drafted", "X"]]);
  } finally {
    f.close();
  }
});

test("a growing framed prompt draws labels, gutter, prefix and a styled caret", async () => {
  const sdk = await loadArgand(wasm);
  let styled = 0;
  const f = fixture(sdk, { flow: "grow", minRows: 1, maxRows: 3, insets: { left: 1, top: 1, right: 1, bottom: 1 },
    framed: true, border: "rounded", borderInk: { color: [140, 207, 196, 255], alpha: 1 },
    labels: [{ text: " T ", anchor: "topLeft", offset: { x: 2, y: 0 }, ink: { color: [1, 2, 3, 255], alpha: 1 } },
      { text: "x", anchor: "bottomRight", offset: { x: 2, y: 1 }, ink: { color: [4, 5, 6, 255], alpha: 1 } }],
    gutter: { minColumns: 3, ink: { color: [131, 146, 158, 255], alpha: 1 } }, prefix: "> ",
    prefixInk: { color: [9, 9, 9, 255], alpha: 1 },
    caret: { shape: "tint", color: [255, 255, 255, 255], style() { styled++; return { tintAlpha: 0.5 }; } } }, 0, 14);
  try {
    f.tree.draftPrompt(f.prompt, "abcdefghij\nk", 12);
    f.publish();
    assert.deepEqual([f.glyph(0, 3), f.glyph(13, 7)], ["╭", "╯"]);
    assert.deepEqual([f.glyph(2, 3), f.glyph(3, 3), f.glyph(12, 7)], [" ", "T", "x"]);
    assert.deepEqual([f.glyph(1, 4), f.glyph(2, 4), f.glyph(2, 6)], [" ", "1", "3"]);
    assert.deepEqual([f.glyph(4, 4), f.glyph(6, 4), f.glyph(12, 4), f.glyph(6, 5), f.glyph(6, 6)], [">", "a", "g", "h", "k"]);
    assert.notEqual(f.glyph(4, 5), ">");
    assert.ok(styled > 0);
    assert.equal(f.tree.frame.cell({ x: 7, y: 6 }).style.background[0], Math.floor(ground[0] + (255 - ground[0]) * 0.5 + 0.5));
  } finally {
    f.close();
  }
});

test("a framed prompt draws more labels than the eight a prompt once held", async () => {
  const sdk = await loadArgand(wasm);
  const labels = Array.from({ length: 10 }, (_, i) => ({ text: String(i), anchor: "topLeft", offset: { x: 2 + i, y: 0 } }));
  const f = fixture(sdk, { framed: true, border: "rounded", borderInk: { color: [140, 207, 196, 255], alpha: 1 }, labels, caret: { shape: "hidden" } }, 0, 14);
  try {
    f.publish();
    const top = Array.from({ length: 10 }, (_, y) => y).find(y => f.glyph(0, y) === "╭");
    assert.notEqual(top, undefined);
    assert.equal(Array.from({ length: 10 }, (_, i) => f.glyph(2 + i, top)).join(""), "0123456789");
  } finally {
    f.close();
  }
});

test("a prompt per-cluster ink callback recolors text, and submit on enter queues a submission", async () => {
  const sdk = await loadArgand(wasm);
  const f = fixture(sdk, { insets: { left: 2 }, caret: { shape: "hidden" }, submitOnEnter: true, keys: "stock",
    ink: cluster => (cluster === 1 ? [250, 0, 0, 255] : undefined), text: { color: [200, 200, 200, 255], alpha: 1 } }, 0, 20, "abc");
  try {
    f.publish();
    assert.deepEqual([f.glyph(2, 7), f.glyph(3, 7)], ["a", "b"]);
    assert.equal(f.tree.frame.cell({ x: 3, y: 7 }).style.foreground[0], 250);
    assert.equal(f.tree.frame.cell({ x: 2, y: 7 }).style.foreground[0], 200);
    f.tree.dispatch(f.now, { kind: EventKind.key, key: { code: NamedKey.enter } });
    const intent = f.tree.peekIntent();
    assert.equal(sdk.decodeControlIntent(intent).kind, ControlEventKind.editorSubmitted);
    // The stock key map: Backspace deletes, Control+Z undoes.
    f.tree.popIntent();
    f.tree.draftPrompt(f.prompt, "abc", 3);
    f.tree.dispatch(f.now, { kind: EventKind.key, key: { code: NamedKey.backspace } });
    assert.equal(f.editor.value, "ab");
  } finally {
    f.close();
  }
});

test("the stock key map is readable, and a custom key map replaces it", async () => {
  const sdk = await loadArgand(wasm);
  const stock = sdk.editorStockKeys();
  assert.ok(stock.bindings.length > 10);
  const undo = stock.bindings.find(b => b.action === EditorAction.undo);
  assert.deepEqual([undo.chord.code, undo.chord.modifiers], ["z".codePointAt(0), 4]);
  assert.ok(stock.bindings.some(b => b.action === EditorAction.deletePrevious && b.chord.code === NamedKey.backspace));
  // Every action of the stock map has its name.
  assert.ok(stock.bindings.every(b => Object.values(EditorAction).includes(b.action)));
  assert.ok(stock.bindings.some(b => b.action === EditorAction.deleteWordPrevious));
  // Only Delete deletes under a custom map: Backspace is not bound.
  const custom = { bindings: [{ chord: { code: NamedKey.delete }, action: EditorAction.deletePrevious }] };
  const f = fixture(sdk, { caret: { shape: "hidden" }, keys: custom }, 0, 20, "abc");
  try {
    f.tree.draftPrompt(f.prompt, "abc", 3);
    f.tree.dispatch(f.now, { kind: EventKind.key, key: { code: NamedKey.backspace } });
    assert.equal(f.editor.value, "abc");
    f.tree.dispatch(f.now, { kind: EventKind.key, key: { code: NamedKey.delete } });
    assert.equal(f.editor.value, "ab");
  } finally {
    f.close();
  }
});

const normal = [
  ["h", "move", "charPrevious"], ["l", "move", "charNext"], ["w", "move", "wordNext"], ["e", "move", "wordEnd"],
  ["j", "move", "rowDown"], ["0", "move", "lineStart"], ["x", "command", "deleteUnder"], ["d", "operator", "delete"],
  ["y", "operator", "yank"], ["p", "command", "putAfter"], ["u", "command", "undo"], ["r", "command", "redo"],
  ["n", "command", "searchNext"], ["\"", "register"],
].map(([chord, action, value]) => ({ chord, action, value }));
const modes = [
  { label: "NORMAL", counts: true, registers: true, bindings: [...normal,
    { chord: { code: NamedKey.left }, action: "move", value: "charPrevious", collapse: true, notAfterOperator: true },
    { chord: "i", action: "enter", nextMode: 1 }, { chord: "c", action: "operator", value: "change", nextMode: 1 },
    { chord: ":", action: "commandLine", nextMode: 2 }, { chord: "/", action: "commandLine", nextMode: 2 },
    { chord: { code: NamedKey.escape }, action: "command", value: "escape" }] },
  { label: "INSERT", inserts: true, bindings: [{ chord: { code: NamedKey.escape }, action: "command", value: "escape", nextMode: 0 },
    { chord: { code: NamedKey.enter }, action: "command", value: "insertNewline" }] },
  { label: "LINE", commandLine: true, returnMode: 0 },
];

test("a modal editor counts, operates, yanks to registers, runs command lines and searches", async () => {
  const sdk = await loadArgand(wasm);
  const editor = sdk.createEditor("");
  editor.setUndoLimit(64);
  let executed = 0;
  const modal = sdk.createModalEditor(editor, { modes, countLimit: 99, unnamedRegister: "\"", discardRegister: "_",
    searchPrefix: "/", notFound: "Pattern not found",
    execute(line, context) { executed++; if (line === ":hi") context.setMessage("hello"); } });
  const key = code => modal.input({ kind: "key", code: typeof code === "string" ? code.codePointAt(0) : code });
  const keys = text => { for (const ch of text) assert.equal(key(ch), true, ch); };
  const reset = (text, caret) => {
    editor.setSelection({ anchor: { offset: 0, affinity: "leading" }, active: { offset: editor.value.length, affinity: "leading" } });
    editor.replaceSelection(text);
    editor.setSelection({ anchor: { offset: caret, affinity: "leading" }, active: { offset: caret, affinity: "leading" } });
    modal.setMode(0);
  };
  const caret = () => editor.selection.active.offset;
  try {
    assert.equal(modal.mode, 0);
    reset("one two three four", 0);
    keys("2w");
    assert.equal(caret(), 8);
    keys("d2w");
    assert.deepEqual([editor.value, caret()], ["one two ", 8]);
    keys("u");
    assert.deepEqual([editor.value, caret()], ["one two three four", 8]);
    reset("one two", 0);
    keys("cw");
    assert.deepEqual([editor.value, modal.mode], [" two", 1]);
    keys("ON");
    assert.equal(editor.value, "ON two");
    key(NamedKey.escape);
    assert.equal(modal.mode, 0);
    reset("xy zw", 0);
    keys("\"ayw");
    keys("w\"Aye");
    assert.deepEqual(modal.register("a"), { text: "xy zw", linewise: false });
    reset("abcdef", 0);
    keys("3");
    assert.throws(() => key("Q"), { nativeName: "ARGAND_RESULT_UNSUPPORTED_CAPABILITY" });
    assert.equal(modal.pending.count, 3);
    key(NamedKey.escape);
    reset("cat dog cat", 4);
    keys(":hi");
    assert.deepEqual([modal.mode, modal.commandLine], [2, ":hi"]);
    key(NamedKey.enter);
    assert.deepEqual([executed, modal.mode, modal.message], [1, 0, "hello"]);
    keys("/cat");
    key(NamedKey.enter);
    assert.equal(caret(), 8);
    keys("n");
    assert.equal(caret(), 0);
    keys("/zz");
    key(NamedKey.enter);
    assert.equal(modal.message, "Pattern not found");
    reset("", 0);
    keys("i");
    assert.equal(modal.input({ kind: "paste", text: "pasted" }), true);
    key(NamedKey.enter);
    assert.equal(editor.value, "pasted\n");
    // Rows follow a host resolver: here, the next hard line.
    reset("a1\nb2", 0);
    let asked = 0;
    modal.input({ kind: "key", code: "j".codePointAt(0) }, (at, direction) => { asked++; return direction > 0 ? at + 3 : at; });
    assert.deepEqual([asked, caret()], [1, 3]);
    assert.throws(() => sdk.createModalEditor(editor, { modes: [{ bindings: [{ chord: "q", action: "move", value: "sideways" }] }] }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    const broken = sdk.createModalEditor(editor, { modes: [{ label: "N", bindings: [{ chord: ":", action: "commandLine", nextMode: 1 }] },
      { label: "C", commandLine: true, returnMode: 0 }], execute() { throw new Error("no commands"); } });
    keysOn(broken, ":x");
    assert.throws(() => broken.input({ kind: "key", code: NamedKey.enter }), error => error instanceof CallError
      && error.callbacks[0].phase === "modalExecute");
    broken.close();
  } finally {
    modal.close();
    editor.close();
  }
});

function keysOn(modal, text) {
  for (const ch of text) modal.input({ kind: "key", code: ch.codePointAt(0) });
}

test("a prompt hosting a modal editor shows its mode and command line, follows wrapped rows and keeps it alive", async () => {
  const sdk = await loadArgand(wasm);
  const editor = sdk.createEditor("");
  const tree = sdk.createTree();
  const hosted = [{ label: "N", counts: true, registers: true, bindings: [{ chord: "i", action: "enter", nextMode: 1 },
    { chord: "j", action: "move", value: "rowDown" }, { chord: ":", action: "commandLine", nextMode: 2 }] },
  { label: "I", inserts: true }, { label: "C", commandLine: true, returnMode: 0 }];
  const modal = sdk.createModalEditor(editor, { modes: hosted });
  try {
    const root = tree.mountPanel({ fill: ground }, display);
    const layers = tree.mountBoxLayout({ kind: "stack", padding: { bottom: 2 }, vertical: "end",
      fallback: { columns: { min: 4, max: 4 }, rows: { min: 0 } } }, { ...display, parent: root });
    const prompt = tree.mountPrompt({ editor, modal, flow: "grow", maxRows: 4, insets: { top: 1 }, caret: { shape: "hidden" },
      labels: [{ text: "x", source: "mode", ink: { color: [9, 9, 9, 255], alpha: 1 } },
        { text: "status", offset: { x: 2, y: 0 }, source: "status", ink: { color: [9, 9, 9, 255], alpha: 1 } }] },
    { parent: layers, focusable: true, hitTestable: true });
    const publish = () => { tree.tick(0n); tree.publish({ columns: 40, rows: 10 }); };
    publish();
    tree.setFocus(prompt);
    tree.draftPrompt(prompt, "abcdefg", 1);
    publish();
    const glyph = (x, y) => tree.frame.cell({ x, y }).glyph;
    assert.deepEqual([glyph(0, 5), glyph(2, 5)], ["N", "s"]);
    const press = code => tree.dispatch(0n, { kind: EventKind.key, key: { code } });
    press("j".codePointAt(0));
    assert.equal(editor.selection.active.offset, 5);
    press(":".codePointAt(0));
    publish();
    assert.deepEqual([glyph(0, 5), glyph(2, 5), glyph(3, 5)], ["C", ":", ""]);
    press(NamedKey.escape);
    press("i".codePointAt(0));
    tree.dispatch(0n, { kind: EventKind.text, text: "Z" });
    publish();
    assert.equal(glyph(0, 4), "I");
    assert.equal(editor.value, "abcdeZfg");
    // While the tree holds them, the editor and the modal editor stay alive after close.
    modal.close();
    press(NamedKey.escape);
    assert.throws(() => modal.mode, { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
  } finally {
    tree.close();
    editor.close();
  }
});
