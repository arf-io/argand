import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { EventKind, loadArgand } from "../dist/index.js";

const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const size = { columns: 14, rows: 3 };
const columns = [{ title: "Name", width: 6 }, { title: "Cost", numeric: true }];
const glyph = (tree, y) => {
  tree.publish(size);
  return tree.frame.cell({ x: 1, y }).glyph;
};

test("a table shows what is written into its source", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  const rows = sdk.createRowSource({ columns: 2 });
  try {
    rows.write(0, [["b", { text: "2", foreground: [200, 0, 0, 255] }], ["a", "10"]]);
    const options = { columns, source: rows, follow: true };
    const table = tree.mountTable(options);
    assert.equal(glyph(tree, 1), "b");
    rows.write(1, [["c", "3"], ["d", "4"]]);
    assert.equal(glyph(tree, 2), "d");
    const view = tree.table(table);
    assert.deepEqual([view.rows, view.firstRow, view.sorting], [3, 1, false]);
    tree.setTable(table, { sort: { order: "descending", column: 1 } });
    assert.equal(tree.tableRow(table, 0), 2);

    // Refused, and nothing is changed.
    const have = [rows.rows, rows.columns, rows.revision];
    assert.deepEqual(have.slice(0, 2), [3, 2]);
    assert.throws(() => rows.write(0, [["x"]]), RangeError);
    assert.throws(() => rows.write(0, [["x", "1"], ["y"]]), RangeError);
    assert.throws(() => rows.write(-1, [["x", "1"]]), RangeError);
    assert.throws(() => rows.write(9, [["x", "1"]]));
    assert.throws(() => rows.write(0, [["x".repeat(1025), "1"]]));
    assert.throws(() => tree.configureTable(table, { ...options, rows: [["x", "1"]] }));
    assert.throws(() => tree.configureTable(table, { ...options, source: {} }), TypeError);
    assert.throws(() => sdk.createRowSource({ columns: 0 }));
    assert.deepEqual([rows.rows, rows.columns, rows.revision], have);

    tree.configureTable(table, { ...options, bare: true });
    assert.deepEqual([glyph(tree, 0), glyph(tree, 2)], ["d", "b"]);
    tree.configureTable(table, options);
    rows.resize(1);
    assert.equal(glyph(tree, 1), "b");
    rows.close();
    rows.close();
    assert.equal(glyph(tree, 1), "");
    assert.equal(tree.table(table).rows, 0);
    assert.throws(() => rows.rows);
    assert.throws(() => tree.configureTable(table, options));
  } finally {
    rows.close();
    tree.close();
  }
});

test("a source of another loaded library is refused", async () => {
  const [sdk, other] = [await loadArgand(source), await loadArgand(source)];
  const tree = sdk.createTree(), rows = other.createRowSource({ columns: 2 });
  try {
    assert.throws(() => tree.mountTable({ columns, source: rows }));
  } finally {
    rows.close();
    tree.close();
  }
});

test("a table shows kinds and states, selects cells and changes widths", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree(), wide = { columns: 40, rows: 3 };
  const options = { selectCells: true, sideways: true, pinnedColumns: 1, resizable: true,
    columns: [{ title: "Host", width: 4 }, { title: "Up", width: 6, kind: "time" }, { title: "Is", width: 6, kind: "state" },
      { title: "Load", width: 8, kind: "bar", maximum: 10, ink: [9, 8, 7, 255] }],
    rows: [["web", "187", "up", "5"], ["db", "42", "down", "10"]],
    states: [{ name: "up", mark: "+", ink: [0, 200, 0, 255] }, { name: "down", mark: "-" }] };
  try {
    const table = tree.mountTable(options, { focusable: true });
    tree.publish(wide);
    const row = Array.from({ length: 40 }, (_, x) => tree.frame.cell({ x, y: 1 }).glyph || " ").join("");
    assert.match(row, /3:07.*\+ up/);
    tree.setTable(table, { selected: 1, column: 2, sort: { order: "descending", column: 2 } });
    const { state } = tree.table(table);
    assert.deepEqual([state.selected, state.column, state.firstColumn, state.sort.column], [1, 2, 0, 2]);
    tree.publish(wide);
    tree.setFocus(table);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: Number(sdk.raw.constant("ARGAND_KEY_RIGHT")) } });
    const event = sdk.decodeTableIntent(tree.peekEventIntent());
    assert.deepEqual([event.kind, event.index, event.column], ["selected", 1, 3]);
    tree.resizeTableColumn(table, 0, 9);
    tree.publish(wide);
    const widths = tree.tableWidths(table, 4);
    assert.deepEqual([widths.length, widths[0]], [4, 9]);
    assert.throws(() => tree.tableWidths(table, 9));
    assert.throws(() => tree.resizeTableColumn(table, 9, 5));
    assert.throws(() => tree.configureTable(table, { ...options, states: [{ name: "" }] }));
  } finally {
    tree.close();
  }
});
