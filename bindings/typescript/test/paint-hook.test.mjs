import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, loadArgand } from "../dist/index.js";

// Expectations ported from paint_hook() and hook_text() in tests/consumer/skin.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const ink = { foreground: [113, 194, 188, 255], background: [17, 23, 30, 255] };
const display = { focusable: false, hitTestable: false };
const size = { columns: 4, rows: 1 };

function row(tree, y, expected) {
  assert.deepEqual(expected.map((_, x) => tree.frame.cell({ x, y }).glyph), expected, `row ${y}`);
}

test("a paint hook restyles, drops, underlays, overlays, replaces and repaints on a cadence", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const rule = tree.mountRule({ style: ink }, display);
    let state = { glyphs: 0, before: 0, after: 0, drop: false, fail: false };
    const glyph = cell => {
      state.glyphs++;
      if (state.fail) throw new RangeError("refused");
      if (state.drop && cell.lead.x === 1) return false;
      const style = { ...cell.style, foreground: [(cell.lead.x * 10 + Number(cell.now)) & 255, ...cell.style.foreground.slice(1)] };
      return cell.lead.x + 1 === cell.assigned.columns ? { style, glyph: "»" } : { style };
    };
    tree.setPaintHook(rule, { glyph });
    tree.tick(3n);
    assert.equal(tree.nextUpdate, undefined);
    tree.publish(size);
    assert.equal(state.glyphs, 4);
    row(tree, 0, ["─", "─", "─", "»"]);
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).style.foreground[0], 23);

    state = { glyphs: 0, before: 0, after: 0, drop: true, fail: false };
    const before = (paint, assigned) => {
      state.before++;
      paint.fill({ origin: { x: 0, y: 0 }, size: assigned }, [9, 9, 9, 255]);
    };
    const after = paint => {
      state.after++;
      paint.glyph({ x: 0, y: 0 }, "*", 1, ink);
    };
    tree.setPaintHook(rule, { glyph, before, after, repaintUs: 100n });
    assert.equal(tree.nextUpdate, 3n);
    tree.tick(3n);
    assert.equal(tree.nextUpdate, 103n);
    tree.publish(size);
    assert.deepEqual([state.before, state.after, state.glyphs], [1, 1, 4]);
    row(tree, 0, ["*", "", "─", "»"]);
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).style.background[0], 9);
    tree.tick(103n);
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).style.foreground[0], 123);
    tree.tick(203n, "reduced");
    assert.equal(tree.nextUpdate, undefined);
    tree.tick(204n);
    assert.equal(tree.nextUpdate, 204n);

    state = { glyphs: 0, before: 0, after: 0, drop: false, fail: false };
    tree.setPaintHook(rule, { glyph, before, after, replace: true });
    tree.publish(size);
    assert.deepEqual([state.glyphs, state.before, state.after], [0, 1, 1]);
    row(tree, 0, ["*", "", "", ""]);

    // A thrown cause fails the frame, keeps the last one and reaches the caller.
    state.fail = true;
    tree.setPaintHook(rule, { glyph, before, after });
    assert.throws(() => tree.publish(size), error => {
      assert.ok(error instanceof CallError);
      assert.equal(error.native?.nativeName, "ARGAND_RESULT_CALLBACK_FAILED");
      assert.equal(error.callbacks[0].phase, "paintHook");
      assert.ok(error.callbacks[0].cause instanceof RangeError);
      return true;
    });
    row(tree, 0, ["*", "", "", ""]);

    tree.setPaintHook(rule, undefined);
    assert.equal(tree.nextUpdate, undefined);
    tree.publish(size);
    row(tree, 0, ["─", "─", "─", "─"]);
  } finally {
    tree.close();
  }
});

