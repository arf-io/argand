// Gestures of the fingers on a component, after tests/consumer/fingers.c.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { NativeError, EventKind, EventPhase, PointerDevice, loadArgand } from "../dist/index.js";

const { pointerDown: down, pointerMove: move, pointerUp: up } = EventKind;

async function touched(options, run) {
  const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
  const tree = sdk.createTree();
  try {
    const fingers = sdk.createFingers(options), reports = [], inputs = [], long = [];
    tree.mountComponent({
      measure: () => ({ columns: 40, rows: 10 }),
      event: event => {
        if (event.phase !== EventPhase.target) return;
        inputs.push(event.input);
        if (event.kind === down) event.capture("take");
        reports.push(fingers.event(event));
        event.wakeAt(reports.at(-1).next);
      },
      update: ({ now }) => {
        const report = fingers.tick(now);
        if (report.longPress) long.push(now);
        return { next: report.next };
      },
    }, { hitTestable: true });
    tree.publish({ columns: 40, rows: 10 });
    const touch = (at, kind, pointer, x) => tree.dispatch(at, { kind, pointer, at: { x, y: 5 }, button: kind === move ? 0 : 1,
      pressed: kind === up ? 0 : 1, device: PointerDevice.finger, pressure: .5, way: { x: kind === down ? .25 : 0, y: 0 } });
    run({ fingers, reports, inputs, long, touch, tree });
  } finally { tree.close(); }
}

test("two fingers move and pinch", () => touched(undefined, ({ reports, inputs, touch }) => {
  touch(1n, down, 1n, 10);
  touch(2n, down, 2n, 20);
  touch(3n, move, 2n, 30);
  touch(4n, up, 1n, 10);
  touch(5n, up, 2n, 30);
  const [, , moved, ...rest] = reports;
  assert.ok(Math.abs(moved.pinch - 2) < 1e-9);
  assert.deepEqual([moved.count, moved.pan, moved.turn], [2, { x: 5, y: 0 }, 0]);
  assert.ok(rest.every(report => report.pan.x === 0 && report.pinch === 1 && report.swipe === "none" && !report.longPress));
  assert.deepEqual([inputs[1].pointer, inputs[1].device, inputs[1].pressure, inputs[1].way], [2n, PointerDevice.finger, .5, { x: .25, y: 0 }]);
}));

test("one finger presses long and swipes; a taken pointer ends", () => touched({}, ({ fingers, reports, touch, tree }) => {
  touch(1_000_000n, down, 1n, 5);
  assert.equal(reports.at(-1).next, 1_500_000n);
  assert.equal(fingers.tick(1_499_999n).longPress, false);
  assert.equal(fingers.tick(1_500_000n).longPress, true);
  touch(1_600_000n, up, 1n, 5);
  touch(2_000_000n, down, 2n, 5);
  touch(2_100_000n, up, 2n, 30);
  assert.equal(reports.at(-1).swipe, "right");
  touch(3_000_000n, down, 3n, 5);
  tree.dispatch(3_000_001n, { kind: EventKind.pointerCancel, pointer: 3n, reason: 0 });
  assert.equal(reports.at(-1).count, 0);
}));

test("a long press wakes the component", () => touched({}, ({ long, touch, tree }) => {
  tree.tick(1n);
  touch(1_000_000n, down, 1n, 5);
  tree.tick(1_499_999n);
  assert.deepEqual(long, []);
  tree.tick(1_500_000n);
  tree.tick(9_000_000n);
  assert.deepEqual(long, [1_500_000n]);
}));

test("gestures can be left out", () => touched({ noPinch: true, noLongPress: true }, ({ fingers, reports, touch }) => {
  touch(1n, down, 1n, 10);
  assert.equal(reports.at(-1).next, undefined);
  touch(2n, down, 2n, 20);
  touch(3n, move, 2n, 30);
  assert.deepEqual([reports.at(-1).pinch, reports.at(-1).pan], [1, { x: 5, y: 0 }]);
  fingers.options = { swipeRows: -1 };
  assert.throws(() => fingers.tick(1n), NativeError);
  fingers.options = {};
}));

test("a pointer that says nothing of itself is as it was", () => touched({}, ({ inputs, tree }) => {
  tree.dispatch(1n, { kind: down, pointer: 1n, at: { x: 1, y: 1 }, button: 1, pressed: 1 });
  assert.ok(!("device" in inputs[0]) && !("pressure" in inputs[0]) && !("way" in inputs[0]));
}));
