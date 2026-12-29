import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { DiffIntent, EventKind, LanesIntent, TableIntent, loadArgand } from "../dist/index.js";

const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const size = { columns: 40, rows: 4 }, red = [200, 0, 0, 255];
const options = { lanes: [{ name: "a", ink: red }, { name: "b" }], last: 20, nameColumns: 2,
  marks: [{ lane: 0, start: 0, end: 10 }, { lane: 1, start: 5 }, { lane: 1, start: 8, open: true }] };

test("the marks of lanes are drawn and answer", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree();
  try {
    const node = tree.mountLanes(options, { focusable: true });
    tree.publish(size);
    const first = tree.lanes(node);
    assert.deepEqual([first.lanes, first.marks, first.first, first.last, first.pointed], [2, 3, 0, 20, undefined]);
    assert.deepEqual(first.state, { start: 0, end: 0, cursor: undefined, selected: undefined, firstLine: 0 });
    const place = tree.laneMarkPlace(node, 0);
    assert.equal(place.rows, 1);
    assert.deepEqual(tree.frame.cell({ x: place.x, y: place.y }).style.background, red);

    tree.setFocus(node);
    tree.dispatch(0n, { kind: EventKind.key, key: { code: Number(sdk.raw.constant("ARGAND_KEY_HOME")) } });
    const intent = tree.peekEventIntent();
    assert.equal(intent.kind, LanesIntent);
    const event = sdk.decodeLanesIntent(intent);
    assert.deepEqual([event.kind, event.mark], ["selected", 0]);
    assert.throws(() => sdk.decodeDiffIntent(intent));
    assert.throws(() => sdk.decodeTableIntent(intent));
    assert.deepEqual([LanesIntent, DiffIntent, TableIntent], ["LANES", "DIFF", "TABLE"].map(name => Number(sdk.raw.constant(`ARGAND_INTENT_${name}`))));

    tree.setLanes(node, { start: 12, end: 20, cursor: 15 });
    tree.publish(size);
    assert.equal(tree.laneMarkPlace(node, 0), undefined);
    tree.configureLanes(node, { ...options, style: { mark: [1, 2, 3, 255] } });
    const view = tree.lanes(node);
    assert.deepEqual([view.start, view.end, view.state.cursor], [12, 20, 15]);
    tree.setLanes(node, {});
    tree.publish(size);
    const other = tree.laneMarkPlace(node, 2);
    assert.deepEqual(tree.frame.cell({ x: other.x + 1, y: other.y }).style.background, [1, 2, 3, 255]);

    // Refused, and nothing is changed.
    const before = tree.lanes(node);
    assert.throws(() => tree.configureLanes(node, { ...options, marks: [{ lane: 7, start: 0 }] }));
    assert.throws(() => tree.configureLanes(node, { ...options, marks: [{ lane: 0, start: 2, end: 1 }] }));
    assert.throws(() => tree.setLanes(node, { selected: 9 }));
    assert.throws(() => tree.laneMarkPlace(node, 9));
    assert.deepEqual(tree.lanes(node), before);
  } finally {
    tree.close();
  }
});

test("lanes take their marks out of rows", async () => {
  const sdk = await loadArgand(source), tree = sdk.createTree(), rows = sdk.createRowSource({ columns: 4 });
  try {
    rows.write(0, [["a", "0", "10", "one"], ["new", "5", "+", "two"]]);
    const node = tree.mountLanes({ lanes: [{ name: "a" }], source: rows });
    tree.publish(size);
    assert.deepEqual([tree.lanes(node).lanes, tree.lanes(node).marks], [2, 2]);
    rows.close();
    assert.throws(() => tree.configureLanes(node, { source: rows }));
  } finally {
    tree.close();
  }
});