test("paint hooks see label text glyphs and panel fills", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    let seen = [], fills = 0;
    const hook = {
      glyph(cell) {
        seen.push(cell.glyph);
        const change = { style: { ...cell.style, foreground: [cell.lead.x * 20, 0, 0, 255] } };
        if (/^[a-z]$/.test(cell.glyph)) change.glyph = cell.glyph.toUpperCase();
        if (cell.glyph === "!") return { ...change, lead: { x: 2, y: cell.lead.y }, style: { ...cell.style, foreground: [40, 0, 0, 255] } };
        return change;
      },
      fill(fill) {
        fills++;
        return { color: [0, 0, 77, 255], bounds: { ...fill.bounds, size: { ...fill.bounds.size, columns: fill.assigned.columns - 1 } } };
      },
    };
    const panel = tree.mountPanel({ fill: [5, 5, 5, 255], padding: { top: 1 } }, display);
    const label = tree.mountLabel("ab c!", { ...display, parent: panel }, ink);
    tree.setPaintHook(label, hook);
    tree.publish({ columns: 6, rows: 2 });
    assert.ok(seen.length >= 4 && seen.includes("a") && seen.includes("c") && seen.includes("!"));
    row(tree, 1, ["A", "B", "!", "C", "", ""]);
    assert.equal(tree.frame.cell({ x: 1, y: 1 }).style.foreground[0], 20);
    assert.equal(tree.frame.cell({ x: 3, y: 1 }).style.foreground[0], 60);

    seen = [];
    tree.setPaintHook(label);
    tree.setPaintHook(panel, hook);
    tree.publish({ columns: 6, rows: 2 });
    assert.equal(fills, 1);
    assert.equal(seen.length, 0);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).style.background[2], 77);
    assert.notEqual(tree.frame.cell({ x: 5, y: 0 }).style.background[2], 77);
    row(tree, 1, ["a", "b", " ", "c", "!", ""]);
  } finally {
    tree.close();
  }
});

