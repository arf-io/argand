import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from queue() and motion() in tests/consumer/status_area.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const ground = [17, 16, 24, 255], ink = [113, 194, 188, 255];
const mix = (a, b, t) => Math.floor(a + (b - a) * t + 0.5);

function fixture(sdk, area) {
  const tree = sdk.createTree();
  const root = tree.mountPanel({ fill: ground });
  const slot = tree.mountBoxLayout({ kind: "stack", padding: { left: 2, top: 3 },
    fallback: { columns: { min: 30, max: 30 }, rows: { min: 5, max: 5 } } }, { parent: root });
  const node = tree.mountStatusArea(area, { parent: slot, focusable: true, hitTestable: true });
  const publish = now => {
    tree.tick(now);
    tree.publish({ columns: 40, rows: 12 });
  };
  publish(0n);
  return { tree, node, publish };
}

test("a queued status area shows one message at a time by priority, coalesces and keeps important messages", async () => {
  const sdk = await loadArgand(wasm);
  const { tree, node, publish } = fixture(sdk, { layout: "queue", gapUs: 300000n, text: { color: ink, alpha: 1 } });
  try {
    const a = tree.postStatus(node, { text: "a", durationUs: 400000n });
    const b = tree.postStatus(node, { text: "b", durationUs: 100000n });
    const c = tree.postStatus(node, { text: "c", priority: 9, dwellPerClusterUs: 10n, minDurationUs: 200000n,
      maxDurationUs: 900000n });
    assert.equal(tree.statusRecord(node, a).state, "shown");
    assert.equal(tree.statusRecord(node, c).durationUs, 200000n);
    publish(750000n);
    assert.equal(tree.statusRecord(node, a).state, "expired");
    assert.deepEqual([tree.statusRecord(node, c).state, tree.statusRecord(node, c).shownAt], ["shown", 700000n]);
    assert.equal(tree.statusRecord(node, b).state, "queued");
    assert.equal(tree.frame.cell({ x: 2, y: 3 }).glyph, "c");
    const repeat = { text: "again", key: "k", coalesce: "count" };
    const r1 = tree.postStatus(node, repeat), r2 = tree.postStatus(node, repeat);
    assert.equal(r1, r2);
    assert.equal(tree.statusRecord(node, r1).occurrences, 2);
    const important = { id: 77n, text: "keep", important: true };
    assert.equal(tree.postStatus(node, important), 77n);
    assert.throws(() => tree.postStatus(node, important), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    tree.acknowledgeStatus(node, 77n);
    tree.postStatus(node, important);
    tree.dismissStatus(node, 77n);
    assert.equal(tree.statusRecord(node, 77n).state, "dismissed");
  } finally {
    tree.close();
  }
});

test("a status area mixes its fill and frame, scrolls a marquee and fades a message in", async () => {
  const sdk = await loadArgand(wasm);
  const { tree, node, publish } = fixture(sdk, { fill: { color: [18, 32, 40, 255], alpha: 0.5 }, framed: true,
    border: "double", borderInk: { color: ink, alpha: 0.7 }, speedX: 10, fadeUs: 400000n, text: { color: ink, alpha: 1 } });
  try {
    tree.postStatus(node, { text: "0123456789abcdefghijklmnopqrstuvwxyz", mode: "horizontal" });
    tree.postStatus(node, { text: "fade", mode: "fade" });
    publish(0n);
    assert.equal(tree.frame.cell({ x: 3, y: 6 }).glyph, "");
    publish(500000n);
    const frame = tree.frame.cell({ x: 2, y: 3 });
    assert.equal(frame.glyph, "╔");
    const background = [mix(17, 18, 0.5), mix(16, 32, 0.5)];
    assert.deepEqual(frame.style.background.slice(0, 2), background);
    assert.equal(frame.style.foreground[0], mix(background[0], ink[0], 0.7));
    assert.equal(tree.frame.cell({ x: 3, y: 4 }).glyph, "5");
    const faded = tree.frame.cell({ x: 3, y: 6 });
    assert.deepEqual([faded.glyph, faded.style.foreground[0]], ["f", ink[0]]);
  } finally {
    tree.close();
  }
});

test("a status area ink callback recolors glyphs by message, cluster and cell", async () => {
  const sdk = await loadArgand(wasm);
  const seen = [];
  const { tree, node, publish } = fixture(sdk, { text: { color: ink, alpha: 1 }, ink(message, cluster, cell, now, current) {
    seen.push([message, cluster, cell.x, now, current.color[0]]);
    return cluster === 1 ? { color: [250, 0, 0, 255], alpha: 1 } : undefined;
  } });
  try {
    const id = tree.postStatus(node, { text: "ab" });
    publish(10n);
    assert.equal(tree.frame.cell({ x: 2, y: 3 }).style.foreground[0], ink[0]);
    assert.deepEqual(tree.frame.cell({ x: 3, y: 3 }).style.foreground.slice(0, 3), [250, 0, 0]);
    assert.deepEqual(seen.find(entry => entry[1] === 1), [id, 1, 1, 10n, ink[0]]);
    const live = sdk.raw.liveCallbacks;
    tree.setStatusArea(node, { text: { color: ink, alpha: 1 } });
    assert.equal(sdk.raw.liveCallbacks, live - 1);
  } finally {
    tree.close();
  }
});
