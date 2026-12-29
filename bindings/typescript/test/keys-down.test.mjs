// The keys that are down, after tests/consumer/keys_down.c.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { EventKind, EventPhase, KeyState, loadArgand } from "../dist/index.js";

const code = letter => letter.codePointAt(0);

test("the keys that are down are known together, and are let go", async () => {
  const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
  const tree = sdk.createTree();
  try {
    const heard = [];
    let updated;
    const node = tree.mountComponent({
      measure: () => ({ columns: 1, rows: 1 }),
      update: info => { updated = info.keys; return undefined; },
      event: event => {
        if (event.kind === EventKind.key && event.phase === EventPhase.target)
          heard.push([event.key.code, event.key.place, event.key.state, event.keysDown.size]);
      },
    }, { focusable: true });
    const press = (at, letter, place, state = KeyState.press) =>
      tree.dispatch(at, { kind: EventKind.key, key: { code: code(letter), state, ...place && { place: code(place) } } });
    tree.publish({ columns: 4, rows: 1 });
    tree.setFocus(node);
    press(1n, "x");
    assert.equal(tree.keysDown.size, 0);
    assert.equal(tree.keyReleases, false);
    tree.keyReleases = true;
    assert.equal(tree.keyReleases, true);
    heard.length = 0;
    press(2n, "z", "w"); // A French keyboard: Z is where W is.
    press(3n, "d", "d");
    const down = tree.keysDown;
    assert.deepEqual(down.keys, [{ code: code("z"), place: code("w"), since: 2n }, { code: code("d"), place: code("d"), since: 3n }]);
    assert.ok(down.has(code("z")) && down.hasPlace(code("w")) && !down.has(code("w")) && !down.hasPlace(code("z")));
    tree.tick(4n);
    assert.equal(updated.size, 2);
    press(5n, "Z", "w", KeyState.release); // It types something else by now.
    tree.letGoKeys(6n);
    assert.equal(tree.keysDown.size, 0);
    assert.deepEqual(heard, [[code("z"), code("w"), 0, 1], [code("d"), code("d"), 0, 2], [code("z"), code("w"), 2, 1], [code("d"), code("d"), 2, 0]]);

    tree.keyReleases = false;
    assert.equal(tree.keyHold.repeats, false);
    tree.keyHold = { repeats: true, first: 500_000n };
    assert.deepEqual(tree.keyHold, { repeats: true, first: 500_000n, next: 0n });
    press(1_000_000n, "a");
    tree.tick(1_499_999n);
    assert.ok(tree.keysDown.hasPlace(code("a")));
    tree.tick(1_500_000n);
    assert.equal(tree.keysDown.size, 0);
  } finally { tree.close(); }
});