test("a paint hook cannot reenter its tree and is released with its node", async () => {
  const sdk = await loadArgand(source);
  const tree = sdk.createTree();
  try {
    const box = tree.mountBox("column");
    const rule = tree.mountRule({ style: ink }, { ...display, parent: box });
    let calls = 0;
    tree.setPaintHook(rule, { after() { calls++; tree.publish(size); } });
    assert.throws(() => tree.publish(size), error => error instanceof CallError
      && error.callbacks[0].cause?.nativeName === "ARGAND_RESULT_WRONG_PHASE");
    assert.equal(calls, 1);

    // A replaced hook is never called again; a removed node takes its hook with it.
    const live = sdk.raw.liveCallbacks;
    let old = 0, current = 0;
    tree.setPaintHook(rule, { after() { old++; } });
    assert.equal(sdk.raw.liveCallbacks, live);
    tree.setPaintHook(rule, { after() { current++; } });
    assert.equal(sdk.raw.liveCallbacks, live);
    tree.publish(size);
    assert.deepEqual([old, current], [0, 1]);
    tree.remove(box);
    assert.equal(sdk.raw.liveCallbacks, live - 1);
    tree.publish(size);
    assert.deepEqual([old, current], [0, 1]);
    // A refused hook is released at once.
    assert.throws(() => tree.setPaintHook(rule, { after() {} }), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
    assert.equal(sdk.raw.liveCallbacks, live - 1);
    const label = tree.mountLabel("ok");
    tree.setPaintHook(label, { glyph: () => ({ glyph: "K" }) });
    assert.equal(sdk.raw.liveCallbacks, live);
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "K");
  } finally {
    tree.close();
  }
  assert.equal(sdk.raw.liveCallbacks, 0);
  assert.throws(() => tree.publish(size), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
});

test("a surface tap sees origin-relative writes, is inherited by children and refuses a bad origin", async () => {
  const sdk = await loadArgand(source);
  const frame = sdk.createOffscreenFrame({ columns: 8, rows: 2 });
  try {
    let seen = 0;
    const recolor = glyph => {
      seen++;
      return { style: { ...glyph.style, foreground: [100 + glyph.position.x, 0, 0, 255] } };
    };
    const view = frame.surface().withTap({ glyph: recolor, origin: { x: 2, y: 0 } });
    view.glyph({ x: 5, y: 0 }, "a", 1, ink);
    assert.equal(seen, 1);
    assert.equal(frame.cell({ x: 5, y: 0 }).style.foreground[0], 103);
    const child = view.child({ origin: { x: 4, y: 1 }, size: { columns: 4, rows: 1 } });
    child.glyph({ x: 1, y: 0 }, "b", 1, ink);
    assert.equal(seen, 2);
    assert.equal(frame.cell({ x: 5, y: 1 }).style.foreground[0], 103);
    const far = frame.surface().withTap({ glyph: recolor, origin: { x: -0x80000000, y: 0 } });
    assert.throws(() => far.glyph({ x: 0, y: 0 }, "c", 1, ink), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
    far.close();
    // A thrown cause reaches the writer; a closed tap makes its views stale.
    const failing = frame.surface().withTap({ fill() { throw new TypeError("no fills"); } });
    assert.throws(() => failing.fill({ origin: { x: 0, y: 0 }, size: { columns: 1, rows: 1 } }, [1, 2, 3, 255]),
      error => error instanceof CallError && error.callbacks[0].phase === "surfaceTap");
    failing.close();
    view.close();
    assert.throws(() => child.glyph({ x: 0, y: 0 }, "d", 1, ink), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
    frame.surface().glyph({ x: 0, y: 0 }, "e", 1, ink);
    assert.equal(seen, 2);
  } finally {
    frame.close();
  }
});

test("a post-process reduces the published frame to a palette and a failing pass keeps the last frame", async () => {
  const sdk = await loadArgand(source);
  const three = [[0, 0, 0, 255], [255, 255, 255, 255], [255, 0, 0, 255]];
  const nearest = (palette, color) => palette.reduce((best, entry, index) => {
    const distance = entry.slice(0, 3).reduce((sum, channel, i) => sum + (channel - color[i]) ** 2, 0);
    return distance < best.distance ? { index, distance } : best;
  }, { index: 0, distance: Infinity }).index;
  const tree = sdk.createTree();
  try {
    const panel = tree.mountPanel({ fill: [20, 10, 30, 255] }, display);
    tree.mountLabel("hi", { ...display, parent: panel }, { foreground: [230, 40, 20, 255], background: [0, 0, 0, 0] });
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).style.foreground[0], 230);
    let palette = three, calls = 0, failAt = 0, seen;
    tree.setPostProcess((frame, now, motion) => {
      seen = [frame.size, now, motion, frame.cell({ x: 0, y: 0 }).glyph];
      frame.mapColors(({ color }) => {
        if (++calls === failAt) throw new RangeError("palette exhausted");
        const chosen = palette[nearest(palette, color)];
        return [chosen[0], chosen[1], chosen[2], color[3]];
      });
    });
    tree.tick(5n);
    tree.publish(size);
    assert.deepEqual(seen, [size, 5n, "full", "h"]);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).glyph, "h");
    assert.deepEqual(tree.frame.cell({ x: 0, y: 0 }).style.foreground.slice(0, 3), [255, 0, 0]);
    assert.deepEqual(tree.frame.cell({ x: 3, y: 0 }).style.background.slice(0, 3), [0, 0, 0]);
    palette = three.slice(0, 2);
    calls = 0;
    failAt = 3;
    tree.invalidate(panel, "paint");
    assert.throws(() => tree.publish(size), error => error instanceof CallError && error.callbacks.some(f => f.phase === "postProcess"));
    assert.deepEqual(tree.frame.cell({ x: 0, y: 0 }).style.foreground.slice(0, 3), [255, 0, 0]);
    tree.setPostProcess(undefined);
    tree.publish(size);
    assert.equal(tree.frame.cell({ x: 0, y: 0 }).style.foreground[0], 230);
  } finally {
    tree.close();
  }
  const frame = sdk.createOffscreenFrame({ columns: 2, rows: 1 });
  try {
    frame.setGlyph({ x: 0, y: 0 }, "a", 1, { foreground: [200, 200, 200, 255], background: [9, 9, 9, 255] });
    assert.throws(() => frame.mapColors(() => { throw new Error("no"); }), CallError);
    assert.equal(frame.cell({ x: 0, y: 0 }).style.foreground[0], 200);
    frame.mapColors(({ foreground }) => foreground ? [255, 255, 255, 255] : [0, 0, 0, 255]);
    assert.deepEqual([frame.cell({ x: 0, y: 0 }).style.foreground[0], frame.background({ x: 0, y: 0 }).color[0]], [255, 0]);
  } finally {
    frame.close();
  }
});
