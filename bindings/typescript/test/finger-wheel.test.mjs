// Fingers that scroll and zoom, after tests/consumer/finger_wheel.c.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { EventKind, EventPhase, PointerDevice, loadArgand } from "../dist/index.js";

const { pointerDown: down, pointerMove: move, pointerUp: up, pointerCancel: gone, wheel } = EventKind;
const control = 4;

async function scrolled(yields, run) {
  const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
  const tree = sdk.createTree();
  try {
    let heard = [];
    tree.mountComponent({
      measure: () => ({ columns: 40, rows: 10 }),
      event: event => {
        if (event.phase !== EventPhase.target) return;
        heard.push(event.kind === wheel ? event.input : event.kind);
        if (event.kind === down) event.capture("take", yields);
      },
    }, { hitTestable: true });
    tree.publish({ columns: 40, rows: 10 });
    const touch = (kind, pointer, x, y) => tree.dispatch(1n, { kind, pointer, at: { x, y }, button: kind === move ? 0 : 1,
      pressed: kind === up ? 0 : 1, device: PointerDevice.finger });
    const drag = () => {
      heard = [];
      touch(down, 1n, 5, 8), touch(move, 1n, 5, 5), touch(up, 1n, 5, 5);
      return heard;
    };
    run({ tree, touch, drag, heard: () => heard });
  } finally { tree.close(); }
}

const pressed = [down, move, up], byThree = [down, gone, { kind: wheel, at: { x: 5, y: 5 }, dx: 0, dy: 3, modifiers: 0, cells: true }];

test("one finger scrolls, two do and zoom, and none does again", () => scrolled("one", ({ tree, touch, drag, heard }) => {
  assert.deepEqual(tree.fingerWheel, { scroll: "off", pinch: false });
  assert.deepEqual(drag(), pressed);
  tree.fingerWheel = { scroll: "one" };
  assert.deepEqual(tree.fingerWheel, { scroll: "one", pinch: false });
  assert.deepEqual(drag(), byThree);
  tree.fingerWheel = { scroll: "two", pinch: true };
  assert.deepEqual(tree.fingerWheel, { scroll: "two", pinch: true });
  assert.deepEqual(drag(), pressed);
  touch(down, 1n, 10, 5), touch(down, 2n, 20, 5), touch(move, 1n, 5, 5), touch(move, 2n, 25, 5);
  touch(up, 1n, 5, 5), touch(up, 2n, 25, 5);
  assert.deepEqual(heard().filter(input => input.modifiers === control).map(input => [input.dy, input.cells]), Array(3).fill([-1, undefined]));
  tree.fingerWheel = {};
  assert.deepEqual(drag(), pressed);
}));

test("a press keeps its finger unless it says otherwise", () => scrolled(undefined, ({ tree, drag }) => {
  tree.fingerWheel = { scroll: "one" };
  assert.deepEqual(drag(), pressed);
  assert.throws(() => { tree.fingerWheel = { scroll: "three" }; });
  assert.equal(tree.fingerWheel.scroll, "one");
}));

test("a wheel event says whether it counts cells", () => scrolled(undefined, ({ tree, heard }) => {
  tree.dispatch(1n, { kind: wheel, at: { x: 1, y: 1 }, dx: 0, dy: 2, cells: true });
  tree.dispatch(1n, { kind: wheel, at: { x: 1, y: 1 }, dx: 0, dy: 2 });
  assert.deepEqual(heard().map(input => input.cells), [true, undefined]);
}));
