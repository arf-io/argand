import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { EventKind, loadArgand } from "../dist/index.js";

const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const red = [200, 0, 0, 255], black = [0, 0, 0, 255];
const said = terminal => new TextDecoder().decode(terminal.output);

test("a terminal needs no tree and no program", async () => {
  const sdk = await loadArgand(source), up = Number(sdk.raw.constant("ARGAND_KEY_UP"));
  const terminal = sdk.createTerminal({ size: { columns: 10, rows: 2 }, colors: { palette: [black, red] } });
  // A character cut in two, in a color of the palette.
  terminal.write("\x1b]2;kettle\x07\x1b[31m");
  terminal.write(Uint8Array.of(0xc3));
  terminal.write(Uint8Array.of(0xa9));
  terminal.write("\x1b[0mtea\x07\x1b[6n");
  const { title, bells, cursor, cursorVisible, cursorShape, mouse, size, top } = terminal.info;
  assert.deepEqual([title, bells, cursor, cursorVisible, cursorShape, mouse], ["kettle", 1, { x: 4, y: 0 }, true, "block", "none"]);
  assert.deepEqual(size, { columns: 10, rows: 2 });
  const cell = terminal.cell(top, 0);
  assert.deepEqual([cell.glyph, cell.columns, cell.style.foreground], ["\u00e9", 1, red]);
  const { columns, wraps } = terminal.line(top);
  assert.deepEqual([columns, wraps], [4, false]);
  // Its answer waits, and what is typed after it.
  assert.equal(terminal.event({ kind: "key", code: up }), true);
  assert.equal(said(terminal), "\x1b[1;5R\x1b[A");
  terminal.sent(6);
  assert.equal(said(terminal), "\x1b[A");
  assert.equal(terminal.focus(true), false);
  terminal.write("\x1b[?1004h\x1b[5 q\x1b[?1002h");
  assert.equal(terminal.focus(false), true);
  assert.equal(said(terminal), "\x1b[A\x1b[O");
  assert.deepEqual([terminal.info.cursorShape, terminal.info.mouse], ["bar", "drags"]);
  terminal.resize({ columns: 3, rows: 2 });
  const info = terminal.info, all = { firstLine: info.first, firstColumn: 0, lastLine: info.top + 1, lastColumn: 3 };
  assert.equal(terminal.text(all), "\u00e9tea");
  assert.equal(terminal.text({ ...all, lastLine: info.first, lastColumn: 0 }), "");
  terminal.setColors({ foreground: [1, 2, 3, 255] });
  terminal.reset();
  terminal.write("a");
  assert.equal(terminal.info.title, "");
  assert.deepEqual(terminal.cell(terminal.info.top, 0).style.foreground, [1, 2, 3, 255]);
  terminal.close();
  terminal.close();
  assert.throws(() => terminal.info);
});

test("what a terminal refuses changes nothing", async () => {
  const sdk = await loadArgand(source);
  assert.throws(() => sdk.createTerminal({ size: { columns: 5000, rows: 1 } }));
  assert.throws(() => sdk.createTerminal({ scrollback: -1 }), RangeError);
  const terminal = sdk.createTerminal({ size: { columns: 4, rows: 2 }, scrollback: 0 });
  terminal.write("1\r\n2\r\n3");
  const before = terminal.info;
  assert.deepEqual([before.first, before.top], [1, 1]);
  assert.throws(() => terminal.cell(before.top, 4));
  assert.throws(() => terminal.line(0));
  assert.throws(() => terminal.line(-1), RangeError);
  assert.throws(() => terminal.sent(1));
  assert.throws(() => terminal.resize({ columns: 3, rows: 0 }));
  assert.throws(() => terminal.event({ kind: "nudge" }));
  assert.deepEqual(terminal.info, before);
  terminal.close();
});

test("a view gives the keys to the program and scrolls", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree(), code = name => Number(sdk.raw.constant(name));
  const terminal = sdk.createTerminal({ colors: { background: black } }), size = { columns: 12, rows: 3 };
  try {
    const node = tree.mountTerminal({ terminal }, { focusable: true });
    tree.publish(size);
    const first = terminal.info.top;
    terminal.write("1\r\n2\r\n3\r\nfour words");
    assert.deepEqual([terminal.info.size, terminal.info.top], [size, first + 1]);
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "f");
    tree.setFocus(node);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: code("ARGAND_KEY_ENTER") } });
    const intent = tree.peekEventIntent();
    assert.deepEqual(sdk.decodeTerminalIntent(intent), { kind: "output", line: 0, count: 1 });
    assert.throws(() => sdk.decodeLanesIntent(intent));
    tree.popIntent();
    tree.dispatch(0n, { kind: EventKind.key, key: { code: code("ARGAND_KEY_PAGE_UP"), modifiers: code("ARGAND_MOD_SHIFT") } });
    const { kind, line } = sdk.decodeTerminalIntent(tree.peekEventIntent());
    assert.deepEqual([kind, line], ["scrolled", first]);
    tree.scrollTerminal(node);
    const selection = { firstLine: first + 3, firstColumn: 0, lastLine: first + 3, lastColumn: 4, block: false };
    tree.selectTerminal(node, selection);
    const shown = tree.terminalShown(node);
    assert.deepEqual(shown, { size, line: first + 1, follows: true, selection });
    const options = { terminal, fixed: true, preferred: size, selected: { foreground: red, background: black } };
    tree.configureTerminal(node, options);
    assert.deepEqual(tree.terminalShown(node), shown);
    assert.throws(() => tree.selectTerminal(node, { ...selection, firstLine: 90, lastLine: 90 }));
    tree.selectTerminal(node);
    assert.equal(tree.terminalShown(node).selection, undefined);
    terminal.close();
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 0, y: 2 }).glyph, "");
    assert.throws(() => tree.configureTerminal(node, options));
    assert.throws(() => tree.configureTerminal(node, { terminal: {} }), TypeError);
  } finally {
    tree.close();
  }
});
