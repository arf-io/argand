import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { EventKind, loadArgand } from "../dist/index.js";

const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const before = Array.from({ length: 20 }, (_, index) => `line ${index + 1}\n`).join("");
const after = before.replace("line 3\n", "line 3 n\u00f6w\n");
const patch = "--- a/x.txt\n+++ b/x.txt\n@@ -1,2 +1,2 @@ top\n-one\n+two\n same\n";
const text = bytes => new TextDecoder().decode(bytes);

test("two texts are compared and one made out of the other", async () => {
  const sdk = await loadArgand(source), diff = sdk.createDiff(before, after);
  assert.deepEqual([diff.info.removed, diff.info.added, diff.info.files], [1, 1, 0]);
  const [gone, became] = diff.lines().filter(line => line.kind !== "same");
  assert.deepEqual([gone.text, gone.before, gone.after], ["line 3", 3, undefined]);
  assert.deepEqual([became.text, became.before, became.after], ["line 3 n\u00f6w", undefined, 3]);
  assert.deepEqual(diff.lines(gone.other, 1), [became]);
  assert.match(became.marks.map(mark => became.text.slice(...mark)).join(""), /n\u00f6w/);
  assert.deepEqual(diff.sections().map(part => part.kind), ["changed", "unchanged"]);
  assert.equal(text(diff.apply(before)), after);
  assert.throws(() => diff.apply("something else\n"));
  assert.deepEqual(diff.lines(999), []);
  assert.throws(() => diff.lines(-1), RangeError);
  assert.throws(() => sdk.createDiff(before, after, { maxBytes: 4 }));
  diff.close();
  diff.close();
  assert.throws(() => diff.info);

  const bytes = sdk.createDiff(Uint8Array.of(255, 10), Uint8Array.of(254, 10));
  assert.deepEqual(bytes.apply(Uint8Array.of(255, 10)), Uint8Array.of(254, 10));
  bytes.close();
  const empty = sdk.createDiff("", "");
  assert.deepEqual([empty.lines(), empty.sections(), empty.apply("")], [[], [], new Uint8Array()]);
  empty.close();
});

test("a patch is read and applied", async () => {
  const sdk = await loadArgand(source), diff = sdk.readPatch(patch);
  assert.deepEqual(diff.sections().map(part => part.title), ["x.txt", "top"]);
  assert.equal(text(diff.apply("one\nsame\n")), "two\nsame\n");
  diff.close();
  assert.throws(() => sdk.readPatch("no patch"));
});

test("a view of a difference folds, selects and stands side by side", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree();
  const white = [255, 255, 255, 255], options = { before, after, style: { added: { foreground: white, background: [1, 2, 3, 255] } } };
  try {
    const node = tree.mountDiff(options, { focusable: true });
    tree.publish({ columns: 40, rows: 12 });
    const first = tree.diff(node);
    assert.deepEqual(first.state, { section: undefined, line: undefined, firstRow: 0, firstColumn: 0 });
    assert.deepEqual([first.sideBySide, first.info.added], [false, 1]);
    assert.deepEqual(tree.frame.cell({ x: 39, y: 3 }).style.background, [1, 2, 3, 255]);
    const folded = tree.diffSections(node).length - 1;
    assert.equal(tree.diffFolded(node, folded), true);
    tree.foldDiff(node, folded, false);
    assert.equal(tree.diffFolded(node, folded), false);
    assert.ok(tree.diff(node).rows > first.rows);
    tree.foldDiff(node);
    assert.equal(tree.diffFolded(node, folded), true);

    tree.publish({ columns: 40, rows: 12 });
    tree.setFocus(node);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: Number(sdk.raw.constant("ARGAND_KEY_DOWN")) } });
    const event = sdk.decodeDiffIntent(tree.peekEventIntent());
    assert.deepEqual([event.kind, event.section], ["selected", 0]);
    const line = tree.diffLines(node).findIndex(({ kind }) => kind === "added");
    tree.setDiff(node, { line });
    tree.configureDiff(node, { ...options, layout: "sideBySide" });
    tree.publish({ columns: 80, rows: 12 });
    const shown = tree.diff(node);
    assert.deepEqual([shown.sideBySide, shown.state.line, shown.state.section], [true, line, 0]);

    // Refused, and nothing is changed.
    assert.throws(() => tree.configureDiff(node, { patch: "no patch" }));
    assert.throws(() => tree.configureDiff(node, { ...options, patch }));
    assert.throws(() => tree.configureDiff(node, { ...options, layout: "upside down" }));
    assert.throws(() => tree.setDiff(node, { line: 9999 }));
    assert.throws(() => tree.foldDiff(node, 99));
    assert.deepEqual(tree.diff(node), shown);
  } finally {
    tree.close();
  }
});

test("a view compares again when its rows change", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree(), rows = sdk.createRowSource({ columns: 1 });
  try {
    rows.write(0, [["one"], ["two"]]);
    const node = tree.mountDiff({ before: "one\ntwo\n", after: rows });
    tree.publish({ columns: 40, rows: 5 });
    assert.equal(tree.diff(node).info.added, 0);
    rows.write(1, [["three"]]);
    tree.tick(1n);
    assert.deepEqual([tree.diff(node).info.removed, tree.diff(node).info.added], [1, 1]);
  } finally {
    tree.close();
    rows.close();
  }
});
