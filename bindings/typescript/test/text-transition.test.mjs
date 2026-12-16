import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand, TextVisibility } from "../dist/index.js";

// Expectations ported from flatten_ink() and echo_trails() in tests/consumer/text_effect_options.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const backdrop = [16, 19, 25, 255], ink = [113, 194, 188, 255];
const options = elapsedUs => ({ base: { color: { foreground: ink, background: [0, 0, 0, 0] } }, elapsedUs });

function frameOf(sdk, columns) {
  const frame = sdk.createOffscreenFrame({ columns, rows: 1 });
  frame.surface().fill({ origin: { x: 0, y: 0 }, size: { columns, rows: 1 } }, backdrop);
  return frame;
}

test("flatten ink replaces the cell with ink mixed from the color beneath", async () => {
  const sdk = await loadArgand(wasm);
  const layout = sdk.layoutText("A");
  for (const mode of ["over", "flatten"]) {
    const frame = frameOf(sdk, 2);
    try {
      let opacity = 0.001;
      const effect = { visibility: TextVisibility.visible, transformAll: true, ink: mode,
        transform: (sample, pose) => ({ ...pose, opacity }) };
      frame.surface().paintTextEffect({ x: 0, y: 0 }, layout, options(0n), effect);
      assert.equal(frame.cell({ x: 0, y: 0 }).glyph === "A", mode === "flatten");
      if (mode === "flatten") assert.deepEqual(frame.cell({ x: 0, y: 0 }).style.foreground.slice(0, 3), [16, 19, 25]);
      opacity = 0.37;
      frame.surface().paintTextEffect({ x: 0, y: 0 }, layout, options(0n), effect);
      const foreground = frame.cell({ x: 0, y: 0 }).style.foreground;
      if (mode === "flatten") assert.deepEqual(foreground, [52, 84, 85, 255]);
      else assert.notDeepEqual(foreground.slice(0, 3), [52, 84, 85]);
    } finally {
      frame.close();
    }
  }
  layout.close();
});

test("echo trails draw just before their own cluster; history trails before every current glyph", async () => {
  const sdk = await loadArgand(wasm);
  const layout = sdk.layoutText("ab");
  for (const mode of ["history", "echo"]) {
    const frame = frameOf(sdk, 4);
    try {
      const trails = [];
      const effect = { durationUs: 100n, visibility: TextVisibility.visible,
        trails: { count: 1, spacingUs: mode === "echo" ? 0n : 10n, decay: 1, mode },
        transform(sample, pose) {
          trails.push(sample.trail);
          return sample.trail ? { ...pose, offset: { x: pose.offset.x - 1, y: pose.offset.y } } : { ...pose, opacity: 1 };
        } };
      frame.surface().paintTextEffect({ x: 1, y: 0 }, layout, options(50n), effect);
      assert.deepEqual([0, 1, 2].map(x => frame.cell({ x, y: 0 }).glyph), ["a", mode === "echo" ? "b" : "a", "b"]);
      assert.ok(trails.includes(1) && trails.includes(0));
    } finally {
      frame.close();
    }
  }
  const frame = frameOf(sdk, 1);
  try {
    assert.throws(() => frame.surface().paintTextEffect({ x: 0, y: 0 }, layout, options(0n), { ink: "glow" }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    frame.close();
  }
  layout.close();
});

test("a schedule hook replaces each cluster's slot, and every-phase transforms see its phases", async () => {
  const sdk = await loadArgand(wasm);
  const layout = sdk.layoutText("A");
  const phase = name => Number(sdk.raw.constant(name));
  const halfSlot = sample => ({ startUs: 1000.5 + 3000 * sample.logicalIndex, durationUs: 2000 });
  try {
    for (const transformAll of [false, true]) {
      for (const [time, expected] of [[1000n, "ARGAND_DELAYED"], [2000n, "ARGAND_RUNNING"], [4000n, "ARGAND_FINISHED"]]) {
        const frame = frameOf(sdk, 2);
        const seen = [];
        try {
          frame.surface().paintTextEffect({ x: 0, y: 0 }, layout, options(time), { scheduleHook: halfSlot, transformAll,
            transform(sample, pose) { seen.push(sample); return { ...pose, opacity: 1 }; } });
        } finally {
          frame.close();
        }
        assert.equal(seen.length, transformAll || expected === "ARGAND_RUNNING" ? 1 : 0);
        if (!seen.length) continue;
        assert.deepEqual([seen[0].phase, seen[0].ageUs], [phase(expected), Number(time) - 1000.5]);
        if (expected === "ARGAND_RUNNING") assert.equal(seen[0].progress, 999.5 / 2000);
      }
    }
    const frame = frameOf(sdk, 2);
    try {
      assert.throws(() => frame.surface().paintTextEffect({ x: 0, y: 0 }, layout, options(0n),
        { scheduleHook: () => ({ startUs: -1, durationUs: 10 }) }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    } finally {
      frame.close();
    }
  } finally {
    layout.close();
  }
});
